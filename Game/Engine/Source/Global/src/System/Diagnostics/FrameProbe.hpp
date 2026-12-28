#pragma once

#include <ProfilerHooks.hpp>

namespace ludork::global {

class FrameProbe {
public:
#if LUDORK_WITH_PROFILER
    FrameProbe() noexcept;
    ~FrameProbe();
    FrameProbe(const FrameProbe&) = delete;
    FrameProbe& operator=(const FrameProbe&) = delete;

    void mark(ProfilerHooks::Event event) const noexcept {
        if (hooks_ != nullptr) {
            hooks_->mark(event);
        }
    }
    void textureUploadDone() const;
    void resume();
    void finish();

private:
    const ProfilerHooks* hooks_;
#else
    constexpr void mark(ProfilerHooks::Event) const noexcept {}
    constexpr void textureUploadDone() const noexcept {}
    constexpr void resume() const noexcept {}
    constexpr void finish() const noexcept {}
#endif
};

template <typename F>
void profilePresentWait(F&& present) {
    const ProfilerHooks* hooks = activeProfiler();
    if (hooks != nullptr) {
        hooks->mark(ProfilerHooks::Event::PresentWaitBegin);
    }
    present();
    if (hooks != nullptr) {
        hooks->mark(ProfilerHooks::Event::PresentWaitDone);
    }
}

}  // namespace ludork::global
