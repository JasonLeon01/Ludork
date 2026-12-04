#pragma once

#include <StandardApi.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <future>
#include <atomic>
#include <memory>
#ifdef _WIN32
#include <cstdlib>
#endif

namespace ludork::standard {

#ifdef _WIN32
namespace detail {
// This trampoline and its storage belong to the calling image. Explicit
// shutdown disarms it before a dynamically loaded Standard can be unloaded.
inline int registerBatchWorkerHostExit(void (*callback)()) {
    static std::atomic<void (*)()> pending{};
    static std::atomic_bool scheduled{};
    pending.store(callback);
    if (!callback || scheduled.exchange(true)) {
        return 0;
    }
    const int result = std::atexit([] {
        scheduled.store(false);
        if (const auto finish = pending.exchange(nullptr)) {
            finish();
        }
    });
    if (result != 0) {
        pending.store(nullptr);
        scheduled.store(false);
    }
    return result;
}
}  // namespace detail
#endif

class BackgroundTask;

class LUDORK_STANDARD_API BatchWorkerPool {
    struct Impl;

public:
    class LUDORK_STANDARD_API Task {
    public:
        bool ready() const;
        void wait();
        void prioritise(int priority);
        void cancel();

    private:
        friend class BatchWorkerPool;
        Task(const std::shared_ptr<Impl>& pool, int priority,
             std::function<void()> work);
        void execute();
        void complete();
        std::weak_ptr<Impl> pool_;
        std::atomic<int> priority_;
        std::uint64_t sequence_{};
        std::atomic_bool cancelled_{false};
#ifdef __EMSCRIPTEN__
        std::shared_ptr<BackgroundTask> fiber_;
#endif
        std::function<void()> work_;
        std::promise<void> completion_;
        std::shared_future<void> finished_;
    };

#ifdef _WIN32
    BatchWorkerPool(
        int (*registerExit)(void (*)()) = detail::registerBatchWorkerHostExit);
#else
    BatchWorkerPool();
#endif
    ~BatchWorkerPool();
    // Stop producers first, then drain live and retired native pools on the
    // host thread before returning from the host or unloading Standard.
    static void shutdown();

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
    struct Owner;
    std::shared_ptr<Owner> owner_;
};

}  // namespace ludork::standard
