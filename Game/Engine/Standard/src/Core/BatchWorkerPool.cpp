#include <BatchWorkerPool.hpp>

#include <FileWorkers.hpp>
#include <algorithm>
#include <chrono>
#include <utility>
#include "BatchWorkerPoolImpl.hpp"
#ifdef __EMSCRIPTEN__
#include <BackgroundTask.hpp>
#else
#include <system_error>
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

BatchWorkerPool::Task::Task(int priority, std::function<void()> work)
    : priority_(priority),
      work_([this, pending = std::move(work)]() mutable {
          auto work = std::move(pending);
          if (!cancelled_.load()) {
              work();
          }
      }),
      finished_(work_.get_future()) {}

void BatchWorkerPool::Task::execute() {
#ifdef __EMSCRIPTEN__
    if (ready()) {
        return;
    }
    if (!fiber_) {
        fiber_ = std::make_shared<BackgroundTask>([this] {
            work_();
        });
    }
    auto fiber = fiber_;
    fiber->join();
    fiber_.reset();
#else
    if (!started_.exchange(true, std::memory_order_acq_rel)) {
        struct Running {
            bool previous = std::exchange(executingTask, true);
            ~Running() {
                executingTask = previous;
            }
        } running;
        auto work = std::move(work_);
        work();
    }
#endif
}

bool BatchWorkerPool::Task::ready() const {
    return finished_.wait_for(std::chrono::seconds(0)) ==
           std::future_status::ready;
}

void BatchWorkerPool::Task::wait() {
    const auto finished = finished_;
#ifdef __EMSCRIPTEN__
    if (!ready()) {
        execute();
    }
#else
    const auto pending = [&] {
        return finished.wait_for(std::chrono::seconds(0)) !=
               std::future_status::ready;
    };
    if ((holdsCpuSlot || foregroundActive) && pending()) {
        execute();
    }
    if (pending()) {
        withoutCpuSlot([&] {
            finished.wait();
        });
    }
#endif
    finished.get();
}

void BatchWorkerPool::Task::prioritise(int priority) {
    int current = priority_.load();
    while (current < priority &&
           !priority_.compare_exchange_weak(current, priority)) {}
}

void BatchWorkerPool::Task::cancel() {
    cancelled_.store(true);
}

std::shared_ptr<BatchWorkerPool::Task> BatchWorkerPool::submit(
    int priority, std::function<void()> work) const {
    auto task = std::shared_ptr<Task>(new Task(priority, std::move(work)));
    owner_->impl->submit(task);
    return task;
}

std::shared_ptr<BatchWorkerPool::Task> BatchWorkerPool::Impl::takeTask() {
    auto next = std::max_element(
        tasks_.begin(), tasks_.end(), [](const auto& a, const auto& b) {
            return a->priority_.load() < b->priority_.load();
        });
    auto task = std::move(*next);
    tasks_.erase(next);
    return task;
}
std::shared_ptr<BatchWorkerPool::Owner> BatchWorkerPool::Owner::acquire() {
    static std::mutex mutex;
    static std::weak_ptr<Owner> current;
    std::lock_guard lock(mutex);
    auto pool = current.lock();
    if (!pool) {
        pool = std::make_shared<Owner>();
        current = pool;
    }
    return pool;
}

BatchWorkerPool::BatchWorkerPool() : owner_(Owner::acquire()) {}

BatchWorkerPool::Owner::~Owner() {
    impl->shutdown();
}

