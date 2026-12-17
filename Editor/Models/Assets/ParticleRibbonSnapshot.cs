using System.Text.Json.Nodes;

namespace Ludork.Models;

public sealed class ParticleRibbonSnapshot(JsonObject data) : EditorDataSnapshot(data)
{
    public string Type => Text("type", "arc");
    public double Radius => Number("radius", 32);
    public double StartAngle => Number("startAngle", -65);
    public double EndAngle => Number("endAngle", 65);
    public double Width => Number("width", 12);
    public double TailTime => Number("tailTime", 0.12);
    public int MaxPoints => (int)Number("maxPoints", 64);
    public double Softness => Number("softness", 0.2);
    public double DistortionWidth => Number("distortionWidth", 1);
    public double MinDistance => Number("minDistance", 2);
    public double MaxInterval => Number("maxInterval", 0.05);
    public double BreakDistance => Number("breakDistance", 128);
    public string UvMode => Text("uvMode", "stretch");
    public double RepeatLength => Number("repeatLength", 32);
    public MapColour InnerColour => MapSnapshotValues.Colour(SnapshotData["innerColour"], new(255, 255, 255, 255));
    public MapColour OuterColour => MapSnapshotValues.Colour(SnapshotData["outerColour"], new(255, 255, 255, 255));
}
