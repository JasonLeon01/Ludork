#include <BatchWorkerPool.hpp>

#include <FileWorkers.hpp>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <stdexcept>
#include <new>
#include <utility>
#include "BatchWorkerPoolImpl.hpp"
#ifdef __EMSCRIPTEN__
#include <BackgroundTask.hpp>
#endif
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace ludork::standard {
#ifndef __EMSCRIPTEN__
namespace {
thread_local bool holdsCpuSlot = false;
thread_local bool foregroundActive = false;
thread_local bool workerParked = false;
thread_local bool insideBatch = false;
thread_local bool executingTask = false;

std::size_t backgroundLimit() {
    const auto processors = fileWorkerCount();
    return processors > 1 ? processors - 1 : 1;
}
}  // namespace
#endif

BatchWorkerPool::Task::Task(const std::shared_ptr<Impl>& pool, int priority,
                            std::function<void()> work)
    : pool_(pool),
      priority_(priority),
      work_(std::move(work)),
      finished_(completion_.get_future()) {}

void BatchWorkerPool::Task::complete() {
    // A capture's destructor may retire the pool or wait on this task.
    // Publish completion before destroying the callable.
    auto work = std::move(work_);
    try {
        if (!cancelled_.load()) {
            work();
        }
    } catch (...) {
        completion_.set_exception(std::current_exception());
        return;
    }
    completion_.set_value();
}

void BatchWorkerPool::Task::execute() {
#ifdef __EMSCRIPTEN__
    if (ready()) {
        return;
    }
    if (!fiber_) {
        fiber_ = std::make_shared<BackgroundTask>([this] {
            complete();
        });
    }
    auto fiber = fiber_;
    fiber->join();
    fiber_.reset();
#else
    struct Running {
        bool previous = std::exchange(executingTask, true);
        ~Running() {
            executingTask = previous;
        }
    } running;
    complete();
#endif
}

bool BatchWorkerPool::Task::ready() const {
    return finished_.wait_for(std::chrono::seconds(0)) ==
           std::future_status::ready;
}

void BatchWorkerPool::Task::wait() {
    const auto finished = finished_;
    if (!ready()) {
        if (auto pool = pool_.lock()) {
            pool->finishPending(*this, false);
        }
#ifdef __EMSCRIPTEN__
        if (finished.wait_for(std::chrono::seconds(0)) !=
            std::future_status::ready) {
            execute();
        }
#else
        if (finished.wait_for(std::chrono::seconds(0)) !=
            std::future_status::ready) {
            withoutCpuSlot([&] {
                finished.wait();
            });
        }
#endif
    }
    finished.get();
}

void BatchWorkerPool::Task::prioritise(int priority) {
    if (priority <= priority_.load(std::memory_order_relaxed)) {
        return;
    }
    if (auto pool = pool_.lock()) {
        pool->prioritise(*this, priority);
    }
}

void BatchWorkerPool::Task::cancel() {
    if (ready()) {
        return;
    }
    cancelled_.store(true);
    if (auto pool = pool_.lock()) {
        pool->finishPending(*this, true);
    }
}

std::shared_ptr<BatchWorkerPool::Task> BatchWorkerPool::submit(
    int priority, std::function<void()> work) const {
    const auto impl = owner_->impl;
    auto task =
        std::shared_ptr<Task>(new Task(impl, priority, std::move(work)));
    impl->submit(task);
    return task;
}

void BatchWorkerPool::Impl::prioritise(Task& task, int priority) {
#ifndef __EMSCRIPTEN__
    std::lock_guard lock(shared_.mutex);
#endif
    const int previous = task.priority_.load(std::memory_order_relaxed);
    if (priority <= previous) {
        return;
    }
    auto entry = tasks_.extract({previous, task.sequence_});
    if (!entry.empty()) {
        task.priority_.store(priority, std::memory_order_relaxed);
        entry.key().first = priority;
        tasks_.insert(std::move(entry));
    }
}

void BatchWorkerPool::Impl::finishPending(Task& task, bool cancelled) {
#ifndef __EMSCRIPTEN__
    std::unique_lock lock(shared_.mutex);
#endif
    auto entry = tasks_.extract(
        {task.priority_.load(std::memory_order_relaxed), task.sequence_});
    if (entry.empty()) {
        return;
    }
#ifndef __EMSCRIPTEN__
    const bool foreground = !cancelled && !holdsCpuSlot && !foregroundActive;
    enterCaller(foreground);
    const bool wake = shared_.firstWaiter && tasks_.empty() && queued_.empty();
    lock.unlock();
    if (wake) {
        shared_.admission.notify_all();
    }
#else
    if (cancelled) {
        entry.mapped()->complete();
        return;
    }
#endif
    entry.mapped()->execute();
#ifndef __EMSCRIPTEN__
    leaveCaller(foreground);
#endif
}

bool BatchWorkerPool::Impl::Order::operator()(
    const std::pair<int, std::uint64_t>& a,
    const std::pair<int, std::uint64_t>& b) const {
    return a.first == b.first ? a.second < b.second : a.first > b.first;
}

BatchWorkerPool::Impl::Queue::iterator BatchWorkerPool::Impl::enqueue(
    const std::shared_ptr<Task>& task) {
    task->sequence_ = nextSequence_++;
    return tasks_
        .emplace(std::pair{task->priority_.load(std::memory_order_relaxed),
                           task->sequence_},
                 task)
        .first;
}

std::shared_ptr<BatchWorkerPool::Task> BatchWorkerPool::Impl::takeTask() {
    return std::move(tasks_.extract(tasks_.begin()).mapped());
}

std::shared_ptr<BatchWorkerPool::Owner> BatchWorkerPool::Owner::acquire(
    int (*registerExit)(void (*)())) {
#ifdef __EMSCRIPTEN__
    static_cast<void>(registerExit);
    static std::weak_ptr<Owner> current;
#else
    auto& shared = Impl::Shared::get();
    std::lock_guard lock(shared.mutex);
    shared.registerExitDrain(registerExit);
    auto& current = shared.current;
#endif
    auto pool = current.lock();
    if (!pool) {
#ifdef __EMSCRIPTEN__
        pool = std::make_shared<Owner>(std::make_shared<Impl>());
#else
        auto impl = std::make_shared<Impl>(shared);
        std::erase_if(shared.generations, [](const auto& pool) {
            return pool.expired();
        });
        shared.generations.emplace_back(impl);
        pool = std::make_shared<Owner>(std::move(impl));
#endif
        current = pool;
    }
    return pool;
}

#ifdef _WIN32
BatchWorkerPool::BatchWorkerPool(int (*registerExit)(void (*)()))
    : owner_(Owner::acquire(registerExit)) {}
#else
BatchWorkerPool::BatchWorkerPool() : owner_(Owner::acquire()) {}
#endif

BatchWorkerPool::Owner::Owner(std::shared_ptr<Impl> pool) noexcept
    : impl(std::move(pool)) {}

BatchWorkerPool::Owner::~Owner() {
    impl->shutdown();
}

#ifdef __EMSCRIPTEN__
void BatchWorkerPool::Impl::submit(const std::shared_ptr<Task>& task) {
    if (!dispatching_) {
        worker_ = BackgroundTask([state = shared_from_this()] {
            while (!state->tasks_.empty()) {
                state->takeTask()->execute();
                if (!state->tasks_.empty()) {
                    BackgroundTask::yield();
                }
            }
            state->dispatching_ = false;
        });
        dispatching_ = true;
    }
    enqueue(task);
}

void BatchWorkerPool::Impl::shutdown() {
    if (BackgroundTask::isInTask()) {
        worker_.detach();
    } else {
        worker_.join();
    }
}

void BatchWorkerPool::run(std::size_t count,
                          const std::function<void(std::size_t)>& work) const {
    const bool allowYield = BackgroundTask::isInTask();
    auto slice = std::chrono::steady_clock::now();
    for (std::size_t index = 0; index < count; ++index) {
        work(index);
        if (allowYield && std::chrono::steady_clock::now() - slice >=
                              std::chrono::milliseconds(2)) {
            BackgroundTask::yield();
            slice = std::chrono::steady_clock::now();
        }
    }
}
#else

thread_local BatchWorkerPool::Impl* BatchWorkerPool::Impl::workerPool_ =
    nullptr;

BatchWorkerPool::Impl::Impl(Shared& state) : shared_(state) {}

BatchWorkerPool::Impl::Shared& BatchWorkerPool::Impl::Shared::get() {
    // A library static destructor may still submit work after an earlier exit
    // handler drained the pool. Keep only this process-wide routing and CPU
    // admission state alive, and rearm a drain when a new generation starts.
    alignas(Shared) static std::byte storage[sizeof(Shared)];
    static auto* const state = ::new (static_cast<void*>(storage)) Shared;
    return *state;
}

void BatchWorkerPool::Impl::Shared::registerExitDrain(
    int (*registerExit)(void (*)())) {
    if (exitDrainRegistered) {
        return;
    }
#ifdef _WIN32
    if (!hostExit) {
        MEMORY_BASIC_INFORMATION image{};
        if (!registerExit ||
            !VirtualQuery(reinterpret_cast<const void*>(registerExit), &image,
                          sizeof(image)) ||
            image.AllocationBase != GetModuleHandleW(nullptr)) {
            return;
        }
        hostExit = registerExit;
    }
    registerExit = hostExit;
#else
    registerExit = std::atexit;
#endif
    if (registerExit([] {
            Shared::get().drain(true);
        }) != 0) {
        throw std::runtime_error("Could not register batch worker shutdown");
    }
    exitDrainRegistered = true;
}

void BatchWorkerPool::Impl::Shared::retire(std::shared_ptr<Impl> pool) {
    std::thread completed;
    {
        std::lock_guard lock(mutex);
        pool->nextRetired_ = std::move(retired);
        retired = std::move(pool);
        if (reaping) {
            return;
        }
        completed = std::move(reaper);
        try {
            reaper = std::thread([this] {
                reap();
            });
            reaping = true;
        } catch (const std::exception&) {
            // The next retirement or explicit host drain can join this pool.
        }
    }
    if (completed.joinable()) {
        completed.join();
    }
}

void BatchWorkerPool::Impl::Shared::reap() {
    std::unique_lock lock(mutex);
    while (retired) {
        auto pool = std::move(retired);
        retired = std::move(pool->nextRetired_);
        lock.unlock();
        pool->join();
        pool.reset();
        lock.lock();
    }
    reaping = false;
}

void BatchWorkerPool::Impl::Shared::drain(bool disarmExit) {
    if (workerPool_ || executingTask || insideBatch || holdsCpuSlot ||
        foregroundActive) {
        throw std::logic_error(
            "Batch worker shutdown requires a non-participating host thread");
    }
    std::lock_guard drainLock(drainMutex);
    // A draining callback can create another generation before it returns.
    for (;;) {
        decltype(generations) pending;
        std::thread joining;
        std::shared_ptr<Impl> remaining;
        {
            std::lock_guard lock(mutex);
            current.reset();
            pending.swap(generations);
            joining = std::move(reaper);
            if (!reaping) {
                remaining = std::move(retired);
            }
            if (pending.empty() && !joining.joinable() && !remaining) {
#ifdef _WIN32
                if (hostExit && exitDrainRegistered) {
                    hostExit(nullptr);
                    disarmExit = true;
                }
#endif
                if (disarmExit) {
                    exitDrainRegistered = false;
                }
                return;
            }
        }
        for (const auto& weak : pending) {
            if (auto pool = weak.lock()) {
                pool->stop();
                pool->join();
            }
        }
        if (joining.joinable()) {
            joining.join();
        }
        while (remaining) {
            auto pool = std::move(remaining);
            remaining = std::move(pool->nextRetired_);
            pool->join();
        }
    }
}

BatchWorkerPool::Impl::Waiter::Waiter(Shared& shared, Impl* pool)
    : state(shared), dispatcher(pool), previous(shared.lastWaiter) {
    if (previous) {
        previous->next = this;
    } else {
        state.firstWaiter = this;
    }
    state.lastWaiter = this;
    state.revision.fetch_add(1, std::memory_order_relaxed);
}

BatchWorkerPool::Impl::Waiter::~Waiter() {
    if (next) {
        next->previous = previous;
    } else {
        state.lastWaiter = previous;
    }
    if (previous) {
        previous->next = next;
    } else {
        state.firstWaiter = next;
    }
}

BatchWorkerPool::Impl::Waiter* BatchWorkerPool::Impl::Shared::nextAdmission()
    const {
    if (preferForeground) {
        for (auto* waiter = firstWaiter; waiter; waiter = waiter->next) {
            if (waiter->dispatcher && waiter->dispatcher->hasForegroundWork()) {
                return waiter;
            }
        }
    }
    return firstWaiter;
}

void BatchWorkerPool::Impl::Shared::setForegroundActive(bool active) {
    foregroundActive = active;
    if (active) {
        ++foregroundCallers;
    } else {
        --foregroundCallers;
    }
    revision.fetch_add(1, std::memory_order_relaxed);
}

std::size_t BatchWorkerPool::Impl::Shared::availableBackgroundLimit() const {
    const auto processors = fileWorkerCount();
    if (processors == 1) {
        return 1;
    }
    return processors -
           std::clamp(foregroundCallers, std::size_t{1}, processors);
}
bool BatchWorkerPool::Impl::hasForegroundWork() const {
    for (const auto* batch : queued_) {
        if (!batch->foreground) {
            break;
        }
        if (!batch->stop.load(std::memory_order_acquire) &&
            batch->next.load(std::memory_order_relaxed) < batch->count) {
            return true;
        }
    }
    return false;
}

bool BatchWorkerPool::Impl::Shared::acquireSlot(
    std::unique_lock<std::mutex>& lock, const std::function<bool()>& cancelled,
    Impl* dispatcher) {
    if (cancelled && cancelled()) {
        return false;
    }
    bool stopped = false;
    const bool queued = busy >= availableBackgroundLimit() || firstWaiter;
    if (queued) {
        Waiter waiter(*this, dispatcher);
        admission.wait(lock, [&] {
            stopped = cancelled && cancelled();
            return stopped || (busy < availableBackgroundLimit() &&
                               nextAdmission() == &waiter);
        });
        if (!stopped) {
            // Alternate a preferred frame helper with an ordinary FIFO
            // admission.
            preferForeground = !(dispatcher && dispatcher->hasForegroundWork());
        }
    }
    if (!stopped) {
        ++busy;
        holdsCpuSlot = true;
    }
    if (queued && firstWaiter && busy < availableBackgroundLimit()) {
        lock.unlock();
        admission.notify_all();
        lock.lock();
    }
    return !stopped;
}

void BatchWorkerPool::Impl::Shared::releaseSlot() {
    holdsCpuSlot = false;
    --busy;
}

bool BatchWorkerPool::tryRunBackground(const std::function<bool()>& cancelled,
                                       const std::function<void()>& work) {
    if (holdsCpuSlot || foregroundActive) {
        if (cancelled && cancelled()) {
            return false;
        }
        work();
        return true;
    }
    auto& state = Impl::Shared::get();
    {
        std::unique_lock lock(state.mutex);
        if (!state.acquireSlot(lock, cancelled)) {
            return false;
        }
    }
    struct Release {
        Impl::Shared& state;
        ~Release() {
            bool wake;
            {
                std::lock_guard lock(state.mutex);
                state.releaseSlot();
                wake = state.firstWaiter != nullptr;
            }
            if (wake) {
                state.admission.notify_all();
            }
        }
    } release{state};
    work();
    return true;
}

void BatchWorkerPool::notifyBackgroundWaiters() {
    // Synchronize the external cancellation flag with the condition-variable
    // wait.
    auto& state = Impl::Shared::get();
    {
        std::lock_guard lock(state.mutex);
        if (!state.firstWaiter) {
            return;
        }
    }
    state.admission.notify_all();
}

void BatchWorkerPool::Impl::Shared::withoutCpuSlot(
    const std::function<void()>& wait) {
    const bool foreground = foregroundActive;
    if (!holdsCpuSlot && !foreground) {
        wait();
        return;
    }
    // The worker entry owns this Impl until its callbacks (including wait)
    // return. Nested waits in one callback can park the physical worker only
    // once.
    Impl* parked = workerParked ? nullptr : workerPool_;
    {
        std::lock_guard lock(mutex);
        if (foreground) {
            setForegroundActive(false);
        } else {
            releaseSlot();
        }
        if (parked) {
            ++parked->parkedWorkers_;
            try {
                parked->ensureWorkers();
            } catch (...) {
                --parked->parkedWorkers_;
                if (foreground) {
                    setForegroundActive(true);
                } else {
                    ++busy;
                    holdsCpuSlot = true;
                }
                throw;
            }
            workerParked = true;
        }
    }
    admission.notify_all();
    struct Resume {
        Shared& state;
        bool foreground;
        Impl* parked;
        ~Resume() {
            std::unique_lock lock(state.mutex);
            if (foreground) {
                state.setForegroundActive(true);
            } else {
                state.acquireSlot(lock, {});
            }
            if (parked) {
                --parked->parkedWorkers_;
                workerParked = false;
            }
        }
    } resume{*this, foreground, parked};
    wait();
}

bool BatchWorkerPool::Impl::stop() {
    {
        std::lock_guard lock(shared_.mutex);
        if (stopping_) {
            return false;
        }
        stopping_ = true;
    }
    dispatch_.notify_all();
    shared_.admission.notify_all();
    return true;
}

void BatchWorkerPool::Impl::join() {
    std::call_once(joined_, [this] {
        {
            std::unique_lock lock(shared_.mutex);
            drained_.wait(lock, [this] {
                return !activeCallers_ && tasks_.empty() && !busyWorkers_;
            });
            // Until this point a running callback can still submit a
            // dependency.
            sealed_ = true;
        }
        dispatch_.notify_all();
        shared_.admission.notify_all();
        for (auto& worker : workers_) {
            worker.join();
        }
    });
}

void BatchWorkerPool::Impl::shutdown() {
    const bool first = stop();
    if (workerPool_ || executingTask || holdsCpuSlot || foregroundActive) {
        if (first) {
            shared_.retire(shared_from_this());
        }
    } else {
        join();
    }
}

void BatchWorkerPool::Impl::requireAdmission() const {
    if (sealed_ || (stopping_ && !executingTask && !insideBatch)) {
        throw std::logic_error("Batch worker pool is stopping");
    }
}

void BatchWorkerPool::Impl::submit(const std::shared_ptr<Task>& task) {
    {
        std::lock_guard lock(shared_.mutex);
        requireAdmission();
        const auto entry = enqueue(task);
        shared_.revision.fetch_add(1, std::memory_order_relaxed);
        try {
            ensureWorkers();
        } catch (...) {
            tasks_.erase(entry);
            throw;
        }
    }
    dispatch_.notify_one();
}

void BatchWorkerPool::Impl::ensureWorkers() {
    const auto limit = backgroundLimit();
    const auto helperLimit = shared_.availableBackgroundLimit();
    const auto available = helperLimit - std::min(helperLimit, shared_.busy);
    auto forBatches = busyWorkers_ + available;
    // A foreground batch entering behind external slot holders needs one
    // dispatcher to claim a slot when those holders yield.
    if (helperLimit && hasForegroundWork() && busyWorkers_ == parkedWorkers_) {
        forBatches = std::max(forBatches, parkedWorkers_ + 1);
    }
    auto desired =
        std::min(limit + parkedWorkers_, busyWorkers_ + tasks_.size());
    for (const auto* batch : queued_) {
        if (desired >= forBatches) {
            break;
        }
        const auto next = batch->next.load(std::memory_order_relaxed);
        if (next < batch->count &&
            !batch->stop.load(std::memory_order_relaxed)) {
            desired += std::min(batch->count - next, forBatches - desired);
        }
    }
    while (workers_.size() < desired) {
        auto state = shared_from_this();
        try {
            workers_.emplace_back([state = std::move(state)] {
                state->workerLoop();
            });
        } catch (const std::exception&) {
            // A synchronous caller or existing workers can finish the work
            // when an optional helper's thread or storage is unavailable.
            if (workers_.empty() && !tasks_.empty()) {
                throw;
            }
            break;
        }
    }
}

void BatchWorkerPool::Impl::Batch::execute(std::size_t index) {
    const bool nested = std::exchange(insideBatch, true);
    try {
        work(index);
    } catch (...) {
        if (!stop.exchange(true, std::memory_order_acq_rel)) {
            failure = std::current_exception();
        }
    }
    insideBatch = nested;
}

void BatchWorkerPool::Impl::enterCaller(bool foreground) {
    ++activeCallers_;
    if (foreground) {
        shared_.setForegroundActive(true);
    }
}

void BatchWorkerPool::Impl::leaveCaller(bool foreground) {
    bool wake;
    bool drained;
    {
        std::lock_guard lock(shared_.mutex);
        if (foreground) {
            shared_.setForegroundActive(false);
        }
        wake = foreground && shared_.firstWaiter;
        drained = !--activeCallers_ && stopping_;
    }
    if (wake) {
        shared_.admission.notify_all();
    }
    if (drained) {
        drained_.notify_all();
    }
}

void BatchWorkerPool::Impl::runSerial(const std::function<void()>& work) {
    if (insideBatch && (holdsCpuSlot || foregroundActive)) {
        work();
        return;
    }
    const bool foreground = !holdsCpuSlot && !foregroundActive;
    {
        std::lock_guard lock(shared_.mutex);
        requireAdmission();
        enterCaller(foreground);
    }
    struct Restore {
        Impl& pool;
        bool foreground;
        bool nested = std::exchange(insideBatch, true);
        ~Restore() {
            insideBatch = nested;
            pool.leaveCaller(foreground);
        }
    } restore{*this, foreground};
    work();
}

void BatchWorkerPool::run(std::size_t count,
                          const std::function<void(std::size_t)>& work) const {
    if (count == 0) {
        return;
    }
    const auto owner = owner_;
    if (count == 1 || (insideBatch && (holdsCpuSlot || foregroundActive))) {
        owner->impl->runSerial([&] {
            for (std::size_t i = 0; i < count; ++i) {
                work(i);
            }
        });
        return;
    }
    owner->impl->run(count, work);
}

void BatchWorkerPool::Impl::run(std::size_t count,
                                const std::function<void(std::size_t)>& work) {
    Batch batch{count, work, !holdsCpuSlot};
    const bool foreground = batch.foreground && !foregroundActive;
    bool queued = false;
    {
        std::unique_lock lock(shared_.mutex);
        requireAdmission();
        enterCaller(foreground);
        try {
            if (fileWorkerCount() > 1 &&
                (batch.foreground ||
                 shared_.busy < shared_.availableBackgroundLimit())) {
                const auto position =
                    batch.foreground
                        ? std::find_if(queued_.begin(), queued_.end(),
                                       [](const Batch* pending) {
                                           return !pending->foreground;
                                       })
                        : queued_.end();
                queued_.insert(position, &batch);
                queued = true;
                ensureWorkers();
            }
        } catch (...) {
            if (queued) {
                std::erase(queued_, &batch);
            }
            lock.unlock();
            leaveCaller(foreground);
            throw;
        }
    }
    if (queued) {
        dispatch_.notify_all();
        shared_.admission.notify_all();
    }
    // The synchronous caller owns the first shard even under full load.
    batch.execute(0);
    while (!batch.stop.load(std::memory_order_acquire)) {
        const auto index = batch.next.fetch_add(1, std::memory_order_relaxed);
        if (index >= count) {
            break;
        }
        batch.execute(index);
    }
    if (queued) {
        bool waiting;
        bool wake;
        {
            std::lock_guard lock(shared_.mutex);
            std::erase(queued_, &batch);
            waiting = batch.active != 0;
            wake = shared_.firstWaiter != nullptr;
        }
        if (wake) {
            shared_.admission.notify_all();
        }
        if (waiting) {
            shared_.withoutCpuSlot([&] {
                std::unique_lock lock(shared_.mutex);
                batch.finished.wait(lock, [&] {
                    return !batch.active;
                });
            });
        }
    }
    leaveCaller(foreground);
    if (batch.failure) {
        std::rethrow_exception(batch.failure);
    }
}

void BatchWorkerPool::Impl::workerLoop() {
    workerPool_ = this;
    std::unique_lock lock(shared_.mutex);
    const auto unavailable = [this] {
        return tasks_.empty() && queued_.empty();
    };
    for (;;) {
        dispatch_.wait(lock, [&] {
            return sealed_ || !unavailable();
        });
        if (sealed_) {
            break;
        }
        if (!shared_.acquireSlot(lock, unavailable, this)) {
            continue;
        }
        while (!queued_.empty()) {
            Batch& batch = *queued_.front();
            if (!batch.stop.load(std::memory_order_acquire) &&
                batch.next.load(std::memory_order_relaxed) < batch.count) {
                break;
            }
            queued_.pop_front();
        }
        if (!tasks_.empty() &&
            (queued_.empty() ||
             (!queued_.front()->foreground && preferTask_))) {
            auto task = takeTask();
            preferTask_ = false;
            ++busyWorkers_;
            lock.unlock();
            task->execute();
            task.reset();
            lock.lock();
            --busyWorkers_;
        } else if (!queued_.empty()) {
            Batch& batch = *queued_.front();
            const auto index =
                batch.next.fetch_add(1, std::memory_order_relaxed);
            if (index + 1 >= batch.count) {
                queued_.pop_front();
            }
            if (index < batch.count) {
                preferTask_ = true;
                ++batch.active;
                ++busyWorkers_;
                // In the uncontended case claim further shards without touching
                // the dispatcher mutex. New callers, queued tasks and admission
                // waiters cause the helper to yield at the next shard boundary.
                const auto revision =
                    shared_.revision.load(std::memory_order_relaxed);
                const bool keepHelping = !shared_.firstWaiter &&
                                         (batch.foreground || tasks_.empty());
                lock.unlock();
                auto current = index;
                do {
                    batch.execute(current);
                    if (!keepHelping ||
                        batch.stop.load(std::memory_order_acquire) ||
                        shared_.revision.load(std::memory_order_relaxed) !=
                            revision) {
                        break;
                    }
                    current =
                        batch.next.fetch_add(1, std::memory_order_relaxed);
                } while (current < batch.count);
                lock.lock();
                --busyWorkers_;
                if (!--batch.active) {
                    batch.finished.notify_one();
                }
            }
        }
        shared_.releaseSlot();
        const bool wake = shared_.firstWaiter != nullptr;
        const bool drained = stopping_ && !busyWorkers_ && tasks_.empty();
        if (wake || drained) {
            lock.unlock();
            if (wake) {
                shared_.admission.notify_all();
            }
            if (drained) {
                drained_.notify_all();
            }
            lock.lock();
        }
    }
    workerPool_ = nullptr;
}
#endif

#ifdef __EMSCRIPTEN__
bool BatchWorkerPool::tryRunBackground(const std::function<bool()>& cancelled,
                                       const std::function<void()>& work) {
    if (cancelled && cancelled()) {
        return false;
    }
    work();
    return true;
}

void BatchWorkerPool::notifyBackgroundWaiters() {}
#endif

void BatchWorkerPool::withoutCpuSlot(const std::function<void()>& wait) {
#ifdef __EMSCRIPTEN__
    wait();
#else
    if (!holdsCpuSlot && !foregroundActive) {
        wait();
    } else {
        Impl::Shared::get().withoutCpuSlot(wait);
    }
#endif
}

void BatchWorkerPool::shutdown() {
#ifndef __EMSCRIPTEN__
    BatchWorkerPool::Impl::Shared::get().drain();
#endif
}

void BatchWorkerPool::runRanges(
    std::size_t count, std::size_t minChunkSize,
    const std::function<void(std::size_t, std::size_t)>& work) const {
    if (count == 0) {
        return;
    }
    const std::size_t chunkFloor = std::max<std::size_t>(1, minChunkSize);
    const std::size_t workers = fileWorkerCount();
    const std::size_t targetChunks = std::min(count / chunkFloor, workers * 4);
    if (workers == 1 || targetChunks <= 1) {
#ifdef __EMSCRIPTEN__
        run(1, [&](std::size_t) {
            work(0, count);
        });
#else
        const auto owner = owner_;
        owner->impl->runSerial([&] {
            work(0, count);
        });
#endif
        return;
    }
    const std::size_t chunkSize = 1 + (count - 1) / targetChunks;
    const std::size_t chunkCount = 1 + (count - 1) / chunkSize;
    run(chunkCount, [&](std::size_t chunkIndex) {
        const std::size_t begin = chunkIndex * chunkSize;
        work(begin, begin + std::min(chunkSize, count - begin));
    });
}

BatchWorkerPool::~BatchWorkerPool() = default;

}  // namespace ludork::standard
