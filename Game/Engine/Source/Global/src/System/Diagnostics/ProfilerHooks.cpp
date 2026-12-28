#include <ProfilerHooks.hpp>

#include <atomic>

namespace ludork::global {
namespace {

std::atomic<const ProfilerHooks*> profiler{nullptr};

}  // namespace

void setProfilerHooks(const ProfilerHooks* hooks) noexcept {
    profiler.store(hooks, std::memory_order_release);
}

const ProfilerHooks* activeProfiler() noexcept {
    return profiler.load(std::memory_order_acquire);
}

}  // namespace ludork::global
