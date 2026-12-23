#pragma once

#include <StandardApi.hpp>

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <utility>

namespace ludork::standard {

class LUDORK_STANDARD_API BackgroundTask {
    static constexpr double DefaultPollMilliseconds = 2.0;

public:
#ifdef __EMSCRIPTEN__
    class LUDORK_STANDARD_API FrameBudget {
    public:
        FrameBudget() noexcept;
        ~FrameBudget();
        FrameBudget(const FrameBudget&) = delete;
        FrameBudget& operator=(const FrameBudget&) = delete;

    private:
        friend class BackgroundTask;
        static FrameBudget* current_;
        FrameBudget* previous_;
        double remainingMilliseconds_ = 8.0;
    };

    class Condition {
    public:
        Condition() noexcept = default;
        Condition(const Condition&) = delete;
        Condition& operator=(const Condition&) = delete;
        void notify_one() noexcept {
            ++generation_;
        }
        void notify_all() noexcept {
            ++generation_;
        }

    private:
        friend class BackgroundTask;
        std::uint64_t generation_{};
    };
#else
    using Condition = std::condition_variable;
#endif

    BackgroundTask() noexcept;
    explicit BackgroundTask(std::function<void()> work);
    ~BackgroundTask();
    BackgroundTask(BackgroundTask&&) noexcept;
    BackgroundTask& operator=(BackgroundTask&&) noexcept;
    BackgroundTask(const BackgroundTask&) = delete;
    BackgroundTask& operator=(const BackgroundTask&) = delete;

    bool joinable() const noexcept;
    void join();
    static bool isInTask() noexcept;
#ifdef __EMSCRIPTEN__
    static const void* currentFiber() noexcept;
#endif
    static void poll(double milliseconds = DefaultPollMilliseconds);
    static void pollFrameTasks();
    static void yield();
#ifdef __EMSCRIPTEN__
    static void yieldIfNeeded();
#else
    static void yieldIfNeeded() {}
#endif
    static void waitUntil(Condition& condition,
                          std::unique_lock<std::mutex>& lock,
                          std::chrono::steady_clock::time_point deadline);

#ifdef __EMSCRIPTEN__
    template <class Predicate>
    static void wait(Condition& condition, std::unique_lock<std::mutex>& lock,
                     Predicate ready) {
        while (!ready()) {
            waitUntil(condition, lock,
                      std::chrono::steady_clock::time_point::max());
        }
    }
#endif

    template <class Predicate>
    static void wait(std::condition_variable& condition,
                     std::unique_lock<std::mutex>& lock, Predicate ready) {
#ifdef __EMSCRIPTEN__
        static_cast<void>(condition);
        while (!ready()) {
            lock.unlock();
            poll();
            yield();
            lock.lock();
        }
#else
        condition.wait(lock, std::move(ready));
#endif
    }

private:
    void finish() noexcept;
#ifdef __EMSCRIPTEN__
    friend class BatchWorkerPool;
    void detach() noexcept;
#endif
    struct Impl;
    std::shared_ptr<Impl> impl_;
};

}  // namespace ludork::standard