#ifdef __EMSCRIPTEN__
void BatchWorkerPool::Impl::submit(std::shared_ptr<Task> task) {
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
    tasks_.push_back(std::move(task));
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

void BatchWorkerPool::run(std::size_t count,
                          const std::function<void(std::size_t)>& work) const {
    if (count == 0) {
        return;
    }
    if (insideBatch && (holdsCpuSlot || foregroundActive)) {
        for (std::size_t index = 0; index < count; ++index) {
            work(index);
        }
        return;
    }
    // A callback can release the facade which submitted this synchronous batch.
    const auto owner = owner_;
    owner->impl->run(count, work);
}

std::mutex BatchWorkerPool::Impl::mutex_;
std::condition_variable BatchWorkerPool::Impl::ready_;
std::size_t BatchWorkerPool::Impl::busy_ = 0;
std::size_t BatchWorkerPool::Impl::foregroundCallers_ = 0;
std::atomic_size_t BatchWorkerPool::Impl::revision_{};
BatchWorkerPool::Impl::Waiter* BatchWorkerPool::Impl::firstWaiter_ = nullptr;
BatchWorkerPool::Impl::Waiter* BatchWorkerPool::Impl::lastWaiter_ = nullptr;
bool BatchWorkerPool::Impl::preferForeground_ = true;
thread_local BatchWorkerPool::Impl* BatchWorkerPool::Impl::workerPool_ =
    nullptr;

// All admission links are protected by mutex_. The node lives on the waiting
// thread's stack so restoring a slot after an exception never has to allocate a
// ticket.
BatchWorkerPool::Impl::Waiter::Waiter(Impl* pool)
    : dispatcher(pool), previous(lastWaiter_) {
    if (previous) {
        previous->next = this;
    } else {
        firstWaiter_ = this;
    }
    lastWaiter_ = this;
    revision_.fetch_add(1, std::memory_order_relaxed);
}

BatchWorkerPool::Impl::Waiter::~Waiter() {
    if (next) {
        next->previous = previous;
    } else {
        lastWaiter_ = previous;
    }
    if (previous) {
        previous->next = next;
    } else {
        firstWaiter_ = next;
    }
    if (firstWaiter_) {
        ready_.notify_all();
    }
}

BatchWorkerPool::Impl::Waiter* BatchWorkerPool::Impl::Waiter::nextAdmission() {
    if (preferForeground_) {
        for (auto* waiter = firstWaiter_; waiter; waiter = waiter->next) {
            if (waiter->dispatcher && waiter->dispatcher->hasForegroundWork()) {
                return waiter;
            }
        }
    }
    return firstWaiter_;
}

void BatchWorkerPool::Impl::setForegroundActive(bool active) {
    foregroundActive = active;
    if (active) {
        ++foregroundCallers_;
    } else {
        --foregroundCallers_;
    }
    revision_.fetch_add(1, std::memory_order_relaxed);
    ready_.notify_all();
}

std::size_t BatchWorkerPool::Impl::availableBackgroundLimit() {
    const auto processors = fileWorkerCount();
    if (processors == 1) {
        return 1;
    }
    return processors -
           std::clamp(foregroundCallers_, std::size_t{1}, processors);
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

bool BatchWorkerPool::Impl::acquireSlot(std::unique_lock<std::mutex>& lock,
                                        const std::function<bool()>& cancelled,
                                        Impl* dispatcher) {
    if (cancelled && cancelled()) {
        return false;
    }
    if (busy_ >= availableBackgroundLimit() || firstWaiter_) {
        Waiter waiter(dispatcher);
        bool stopped = false;
        ready_.wait(lock, [&] {
            stopped = cancelled && cancelled();
            return stopped || (busy_ < availableBackgroundLimit() &&
                               Waiter::nextAdmission() == &waiter);
        });
        if (stopped) {
            return false;
        }
        // Alternate a preferred frame helper with an ordinary FIFO admission.
        preferForeground_ = !(dispatcher && dispatcher->hasForegroundWork());
    }
    ++busy_;
    holdsCpuSlot = true;
    return true;
}

void BatchWorkerPool::Impl::releaseSlot() {
    holdsCpuSlot = false;
    --busy_;
    ready_.notify_all();
}

bool BatchWorkerPool::Impl::tryRunBackground(
    const std::function<bool()>& cancelled, const std::function<void()>& work) {
    if (holdsCpuSlot || foregroundActive) {
        if (cancelled && cancelled()) {
            return false;
        }
        work();
        return true;
    }
    {
        std::unique_lock lock(mutex_);
        if (!acquireSlot(lock, cancelled)) {
            return false;
        }
    }
    struct Release {
        ~Release() {
            std::lock_guard lock(mutex_);
            releaseSlot();
        }
    } release;
    work();
    return true;
}

void BatchWorkerPool::Impl::notifyBackgroundWaiters() {
    // Synchronize the external cancellation flag with the condition-variable
    // wait.
    std::lock_guard lock(mutex_);
    ready_.notify_all();
}

void BatchWorkerPool::Impl::withoutCpuSlot(const std::function<void()>& wait) {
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
        std::lock_guard lock(mutex_);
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
                    ++busy_;
                    holdsCpuSlot = true;
                }
                throw;
            }
            workerParked = true;
        }
    }
    struct Resume {
        bool foreground;
        Impl* parked;
        ~Resume() {
            std::unique_lock lock(mutex_);
            if (foreground) {
                setForegroundActive(true);
            } else {
                acquireSlot(lock, {});
            }
            if (parked) {
                --parked->parkedWorkers_;
                workerParked = false;
            }
        }
    } resume{foreground, parked};
    wait();
}

void BatchWorkerPool::Impl::shutdown() {
    {
        std::lock_guard lock(mutex_);
        stopping_ = true;
        ready_.notify_all();
        if (workerPool_ || executingTask) {
            detached_ = true;
            for (auto& worker : workers_) {
                worker.detach();
            }
            return;
        }
    }
    withoutCpuSlot([this] {
        {
            std::unique_lock lock(mutex_);
            ready_.wait(lock, [this] {
                return tasks_.empty() && !busyWorkers_;
            });
        }
        for (auto& worker : workers_) {
            worker.join();
        }
    });
}

void BatchWorkerPool::Impl::submit(std::shared_ptr<Task> task) {
    {
        std::lock_guard lock(mutex_);
        tasks_.push_back(std::move(task));
        revision_.fetch_add(1, std::memory_order_relaxed);
        try {
            ensureWorkers();
        } catch (...) {
            tasks_.pop_back();
            throw;
        }
    }
    ready_.notify_all();
}

