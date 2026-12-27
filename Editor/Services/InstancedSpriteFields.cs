using Ludork.Models;
using System;
using System.Text.Json.Nodes;

namespace Ludork.Services;

internal static class InstancedSpriteFields
{
    public const string Name = "instancedSpriteComp";
    public const string PreviewCapability = "instancedSprites";
    public const string ComponentType = "Engine.InstancedSpriteComponent";
    public const string InstanceType = "Engine.SpriteInstance";

    public static bool IsInstanceInput(LuaMetadataType type) => type.Name == InstanceType
        || type.Kind == LuaMetadataTypeKind.List && type.Arguments[0].Name == InstanceType;

    public static JsonObject Merge(JsonNode? inherited, JsonObject overrides)
    {
        JsonObject result = inherited?.DeepClone() as JsonObject ?? [];
        if (overrides["material"] is JsonValue material && !overrides.ContainsKey("materialParameters")
            && JsonScalar.String(material) != JsonScalar.String(result["material"], string.Empty))
            result["materialParameters"] = new JsonObject();
        foreach ((string name, JsonNode? value) in overrides)
            result[name] = value?.DeepClone();
        return result;
    }

    public static JsonObject Override(JsonObject inherited, JsonObject current)
    {
        JsonObject result = [];
        bool changedMaterial = !JsonNode.DeepEquals(inherited["material"], current["material"]);
        foreach ((string name, JsonNode? value) in current)
        {
            if (name == "materialParameters" && changedMaterial
                ? value is JsonObject { Count: > 0 } : !JsonNode.DeepEquals(value, inherited[name]))
                result[name] = value?.DeepClone();
        }
        return result;
    }

    public static string? InstanceError(JsonNode? value, string path, (int Width, int Height)? bounds = null)
    {
        if (value is not JsonObject record)
            return path + " must be a sprite instance object";
        if (record.TryGetPropertyValue("rotation", out JsonNode? rotation) && (!JsonScalar.TryGetFiniteNumber(rotation, out double degrees)
            || Math.Abs(degrees) > float.MaxValue))
            return path + ".rotation must be a finite float";
        if (!record.TryGetPropertyValue("textureRect", out JsonNode? rectangle))
            return null;
        if (rectangle is not JsonArray { Count: 1 } rect || rect[0] is not JsonArray values || values.Count != 4
            || !JsonScalar.TryGetInt32(values[0], out int x) || !JsonScalar.TryGetInt32(values[1], out int y)
            || !JsonScalar.TryGetInt32(values[2], out int w) || !JsonScalar.TryGetInt32(values[3], out int h))
            return path + ".textureRect must contain [[x, y, width, height]] with integer coordinates";
        if (x == 0 && y == 0 && w == 0 && h == 0)
            return null;
        if (w == 0 || h == 0)
            return path + ".textureRect requires non-zero width and height or [[0, 0, 0, 0]] for the whole texture";
        if (x < 0 || y < 0 || (long)x + w < 0 || (long)y + h < 0)
            return path + ".textureRect extends outside the atlas origin";
        return bounds is { } size && (x > size.Width || y > size.Height || (long)x + w > size.Width || (long)y + h > size.Height)
            ? $"{path}.textureRect is outside the atlas ({size.Width} × {size.Height})" : null;
    }
}
