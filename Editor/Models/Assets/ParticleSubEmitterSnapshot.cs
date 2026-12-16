using System.Text.Json.Nodes;

namespace Ludork.Models;

public sealed class ParticleSubEmitterSnapshot(JsonObject data) : EditorDataSnapshot(data)
{
    public string SourceTrack => Text("sourceTrack");
    public string Event => Text("event");
    public int Count => (int)Number("count", 1);
}
