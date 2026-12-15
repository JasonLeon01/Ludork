namespace Ludork.Plugin.Abstractions;

public sealed record SurfaceProperties(double Hue = 0, double Opacity = 1, double LightBlock = 0, double LightingWeight = 1)
{
    public static SurfaceProperties Default { get; } = new();
}
