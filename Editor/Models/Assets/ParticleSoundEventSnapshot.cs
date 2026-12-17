using System.Text.Json.Nodes;

namespace Ludork.Models;

public sealed class ParticleSoundEventSnapshot(JsonObject data) : EditorDataSnapshot(data)
{
    public double Time => Number("time");
    public string Asset => Text("asset");
}
