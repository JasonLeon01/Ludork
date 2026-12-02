#pragma once

#include <BatchWorkerPool.hpp>

#include <atomic>
#ifdef __EMSCRIPTEN__
#include <BackgroundTask.hpp>
#endif
#include <condition_variable>
#include <deque>
#include <exception>
#include <mutex>
#include <thread>
#include <vector>

namespace ludork::standard {

struct BatchWorkerPool::Impl : std::enable_shared_from_this<Impl> {
    void shutdown();
    void submit(std::shared_ptr<Task> task);
    void run(std::size_t count, const std::function<void(std::size_t)>& work);

private:
    std::shared_ptr<Task> takeTask();
    std::deque<std::shared_ptr<Task>> tasks_;
#ifdef __EMSCRIPTEN__
    BackgroundTask worker_;
    bool dispatching_ = false;
#else
    struct Batch {
        std::size_t count;
        const std::function<void(std::size_t)>& work;
        std::atomic<std::size_t> next{0};
        std::atomic_bool stop{false};
        std::size_t active{};
        std::exception_ptr failure;
        std::condition_variable finished;
    };

    void ensureWorkers(std::size_t additionalWorkers);
    void workerLoop();

    // Retiring workers and newly acquired pools share the same execution limit.
    static std::mutex mutex_;
    static std::condition_variable ready_;
    static std::size_t busy_;
    std::size_t busyWorkers_{};
    std::deque<Batch*> queued_;
    std::vector<std::thread> workers_;
    std::size_t callers_{};
    bool stopping_{};
#endif
};

// Facades own the shutdown boundary. Dispatchers retain only the queue and
// worker state, so the last facade may be released from inside a callback.
struct BatchWorkerPool::Owner {
    static std::shared_ptr<Owner> acquire();
    ~Owner();
    std::shared_ptr<Impl> impl = std::make_shared<Impl>();
};

}  // namespace ludork::standard
