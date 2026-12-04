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
#include <mutex>
#include <thread>
#include <vector>

namespace ludork::standard {

struct BatchWorkerPool::Impl : std::enable_shared_from_this<Impl> {
    void shutdown();
    void submit(std::shared_ptr<Task> task);
    void run(std::size_t count, const std::function<void(std::size_t)>& work);
#ifndef __EMSCRIPTEN__
    static bool tryRunBackground(const std::function<bool()>& cancelled,
                                 const std::function<void()>& work);
    static void notifyBackgroundWaiters();
    static void withoutCpuSlot(const std::function<void()>& wait);
#endif

private:
    std::shared_ptr<Task> takeTask();
    std::deque<std::shared_ptr<Task>> tasks_;
#ifdef __EMSCRIPTEN__
    BackgroundTask worker_;
    bool dispatching_ = false;
#else
    struct Batch {
        void execute(std::size_t index);
        std::size_t count;
        const std::function<void(std::size_t)>& work;
        bool foreground;
        std::atomic<std::size_t> next{1};
        std::atomic_bool stop{false};
        std::size_t active{};
        std::exception_ptr failure;
        std::condition_variable finished;
    };

    void ensureWorkers();
    void workerLoop();
    static bool acquireSlot(std::unique_lock<std::mutex>& lock,
                            const std::function<bool()>& cancelled,
                            Impl* dispatcher = nullptr);
    static void releaseSlot();
    static void setForegroundActive(bool active);
    static std::size_t availableBackgroundLimit();
    bool hasForegroundWork() const;
    struct Waiter {
        explicit Waiter(Impl* dispatcher);
        ~Waiter();
        static Waiter* nextAdmission();
        Impl* dispatcher;
        Waiter* previous{};
        Waiter* next{};
    };

    // Retiring workers and newly acquired pools share the same execution limit.
    static std::mutex mutex_;
    static std::condition_variable ready_;
    static std::size_t busy_;
    static std::size_t foregroundCallers_;
    static std::atomic_size_t revision_;
    static Waiter* firstWaiter_;
    static Waiter* lastWaiter_;
    static bool preferForeground_;
    static thread_local Impl* workerPool_;
    std::size_t busyWorkers_{};
    std::size_t parkedWorkers_{};
    std::deque<Batch*> queued_;
    std::vector<std::thread> workers_;
    bool preferTask_ = true;
    bool stopping_{};
    bool detached_{};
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
