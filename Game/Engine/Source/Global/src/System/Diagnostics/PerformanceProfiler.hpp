#pragma once

#include <Manager/TextureLoadingStatistics.hpp>
#include <ProfilerHooks.hpp>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

class PerformanceProfiler {
public:
    static void setEnabled(bool enabled);
    static void resume();
    static void shutdown() noexcept;
#if defined(LUDORK_ENABLE_PERFORMANCE_MONITOR)
    struct Sample {
        std::uint64_t sequence;
        std::uint64_t segment;
        std::string json;
    };

    static std::optional<Sample> takeSample();
#endif
private:
    struct WorldStreamingRecord {
        int queueDepth{};
        int reading{};
        int prepared{};
        int active{};
        int dormant{};
        std::uint64_t cacheBytes{};
        double publishMilliseconds{};
        int visibleTileChunks{};
        int activeActors{};
    };

    struct MainFrameRecord {
        double timeSeconds{};
        double intervalMilliseconds{};
        double activeMilliseconds{};
        double runtimeMilliseconds{};
        double sceneOperationsMilliseconds{};
        double inputMilliseconds{};
        double textureUploadMilliseconds{};
        TextureLoadingStatistics textureStreaming;
        double uiUpdateMilliseconds{};
        double renderCpuMilliseconds{};
        double presentWaitMilliseconds{};
        double lateUpdateMilliseconds{};
        double audioMilliseconds{};
    };

    struct LogicTickRecord {
        double timeSeconds{};
        double iterationMilliseconds{};
        double sceneTickMilliseconds{};
        double maintenanceMilliseconds{};
        double fixedTickMilliseconds{};
        double sleepMilliseconds{};
        int fixedSteps{};
        std::optional<WorldStreamingRecord> worldStreaming;
    };

    struct Frame {
        std::uint64_t generation{};
        std::chrono::steady_clock::time_point start;
        std::chrono::steady_clock::time_point phaseStart;
        std::chrono::steady_clock::time_point logicStart;
        std::chrono::steady_clock::time_point logicPhaseStart;
        std::chrono::steady_clock::time_point presentStart;
        MainFrameRecord main;
        LogicTickRecord logic;
    };

    struct Batch {
        std::uint64_t generation{};
        std::uint64_t sequence{};
        int targetFps{};
        std::vector<MainFrameRecord> mainFrames;
        std::vector<LogicTickRecord> logicTicks;
        std::uint64_t droppedLogicTicks{};
    };

    static void mark(ludork::global::ProfilerHooks::Event event) noexcept;
    static void recordTextures(
        const TextureLoadingStatistics& statistics) noexcept;
    static void recordWorldStreaming(
        const ludork::global::ProfilerHooks::WorldStreaming&
            measurement) noexcept;
    static void finish(int targetFps) noexcept;
    static bool isCurrentFrameLocked() noexcept;
    static void recordLogicTick() noexcept;
    static void submit(int targetFps);
    static void resetLocked(std::chrono::steady_clock::time_point epoch);
    static std::string serialize(const Batch& batch);
    static double milliseconds(
        std::chrono::steady_clock::duration duration) noexcept;
    static double seconds(
        std::chrono::steady_clock::duration duration) noexcept;

    static std::atomic_uint64_t generation_;
    static std::mutex mutex_;
    static std::chrono::steady_clock::time_point epoch_;
    static std::optional<std::chrono::steady_clock::time_point>
        previousMainFrameStart_;
#if defined(LUDORK_ENABLE_PERFORMANCE_MONITOR)
    static std::deque<Batch> pending_;
    static std::uint64_t nextSequence_;
#endif
    static std::vector<MainFrameRecord> mainFrames_;
    static std::vector<LogicTickRecord> logicTicks_;
    static std::uint64_t droppedLogicTicks_;
    static thread_local Frame frame_;
};
