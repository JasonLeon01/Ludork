using System;
using System.Collections.Generic;

namespace Ludork.Services;

public sealed record MainFrameTiming(
    double Time,
    double Interval,
    double Active,
    double Runtime,
    double SceneOps,
    double Input,
    double UiUpdate,
    double RenderCpu,
    double PresentWait,
    double LateUpdate,
    double Audio,
    double TextureUpload = 0,
    TextureStreamingTiming? TextureStreaming = null);

public sealed record TextureStreamingTiming(
    ulong CacheHits,
    ulong MergedRequests,
    ulong DecodedCount,
    ulong UploadedCount,
    ulong FailedCount,
    ulong CancelledCount,
    ulong UploadedBytes,
    double DecodeMilliseconds,
    double UploadMilliseconds,
    ulong PendingRequests,
    ulong DecodingRequests,
    ulong ReadyRequests,
    ulong ReadyBytes,
    ulong PeakReadyBytes);

public sealed record LogicTickTiming(
    double Time,
    double Iteration,
    double SceneTick,
    double Maintenance,
    double FixedTick,
    double Sleep,
    int FixedSteps,
    WorldStreamingTiming? WorldStreaming = null);

public sealed record WorldStreamingTiming(
    int QueueDepth,
    int Reading,
    int Prepared,
    int Active,
    int Dormant,
    long CacheBytes,
    double PublishMilliseconds,
    int VisibleTileChunks,
    int ActiveActors);

public sealed partial record PerformanceSample(double Fps, double MemoryMegabytes)
{
    public const int CurrentProtocolVersion = RuntimeConstants.ProfilerVersion;
    public int ProtocolVersion { get; init; } = CurrentProtocolVersion;
    public int SampleFrames { get; init; } = RuntimeConstants.ProfilerSampleFrames;
    public double? TargetFps { get; init; }
    public IReadOnlyList<MainFrameTiming> MainFrames { get; init; } = Array.Empty<MainFrameTiming>();
    public IReadOnlyList<LogicTickTiming> LogicTicks { get; init; } = Array.Empty<LogicTickTiming>();
    public long DroppedLogicTicks { get; init; }
}
