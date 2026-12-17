using System.Collections.Generic;
using System.Text.Json.Nodes;

namespace Ludork.Models;

public sealed class ParticleSoundTrackSnapshot(JsonObject data) : EditorDataSnapshot(data)
{
    public string Name => Text("name");
    public bool Enabled => Boolean("enabled", true);
    public double LoopPeriod => Number("loopPeriod");
    public IReadOnlyList<ParticleSoundEventSnapshot> Events => Objects("events", value => new ParticleSoundEventSnapshot(value));
}
