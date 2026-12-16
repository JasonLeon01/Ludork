using System.Collections.Generic;
using System.Text.Json.Nodes;

namespace Ludork.Models;

public sealed class ParticleForceFieldSnapshot(JsonObject data) : EditorDataSnapshot(data)
{
    public string Type => Text("type", "attraction");
    public bool Enabled => Boolean("enabled", true);
    public IReadOnlyList<double> Centre => SnapshotData.ContainsKey("centre") ? Numbers("centre") : [0, 0];
    public string TargetSpace => Text("targetSpace", "emitter");
    public string TargetParameter => Text("targetParameter");
    public double Strength => Number("strength");
    public double Radius => Number("radius");
    public double Falloff => Number("falloff", 1);
    public double NoiseScale => Number("noiseScale", 64);
    public double NoiseSpeed => Number("noiseSpeed", 1);
    public double Direction => Number("direction");
    public double Amplitude => Number("amplitude");
    public double Frequency => Number("frequency", 1);
    public double Phase => Number("phase");
    public bool RandomPhase => Boolean("randomPhase");
}
