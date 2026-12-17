namespace Ludork.Services;

public sealed record ParticlePreviewOptions(
    string TrailMotion,
    double TrailX,
    double TrailY,
    bool TrailBreak,
    bool RibbonGuides,
    bool PlaySounds,
    string? SoloSoundTrack);
