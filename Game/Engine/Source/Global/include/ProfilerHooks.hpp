#pragma once

#include <GlobalRuntimeApi.hpp>
#include <cstdint>

struct TextureLoadingStatistics;

namespace ludork::global {

struct ProfilerHooks {
    enum class Event {
        Begin,
        RuntimeDone,
        InputDone,
        TextureUploadDone,
        LogicBegin,
        SceneTickDone,
        MaintenanceDone,
        FixedTickBegin,
        FixedTickDone,
        LogicDone,
        UiUpdateDone,
        RenderDone,
        PhaseBegin,
        LateTickDone,
        PresentWaitBegin,
        PresentWaitDone,
        AudioDone,
        Cancel
    };

    struct WorldStreaming {
        int queueDepth{};
        int reading{};
        int prepared{};
        int active{};
        int dormant{};
        std::int64_t cacheBytes{};
        double publishMilliseconds{};
        int visibleTileChunks{};
        int activeActors{};
    };

    void (*mark)(Event) noexcept;
    void (*recordTextures)(const TextureLoadingStatistics&) noexcept;
    void (*recordWorldStreaming)(const WorldStreaming&) noexcept;
    void (*finish)(int targetFps) noexcept;
    void (*resume)();
};

#if LUDORK_WITH_PROFILER
LUDORK_GLOBAL_API void setProfilerHooks(const ProfilerHooks* hooks) noexcept;
LUDORK_GLOBAL_API const ProfilerHooks* activeProfiler() noexcept;
#else
constexpr const ProfilerHooks* activeProfiler() noexcept {
    return nullptr;
}
#endif

}  // namespace ludork::global
