using Avalonia.Media;
using System;

namespace Ludork.ViewModels.BlueprintGraph;

internal static class BlueprintGraphBrushes
{
    public static readonly IBrush VirtualHeader = new SolidColorBrush(Color.Parse("#2D5942"));
    public static readonly IBrush EventHeader = new SolidColorBrush(Color.Parse("#6E2C52"));
    public static readonly IBrush ParentHeader = new SolidColorBrush(Color.Parse("#6B4C2A"));
    public static readonly IBrush ResolvedHeader = new SolidColorBrush(Color.Parse("#2F3A4D"));
    public static readonly IBrush UnresolvedHeader = new SolidColorBrush(Color.Parse("#7D2B2B"));
    public static readonly IBrush Execution = new SolidColorBrush(Color.Parse("#DFE1E5"));
    public static readonly IBrush Parameter = new SolidColorBrush(Color.Parse("#5FB878"));
    public const int FadeSteps = 24;
    private static readonly IBrush[] trace = createTraceBrushes(Execution, "#FFB83E");
    private static readonly IBrush[] eventTrace = createTraceBrushes(EventHeader, "#865A1D");
    private static readonly IBrush[] parentTrace = createTraceBrushes(ParentHeader, "#865A1D");
    private static readonly IBrush[] nodeTrace = createTraceBrushes(ResolvedHeader, "#865A1D");

    public static IBrush Trace(int intensity) => trace[intensity];

    public static IBrush TraceHeader(IBrush header, int intensity) =>
        intensity == 0 ? header : header == EventHeader ? eventTrace[intensity]
            : header == ParentHeader ? parentTrace[intensity] : nodeTrace[intensity];

    private static IBrush[] createTraceBrushes(IBrush original, string highlight)
    {
        Color start = ((ISolidColorBrush)original).Color;
        Color end = Color.Parse(highlight);
        IBrush[] brushes = new IBrush[FadeSteps + 1];
        brushes[0] = original;
        for (int index = 1; index <= FadeSteps; ++index)
        {
            byte blend(byte from, byte to) => (byte)Math.Round(from + (to - from) * index / (double)FadeSteps);
            brushes[index] = new SolidColorBrush(Color.FromRgb(
                blend(start.R, end.R), blend(start.G, end.G), blend(start.B, end.B)));
        }
        return brushes;
    }
}
