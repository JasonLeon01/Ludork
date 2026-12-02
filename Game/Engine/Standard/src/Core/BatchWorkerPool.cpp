#include <BatchWorkerPool.hpp>

#include <FileWorkers.hpp>
#include <algorithm>
#include <chrono>
#include "BatchWorkerPoolImpl.hpp"
#ifdef __EMSCRIPTEN__
#include <BackgroundTask.hpp>
#else
#include <system_error>
#endif

namespace ludork::standard {
#ifndef __EMSCRIPTEN__
namespace {
thread_local bool isBatchWorker = false;
}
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
    std::call_once(started_, [this] {
        work_();
    });
#endif
}

bool BatchWorkerPool::Task::ready() const {
    return finished_.wait_for(std::chrono::seconds(0)) ==
           std::future_status::ready;
}

void BatchWorkerPool::Task::wait() {
#ifdef __EMSCRIPTEN__
    if (!ready()) {
        execute();
    }
#else
    if (isBatchWorker && !ready()) {
        execute();
    }
#endif
    finished_.get();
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
    if (isBatchWorker) {
        for (std::size_t index = 0; index < count; ++index) {
            work(index);
        }
        return;
    }
    owner_->impl->run(count, work);
}

std::mutex BatchWorkerPool::Impl::mutex_;
std::condition_variable BatchWorkerPool::Impl::ready_;
std::size_t BatchWorkerPool::Impl::busy_ = 0;

void BatchWorkerPool::Impl::shutdown() {
    {
        std::lock_guard lock(mutex_);
        stopping_ = true;
    }
    ready_.notify_all();
    for (auto& worker : workers_) {
        if (isBatchWorker) {
            worker.detach();
        } else {
            worker.join();
        }
    }
}

void BatchWorkerPool::Impl::submit(std::shared_ptr<Task> task) {
    {
        std::lock_guard lock(mutex_);
        ensureWorkers(tasks_.size() + 1);
        tasks_.push_back(std::move(task));
    }
    ready_.notify_all();
}

void BatchWorkerPool::Impl::ensureWorkers(std::size_t additionalWorkers) {
    const auto limit = fileWorkerCount() - callers_;
    const auto activeWorkers = busyWorkers_;
    auto desired =
        activeWorkers + std::min(additionalWorkers, limit - activeWorkers);
    for (const auto* batch : queued_) {
        if (desired >= limit) {
            break;
        }
        if (batch->stop.load(std::memory_order_relaxed)) {
            continue;
        }
        const auto next = batch->next.load(std::memory_order_relaxed);
        if (next < batch->count) {
            desired += std::min(batch->count - next, limit - desired);
        }
    }
    // A submitted job must have a worker to wake once a participating caller
    // leaves.
    if (additionalWorkers && workers_.empty()) {
        desired = std::max<std::size_t>(desired, 1);
    }
    while (workers_.size() < desired) {
        try {
            workers_.emplace_back([state = shared_from_this()] {
                state->workerLoop();
            });
        } catch (const std::system_error&) {
            if (workers_.empty()) {
                throw;
            }
            break;
        }
    }
}

void BatchWorkerPool::Impl::run(std::size_t count,
                                const std::function<void(std::size_t)>& work) {
    Batch batch{count, work};
    {
        std::unique_lock lock(mutex_);
        ready_.wait(lock, [&] {
            return busy_ < fileWorkerCount();
        });
        ++busy_;
        ++callers_;
        try {
            ensureWorkers(count - 1);
            queued_.push_back(&batch);
        } catch (...) {
            --callers_;
            --busy_;
            ready_.notify_all();
            throw;
        }
    }
    ready_.notify_all();

    isBatchWorker = true;
    for (;;) {
        if (batch.stop.load(std::memory_order_acquire)) {
            break;
        }
        const std::size_t index =
            batch.next.fetch_add(1, std::memory_order_relaxed);
        if (index >= count) {
            break;
        }
        try {
            work(index);
        } catch (...) {
            std::lock_guard lock(mutex_);
            if (!batch.failure) {
                batch.failure = std::current_exception();
            }
            batch.stop.store(true, std::memory_order_release);
            break;
        }
    }

    {
        std::unique_lock lock(mutex_);
        isBatchWorker = false;
        --callers_;
        --busy_;
        ready_.notify_all();
        std::erase(queued_, &batch);
        batch.finished.wait(lock, [&] {
            return batch.active == 0;
        });
    }
    if (batch.failure) {
        std::rethrow_exception(batch.failure);
    }
}

void BatchWorkerPool::Impl::workerLoop() {
    isBatchWorker = true;
    std::unique_lock lock(mutex_);
    for (;;) {
        ready_.wait(lock, [&] {
            return (stopping_ && tasks_.empty()) ||
                   (busy_ < fileWorkerCount() &&
                    (!queued_.empty() || !tasks_.empty()));
        });
        if (stopping_ && tasks_.empty()) {
            return;
        }
        if (!tasks_.empty() && (queued_.empty() || stopping_)) {
            auto task = takeTask();
            ++busy_;
            ++busyWorkers_;
            lock.unlock();
            task->execute();
            task.reset();
            lock.lock();
            --busy_;
            --busyWorkers_;
            ready_.notify_all();
            continue;
        }
        Batch* batch = nullptr;
        std::size_t index = 0;
        while (!queued_.empty()) {
            Batch* candidate = queued_.front();
            if (candidate->stop.load(std::memory_order_acquire)) {
                queued_.pop_front();
                continue;
            }
            const std::size_t claimed =
                candidate->next.fetch_add(1, std::memory_order_relaxed);
            if (claimed >= candidate->count) {
                queued_.pop_front();
                continue;
            }
            batch = candidate;
            index = claimed;
            if (claimed + 1 >= candidate->count) {
                queued_.pop_front();
            }
            break;
        }
        if (batch == nullptr) {
            continue;
        }
        ++batch->active;
        ++busyWorkers_;
        ++busy_;
        lock.unlock();

        std::exception_ptr failure;
        for (;;) {
            try {
                batch->work(index);
            } catch (...) {
                failure = std::current_exception();
                batch->stop.store(true, std::memory_order_release);
                break;
            }
            if (batch->stop.load(std::memory_order_acquire)) {
                break;
            }
            const std::size_t nextIndex =
                batch->next.fetch_add(1, std::memory_order_relaxed);
            if (nextIndex >= batch->count) {
                break;
            }
            index = nextIndex;
        }

        lock.lock();
        --busy_;
        --busyWorkers_;
        --batch->active;
        ready_.notify_all();
        if (failure && !batch->failure) {
            batch->failure = failure;
            batch->stop.store(true, std::memory_order_release);
        }
        if (batch->active == 0) {
            batch->finished.notify_one();
        }
    }
}
#endif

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
