using System.Text.Json;
using System.Text.Json.Nodes;

namespace Ludork.Services;

internal sealed class InstancedSpriteVisual
{
    private readonly JsonObject data;
    private string? fingerprint;
    private JsonElement? snapshot;

    private InstancedSpriteVisual(JsonObject data)
    {
        this.data = data;
    }

    public string Texture => JsonScalar.String(data, "texture", string.Empty);
    public bool HasMaterial => JsonScalar.String(data, "material", string.Empty).Length != 0;
    public string Fingerprint => fingerprint ??= EmbeddedContent.Hash(data);
    public JsonArray Instances => data["instances"]!.AsArray();

    public static InstancedSpriteVisual? FromPreset(JsonNode? value)
    {
        if (value is not JsonObject component || JsonScalar.String(component["texture"]) is not { Length: > 0 }
            || component["instances"] is not JsonArray { Count: > 0 })
            return null;
        JsonObject result = (JsonObject)component.DeepClone();
        foreach (JsonNode? item in result["instances"]!.AsArray())
            if (item is JsonObject instance && instance["textureRect"] is JsonArray { Count: 1 } rect)
                instance["textureRect"] = rect[0]?.DeepClone();
        return new InstancedSpriteVisual(result);
    }

    public static InstancedSpriteVisual? FromRuntime(JsonObject visual) =>
        visual[InstancedSpriteFields.Name] is JsonObject component && component["instances"] is JsonArray { Count: > 0 }
            ? new InstancedSpriteVisual(component)
            : null;

    public JsonObject ToJson()
    {
        snapshot ??= JsonSerializer.SerializeToElement(data);
        return JsonObject.Create(snapshot.Value)!;
    }
}
