#include <RuntimeDiagnostics.hpp>
#include <ProfilerHooks.hpp>

bool RuntimeDiagnostics::isPerformanceProfilerEnabled() {
    return ludork::global::activeProfiler() != nullptr;
}

void RuntimeDiagnostics::recordWorldStreamingPerformance(
    int queueDepth, int reading, int prepared, int active, int dormant,
    std::int64_t cacheBytes, double publishMilliseconds, int visibleTileChunks,
    int activeActors) {
    if (const auto* profiler = ludork::global::activeProfiler()) {
        profiler->recordWorldStreaming({
            queueDepth,
            reading,
            prepared,
            active,
            dormant,
            cacheBytes,
            publishMilliseconds,
            visibleTileChunks,
            activeActors,
        });
    }
}