void BatchWorkerPool::Impl::ensureWorkers() {
    const auto limit = backgroundLimit();
    const auto helperLimit = availableBackgroundLimit();
    const auto available = helperLimit - std::min(helperLimit, busy_);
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
        try {
            workers_.emplace_back([state = shared_from_this()] {
                state->workerLoop();
            });
        } catch (const std::system_error&) {
            if (workers_.empty() && !tasks_.empty()) {
                throw;
            }
            break;
        }
        if (detached_) {
            workers_.back().detach();
        }
    }
}

void BatchWorkerPool::Impl::Batch::execute(std::size_t index) {
    const bool nested = std::exchange(insideBatch, true);
    try {
        work(index);
    } catch (...) {
        std::lock_guard lock(mutex_);
        if (!failure) {
            failure = std::current_exception();
        }
        stop.store(true, std::memory_order_release);
    }
    insideBatch = nested;
}

void BatchWorkerPool::Impl::run(std::size_t count,
                                const std::function<void(std::size_t)>& work) {
    Batch batch{count, work, !holdsCpuSlot};
    bool queued = false;
    {
        std::lock_guard lock(mutex_);
        if (batch.foreground) {
            setForegroundActive(true);
        }
        try {
            if (count > 1 && fileWorkerCount() > 1 &&
                (batch.foreground || busy_ < availableBackgroundLimit())) {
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
                ready_.notify_all();
            }
        } catch (...) {
            if (queued) {
                std::erase(queued_, &batch);
            }
            if (batch.foreground) {
                setForegroundActive(false);
            }
            throw;
        }
    }
    // Index zero belongs to the synchronous caller even if all workers are
    // occupied.
    batch.execute(0);
    while (!batch.stop.load(std::memory_order_acquire)) {
        const auto index = batch.next.fetch_add(1, std::memory_order_relaxed);
        if (index >= count) {
            break;
        }
        batch.execute(index);
    }
    bool waiting = false;
    {
        std::lock_guard lock(mutex_);
        if (batch.foreground) {
            setForegroundActive(false);
        }
        if (queued) {
            std::erase(queued_, &batch);
            waiting = batch.active != 0;
            ready_.notify_all();
        }
    }
    if (waiting) {
        withoutCpuSlot([&] {
            std::unique_lock lock(mutex_);
            batch.finished.wait(lock, [&] {
                return batch.active == 0;
            });
        });
    }
    if (batch.failure) {
        std::rethrow_exception(batch.failure);
    }
}

void BatchWorkerPool::Impl::workerLoop() {
    workerPool_ = this;
    std::unique_lock lock(mutex_);
    const auto unavailable = [this] {
        return tasks_.empty() && queued_.empty();
    };
    for (;;) {
        ready_.wait(lock, [&] {
            return stopping_ || !unavailable();
        });
        if (stopping_ && tasks_.empty() && queued_.empty()) {
            break;
        }
        if (!acquireSlot(lock, unavailable, this)) {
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
                const auto revision = revision_.load(std::memory_order_relaxed);
                const bool keepHelping =
                    !firstWaiter_ && (batch.foreground || tasks_.empty());
                lock.unlock();
                auto current = index;
                do {
                    batch.execute(current);
                    if (!keepHelping ||
                        batch.stop.load(std::memory_order_acquire) ||
                        revision_.load(std::memory_order_relaxed) != revision) {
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
        releaseSlot();
    }
    workerPool_ = nullptr;
}
#endif

bool BatchWorkerPool::tryRunBackground(const std::function<bool()>& cancelled,
                                       const std::function<void()>& work) {
#ifdef __EMSCRIPTEN__
    if (cancelled && cancelled()) {
        return false;
    }
    work();
    return true;
#else
    return Impl::tryRunBackground(cancelled, work);
#endif
}

void BatchWorkerPool::notifyBackgroundWaiters() {
#ifndef __EMSCRIPTEN__
    Impl::notifyBackgroundWaiters();
#endif
}

void BatchWorkerPool::withoutCpuSlot(const std::function<void()>& wait) {
#ifdef __EMSCRIPTEN__
    wait();
#else
    Impl::withoutCpuSlot(wait);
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
    if (workers <= 1 || count <= chunkFloor) {
        run(1, [&](std::size_t) {
            work(0, count);
        });
        return;
    }
    const std::size_t targetChunks = std::min(count / chunkFloor, workers * 4);
    if (targetChunks <= 1) {
        run(1, [&](std::size_t) {
            work(0, count);
        });
        return;
    }
    const std::size_t chunkSize = (count + targetChunks - 1) / targetChunks;
    const std::size_t chunkCount = (count + chunkSize - 1) / chunkSize;
    run(chunkCount, [&](std::size_t chunkIndex) {
        const std::size_t begin = chunkIndex * chunkSize;
        const std::size_t end = std::min(count, begin + chunkSize);
        if (begin < end) {
            work(begin, end);
        }
    });
}

BatchWorkerPool::~BatchWorkerPool() = default;

}  // namespace ludork::standard
