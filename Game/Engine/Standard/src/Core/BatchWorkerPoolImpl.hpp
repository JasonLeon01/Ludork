#pragma once

#include <BatchWorkerPool.hpp>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <exception>
#include <map>
#include <mutex>
#include <thread>
#include <vector>
#ifdef __EMSCRIPTEN__
#include <BackgroundTask.hpp>
#endif

namespace ludork::standard {

struct BatchWorkerPool::Impl : std::enable_shared_from_this<Impl> {
    void shutdown();
    void submit(const std::shared_ptr<Task>& task);
    void prioritise(Task& task, int priority);
    void finishPending(Task& task, bool cancelled);

#ifndef __EMSCRIPTEN__
    struct Shared;
    explicit Impl(Shared& state);
    void run(std::size_t count, const std::function<void(std::size_t)>& work);
    void runSerial(const std::function<void()>& work);

    struct Waiter {
        Waiter(Shared& state, Impl* dispatcher);
        ~Waiter();
        Shared& state;
        Impl* dispatcher;
        Waiter* previous{};
        Waiter* next{};
    };

    struct Shared {
        static Shared& get();
        bool acquireSlot(std::unique_lock<std::mutex>& lock,
                         const std::function<bool()>& cancelled,
                         Impl* dispatcher = nullptr);
        void releaseSlot();
        void setForegroundActive(bool active);
        std::size_t availableBackgroundLimit() const;
        Waiter* nextAdmission() const;
        void withoutCpuSlot(const std::function<void()>& wait);
        void retire(std::shared_ptr<Impl> pool);
        void reap();
        void registerExitDrain(int (*registerExit)(void (*)()));
        void drain(bool disarmExit = false);

        std::mutex mutex;
        std::condition_variable admission;
        std::size_t busy{};
        std::size_t foregroundCallers{};
        std::atomic_size_t revision{};
        Waiter* firstWaiter{};
        Waiter* lastWaiter{};
        bool preferForeground = true;

        std::weak_ptr<Owner> current;
        std::vector<std::weak_ptr<Impl>> generations;
        std::shared_ptr<Impl> retired;
        std::mutex drainMutex;
        std::thread reaper;
        bool reaping{};
        bool exitDrainRegistered{};
#ifdef _WIN32
        int (*hostExit)(void (*)()){};
#endif
    };

private:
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
    bool stop();
    void join();
    void requireAdmission() const;
    void enterCaller(bool foreground);
    void leaveCaller(bool foreground);
    bool hasForegroundWork() const;

    static thread_local Impl* workerPool_;
    Shared& shared_;
    std::shared_ptr<Impl> nextRetired_;
    std::once_flag joined_;
    std::condition_variable dispatch_;
    std::condition_variable drained_;
    std::size_t activeCallers_{};
    std::size_t busyWorkers_{};
    std::size_t parkedWorkers_{};
    std::deque<Batch*> queued_;
    std::vector<std::thread> workers_;
    bool preferTask_ = true;
    bool stopping_{};
    bool sealed_{};
#else
private:
    BackgroundTask worker_;
    bool dispatching_ = false;
#endif
    struct Order {
        bool operator()(const std::pair<int, std::uint64_t>& a,
                        const std::pair<int, std::uint64_t>& b) const;
    };
    using Queue =
        std::map<std::pair<int, std::uint64_t>, std::shared_ptr<Task>, Order>;
    Queue tasks_;
    std::uint64_t nextSequence_{};
    Queue::iterator enqueue(const std::shared_ptr<Task>& task);
    std::shared_ptr<Task> takeTask();
};

struct BatchWorkerPool::Owner {
    static std::shared_ptr<Owner> acquire(
        int (*registerExit)(void (*)()) = nullptr);
    explicit Owner(std::shared_ptr<Impl> pool) noexcept;
    ~Owner();
    std::shared_ptr<Impl> impl;
};

}  // namespace ludork::standard
