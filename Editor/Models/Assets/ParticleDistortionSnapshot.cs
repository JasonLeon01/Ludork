using System.Collections.Generic;
using System.Text.Json.Nodes;

namespace Ludork.Models;

public sealed class ParticleDistortionSnapshot(JsonObject data) : EditorDataSnapshot(data)
{
    public bool Enabled => Boolean("enabled", false);
    public string Type => Text("type", "directional");
    public double Strength => Number("strength", 4);
    public IReadOnlyList<double> AxisScale => SnapshotData.ContainsKey("axisScale") ? Numbers("axisScale") : [1, 1];
    public bool FollowRotation => Boolean("followRotation", true);
    public bool DistortionOnly => Boolean("distortionOnly", false);
    public string StrengthParameter => Text("strengthParameter");
    public string Texture => Text("texture");
    public double NoiseScale => Number("noiseScale", 2);
    public double NoiseSpeed => Number("noiseSpeed", 1);
}
