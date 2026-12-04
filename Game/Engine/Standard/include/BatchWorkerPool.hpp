#pragma once

#include <StandardApi.hpp>

#include <cstddef>
#include <functional>
#include <future>
#include <atomic>
#include <memory>

namespace ludork::standard {

class BackgroundTask;

class LUDORK_STANDARD_API BatchWorkerPool {
public:
    class LUDORK_STANDARD_API Task {
    public:
        bool ready() const;
        void wait();
        void prioritise(int priority);
        void cancel();

    private:
        friend class BatchWorkerPool;
        explicit Task(int priority, std::function<void()> work);
        void execute();
        std::atomic<int> priority_;
        std::atomic_bool cancelled_{false};
#ifdef __EMSCRIPTEN__
        std::shared_ptr<BackgroundTask> fiber_;
#else
        std::atomic_bool started_{false};
#endif
        std::packaged_task<void()> work_;
        std::shared_future<void> finished_;
    };

    BatchWorkerPool();
    ~BatchWorkerPool();

    std::shared_ptr<Task> submit(int priority,
                                 std::function<void()> work) const;
    void run(std::size_t count,
             const std::function<void(std::size_t)>& work) const;
    void runRanges(
        std::size_t count, std::size_t minChunkSize,
        const std::function<void(std::size_t, std::size_t)>& work) const;
    // Run on the caller using the shared CPU budget. The cancellation check
    // must not block or acquire a service lock. False means work did not run.
    static bool tryRunBackground(const std::function<bool()>& cancelled,
                                 const std::function<void()>& work);
    // Wake pending admissions after publishing a cancellation.
    static void notifyBackgroundWaiters();
    // Release participation across a dependency wait. The callback must
    // release its service locks before returning to reacquire the CPU slot.
    static void withoutCpuSlot(const std::function<void()>& wait);

private:
    struct Impl;
    struct Owner;
    std::shared_ptr<Owner> owner_;
};

}  // namespace ludork::standard
