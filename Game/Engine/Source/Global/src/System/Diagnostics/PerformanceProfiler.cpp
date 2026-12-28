#include <LudorkGenerated/EditorProtocolConstants.hpp>
#include "PerformanceProfiler.hpp"
#if defined(LUDORK_ENABLE_PERFORMANCE_MONITOR)
#include "PerformanceMonitor.hpp"
#endif

#if LUDORK_WITH_EDITOR_BRIDGE
#include <ProfilerControl.hpp>
#endif
#include <ProfilerHooks.hpp>
#include <SystemServices.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iomanip>
#include <iostream>
#include <locale>
#include <sstream>
#include <utility>

std::atomic_uint64_t PerformanceProfiler::generation_ = 0;
std::mutex PerformanceProfiler::mutex_;
std::chrono::steady_clock::time_point PerformanceProfiler::epoch_;
std::optional<std::chrono::steady_clock::time_point>
    PerformanceProfiler::previousMainFrameStart_;
#if defined(LUDORK_ENABLE_PERFORMANCE_MONITOR)
std::deque<PerformanceProfiler::Batch> PerformanceProfiler::pending_;
std::uint64_t PerformanceProfiler::nextSequence_ = 1;
#endif
std::vector<PerformanceProfiler::MainFrameRecord>
    PerformanceProfiler::mainFrames_;
std::vector<PerformanceProfiler::LogicTickRecord>
    PerformanceProfiler::logicTicks_;
std::uint64_t PerformanceProfiler::droppedLogicTicks_ = 0;
thread_local PerformanceProfiler::Frame PerformanceProfiler::frame_;

#if LUDORK_WITH_EDITOR_BRIDGE
namespace ludork::editor_bridge {

void setProfilerEnabled(bool enabled) {
    PerformanceProfiler::setEnabled(enabled);
}

void shutdownProfiler() noexcept {
    PerformanceProfiler::shutdown();
}

}  // namespace ludork::editor_bridge
#endif

void PerformanceProfiler::setEnabled(bool enabled) {
    static constexpr ludork::global::ProfilerHooks hooks{
        &mark, &recordTextures, &recordWorldStreaming, &finish, &resume};
    const std::lock_guard lock(mutex_);
    ludork::global::setProfilerHooks(nullptr);
    resetLocked(std::chrono::steady_clock::now());
#if defined(LUDORK_ENABLE_PERFORMANCE_MONITOR)
    nextSequence_ = 1;
#endif
    if (enabled) {
        ludork::global::setProfilerHooks(&hooks);
    }
}

void PerformanceProfiler::resume() {
    const std::lock_guard lock(mutex_);
    if (ludork::global::activeProfiler() != nullptr) {
        resetLocked(std::chrono::steady_clock::now());
    }
}

void PerformanceProfiler::shutdown() noexcept {
    const std::lock_guard lock(mutex_);
    ludork::global::setProfilerHooks(nullptr);
    resetLocked({});
}

void PerformanceProfiler::mark(
    ludork::global::ProfilerHooks::Event event) noexcept {
    using Event = ludork::global::ProfilerHooks::Event;
    Frame& frame = frame_;
    if (event == Event::Cancel) {
        frame = {};
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    switch (event) {
        case Event::Begin:
            frame = {};
            frame.generation = generation_.load(std::memory_order_acquire);
            frame.start = frame.phaseStart = now;
            break;
        case Event::RuntimeDone:
            frame.main.runtimeMilliseconds =
                milliseconds(now - frame.phaseStart);
            frame.phaseStart = now;
            break;
        case Event::InputDone:
            frame.main.inputMilliseconds = milliseconds(now - frame.phaseStart);
            frame.phaseStart = now;
            break;
        case Event::TextureUploadDone:
            frame.main.textureUploadMilliseconds =
                milliseconds(now - frame.phaseStart);
            frame.phaseStart = now;
            break;
        case Event::LogicBegin:
            frame.logicStart = frame.logicPhaseStart = now;
            break;
        case Event::SceneTickDone:
            frame.logic.sceneTickMilliseconds =
                milliseconds(now - frame.logicPhaseStart);
            frame.logicPhaseStart = now;
            break;
        case Event::MaintenanceDone:
            frame.logic.maintenanceMilliseconds +=
                milliseconds(now - frame.logicPhaseStart);
            break;
        case Event::FixedTickBegin:
            frame.logicPhaseStart = now;
            break;
        case Event::FixedTickDone:
            frame.logic.fixedTickMilliseconds +=
                milliseconds(now - frame.logicPhaseStart);
            ++frame.logic.fixedSteps;
            frame.logicPhaseStart = now;
            break;
        case Event::LogicDone:
            frame.logic.iterationMilliseconds =
                milliseconds(now - frame.logicStart);
            frame.main.runtimeMilliseconds += frame.logic.iterationMilliseconds;
            frame.phaseStart += now - frame.logicStart;
            recordLogicTick();
            break;
        case Event::UiUpdateDone:
            frame.main.uiUpdateMilliseconds +=
                milliseconds(now - frame.phaseStart);
            frame.phaseStart = now;
            break;
        case Event::RenderDone:
            frame.main.renderCpuMilliseconds +=
                milliseconds(now - frame.phaseStart);
            break;
        case Event::PhaseBegin:
            frame.phaseStart = now;
            break;
        case Event::LateTickDone:
            frame.main.lateUpdateMilliseconds =
                milliseconds(now - frame.phaseStart);
            break;
        case Event::PresentWaitBegin:
            frame.presentStart = now;
            break;
        case Event::PresentWaitDone:
            frame.main.presentWaitMilliseconds +=
                milliseconds(now - frame.presentStart);
            break;
        case Event::AudioDone:
            frame.main.audioMilliseconds = milliseconds(now - frame.phaseStart);
            frame.main.activeMilliseconds = milliseconds(now - frame.start);
            break;
        case Event::Cancel:
            break;
    }
}

void PerformanceProfiler::recordTextures(
    const TextureLoadingStatistics& statistics) noexcept {
    frame_.main.textureStreaming = statistics;
}

void PerformanceProfiler::finish(int targetFps) noexcept {
    try {
        submit(targetFps);
    } catch (...) {
        shutdown();
        std::fputs("[Profiler] Failed to submit sample. Monitoring stopped.\n",
                   stderr);
    }
}

bool PerformanceProfiler::isCurrentFrameLocked() noexcept {
    return ludork::global::activeProfiler() != nullptr &&
           frame_.generation == generation_.load(std::memory_order_relaxed) &&
           frame_.start >= epoch_;
}

void PerformanceProfiler::recordLogicTick() noexcept {
    try {
        const std::lock_guard lock(mutex_);
        if (!isCurrentFrameLocked()) {
            return;
        }
        if (logicTicks_.size() >=
            ludork::generated::editor::ProfilerMaxLogicTicks) {
            ++droppedLogicTicks_;
            return;
        }
        frame_.logic.timeSeconds = seconds(frame_.logicStart - epoch_);
        logicTicks_.push_back(frame_.logic);
    } catch (...) {
        shutdown();
        std::fputs(
            "[Profiler] Failed to record logic tick. Monitoring stopped.\n",
            stderr);
    }
}

void PerformanceProfiler::submit(int targetFps) {
    std::unique_lock lock(mutex_);
    if (!isCurrentFrameLocked()) {
        return;
    }

    Frame& frame = frame_;
    frame.main.timeSeconds = seconds(frame.start - epoch_);
    if (previousMainFrameStart_) {
        frame.main.intervalMilliseconds =
            milliseconds(frame.start - *previousMainFrameStart_);
    }
    previousMainFrameStart_ = frame.start;
    frame.main.renderCpuMilliseconds =
        std::max(0.0, frame.main.renderCpuMilliseconds -
                          frame.main.presentWaitMilliseconds);
    mainFrames_.push_back(frame.main);
    if (mainFrames_.size() != ludork::generated::editor::ProfilerSampleFrames) {
        return;
    }
    Batch batch;
    batch.generation = generation_.load(std::memory_order_relaxed);
    batch.targetFps = targetFps;
    batch.mainFrames.swap(mainFrames_);
    batch.logicTicks.swap(logicTicks_);
    batch.droppedLogicTicks = std::exchange(droppedLogicTicks_, 0);
#if defined(LUDORK_ENABLE_PERFORMANCE_MONITOR)
    constexpr std::size_t queueCapacity = 3;
    batch.sequence = nextSequence_++;
    if (pending_.size() == queueCapacity) {
        pending_.pop_front();
    }
    pending_.push_back(std::move(batch));
    PerformanceMonitor::instance().wake();
#else
    lock.unlock();
    const std::string message =
        std::string(ludork::generated::editor::ProfilerPrefix) +
        serialize(batch) + '\n';
    lock.lock();
    if (ludork::global::activeProfiler() != nullptr &&
        batch.generation == generation_.load(std::memory_order_relaxed)) {
        std::cout.write(message.data(),
                        static_cast<std::streamsize>(message.size()));
        std::cout.flush();
    }
#endif
}

void PerformanceProfiler::recordWorldStreaming(
    const ludork::global::ProfilerHooks::WorldStreaming& measurement) noexcept {
    const auto nonnegative = [](int value) {
        return std::max(0, value);
    };
    WorldStreamingRecord& record = frame_.logic.worldStreaming.emplace();
    record.queueDepth = nonnegative(measurement.queueDepth);
    record.reading = nonnegative(measurement.reading);
    record.prepared = nonnegative(measurement.prepared);
    record.active = nonnegative(measurement.active);
    record.dormant = nonnegative(measurement.dormant);
    record.cacheBytes = static_cast<std::uint64_t>(
        std::max<std::int64_t>(0, measurement.cacheBytes));
    record.publishMilliseconds =
        std::isfinite(measurement.publishMilliseconds)
            ? std::max(0.0, measurement.publishMilliseconds)
            : 0.0;
    record.visibleTileChunks = nonnegative(measurement.visibleTileChunks);
    record.activeActors = nonnegative(measurement.activeActors);
}

void PerformanceProfiler::resetLocked(
    std::chrono::steady_clock::time_point epoch) {
    epoch_ = epoch;
    previousMainFrameStart_.reset();
#if defined(LUDORK_ENABLE_PERFORMANCE_MONITOR)
    pending_.clear();
#endif
    mainFrames_.clear();
    logicTicks_.clear();
    droppedLogicTicks_ = 0;
    generation_.fetch_add(1, std::memory_order_release);
}

#if defined(LUDORK_ENABLE_PERFORMANCE_MONITOR)
std::optional<PerformanceProfiler::Sample> PerformanceProfiler::takeSample() {
    std::unique_lock lock(mutex_);
    if (pending_.empty()) {
        return std::nullopt;
    }
    Batch batch = std::move(pending_.front());
    pending_.pop_front();
    lock.unlock();
    std::string json = serialize(batch);
    if (batch.generation != generation_.load(std::memory_order_acquire)) {
        return std::nullopt;
    }
    return Sample{batch.sequence, batch.generation, std::move(json)};
}
#endif

std::string PerformanceProfiler::serialize(const Batch& batch) {
    const auto finite = [](double value) {
        return std::isfinite(value) ? std::max(0.0, value) : 0.0;
    };
    double total = 0.0;
    std::size_t intervals = 0;
    for (const MainFrameRecord& frame : batch.mainFrames) {
        if (frame.intervalMilliseconds > 0.0) {
            total += frame.intervalMilliseconds;
            ++intervals;
        }
    }
    const double fps =
        total > 0.0 ? 1000.0 * static_cast<double>(intervals) / total : 0.0;
    std::ostringstream output;
    output.imbue(std::locale::classic());
    output << std::setprecision(10)
           << "{\"v\":" << ludork::generated::editor::ProfilerVersion
           << ",\"fps\":" << finite(fps) << ",\"memory\":"
           << finite(ludork::standard::processMemoryMegabytes())
           << ",\"sampleFrames\":"
           << ludork::generated::editor::ProfilerSampleFrames
           << ",\"targetFps\":";
    if (batch.targetFps > 0) {
        output << batch.targetFps;
    } else {
        output << "null";
    }
    output << ",\"mainFrames\":[";
    for (std::size_t index = 0; index < batch.mainFrames.size(); ++index) {
        if (index != 0) {
            output << ',';
        }
        const MainFrameRecord& record = batch.mainFrames[index];
        output << "{\"time\":" << finite(record.timeSeconds)
               << ",\"interval\":" << finite(record.intervalMilliseconds)
               << ",\"active\":" << finite(record.activeMilliseconds)
               << ",\"runtime\":" << finite(record.runtimeMilliseconds)
               << ",\"sceneOps\":" << finite(record.sceneOperationsMilliseconds)
               << ",\"input\":" << finite(record.inputMilliseconds) << ",\""
               << ludork::generated::editor::ProfilerTextureUpload
               << "\":" << finite(record.textureUploadMilliseconds)
               << ",\"uiUpdate\":" << finite(record.uiUpdateMilliseconds)
               << ",\"renderCpu\":" << finite(record.renderCpuMilliseconds)
               << ",\"presentWait\":" << finite(record.presentWaitMilliseconds)
               << ",\"lateUpdate\":" << finite(record.lateUpdateMilliseconds)
               << ",\"audio\":" << finite(record.audioMilliseconds);
        const TextureLoadingStatistics& textures = record.textureStreaming;
        output << ",\"" << ludork::generated::editor::ProfilerTextureStreaming
               << "\":{\"cacheHits\":" << textures.cacheHits
               << ",\"mergedRequests\":" << textures.mergedRequests
               << ",\"decodedCount\":" << textures.decodedCount
               << ",\"uploadedCount\":" << textures.uploadedCount
               << ",\"failedCount\":" << textures.failedCount
               << ",\"cancelledCount\":" << textures.cancelledCount
               << ",\"uploadedBytes\":" << textures.uploadedBytes
               << ",\"decodeMilliseconds\":"
               << finite(textures.decodeMilliseconds)
               << ",\"uploadMilliseconds\":"
               << finite(textures.uploadMilliseconds)
               << ",\"pendingRequests\":" << textures.pendingRequests
               << ",\"decodingRequests\":" << textures.decodingRequests
               << ",\"readyRequests\":" << textures.readyRequests
               << ",\"readyBytes\":" << textures.readyBytes
               << ",\"peakReadyBytes\":" << textures.peakReadyBytes << "}}";
    }
    output << "],\"logicTicks\":[";
    for (std::size_t index = 0; index < batch.logicTicks.size(); ++index) {
        if (index != 0) {
            output << ',';
        }
        const LogicTickRecord& record = batch.logicTicks[index];
        output << "{\"time\":" << finite(record.timeSeconds)
               << ",\"iteration\":" << finite(record.iterationMilliseconds)
               << ",\"sceneTick\":" << finite(record.sceneTickMilliseconds)
               << ",\"maintenance\":" << finite(record.maintenanceMilliseconds)
               << ",\"fixedTick\":" << finite(record.fixedTickMilliseconds)
               << ",\"sleep\":" << finite(record.sleepMilliseconds)
               << ",\"fixedSteps\":" << record.fixedSteps;
        if (record.worldStreaming.has_value()) {
            const WorldStreamingRecord& streaming = *record.worldStreaming;
            output << ",\"worldStreaming\":{\"queueDepth\":"
                   << streaming.queueDepth
                   << ",\"reading\":" << streaming.reading
                   << ",\"prepared\":" << streaming.prepared
                   << ",\"active\":" << streaming.active
                   << ",\"dormant\":" << streaming.dormant
                   << ",\"cacheBytes\":" << streaming.cacheBytes
                   << ",\"publishMilliseconds\":"
                   << finite(streaming.publishMilliseconds)
                   << ",\"visibleTileChunks\":" << streaming.visibleTileChunks
                   << ",\"activeActors\":" << streaming.activeActors << '}';
        }
        output << '}';
    }
    output << "],\"droppedLogicTicks\":" << batch.droppedLogicTicks << '}';
    return output.str();
}

double PerformanceProfiler::milliseconds(
    std::chrono::steady_clock::duration duration) noexcept {
    return std::chrono::duration<double, std::milli>(duration).count();
}

double PerformanceProfiler::seconds(
    std::chrono::steady_clock::duration duration) noexcept {
    return std::chrono::duration<double>(duration).count();
}
