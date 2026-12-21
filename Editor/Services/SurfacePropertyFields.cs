using Ludork.Models;
using Ludork.Plugin.Abstractions;
using System.Text.Json.Nodes;

namespace Ludork.Services;

internal static class SurfacePropertyFields
{
    public const string Name = "surfaceProperties";

    public static readonly (string Id, double Default, BlueprintVariableRange Range)[] Fields =
    [
        ("hue", SurfaceProperties.Default.Hue, range("hue", 1)),
        ("opacity", SurfaceProperties.Default.Opacity, range("opacity", 0.01)),
        ("lightBlock", SurfaceProperties.Default.LightBlock, range("lightBlock", 0.01)),
        ("lightingWeight", SurfaceProperties.Default.LightingWeight, range("lightingWeight", 0.01)),
    ];

    private static BlueprintVariableRange range(string id, double step)
    {
        double[] bounds = UiValidationSchema.Current.Surface[id];
        return new(bounds[0], bounds[1], step);
    }

    public static BlueprintVariableRange? GetRange(string id)
    {
        foreach ((string name, _, BlueprintVariableRange range) in Fields)
            if (id == name)
                return range;
        return null;
    }

    public static bool IsActorField(string name, string? sourceClass) => name == Name && sourceClass == "Engine.Actor";

    public static bool IsValidValue(string name, JsonNode? node) =>
        GetRange(name) is BlueprintVariableRange range
        && JsonScalar.TryGetFiniteNumber(node, out double value) && value >= range.Minimum && value <= range.Maximum;

    public static SurfaceProperties Read(JsonNode? value)
    {
        return new SurfaceProperties(
            JsonScalar.Number(value?["hue"], SurfaceProperties.Default.Hue),
            JsonScalar.Number(value?["opacity"], SurfaceProperties.Default.Opacity),
            JsonScalar.Number(value?["lightBlock"], SurfaceProperties.Default.LightBlock),
            JsonScalar.Number(value?["lightingWeight"], SurfaceProperties.Default.LightingWeight));
    }

    public static JsonObject ToJson(SurfaceProperties values) => new()
    {
        ["hue"] = values.Hue,
        ["opacity"] = values.Opacity,
        ["lightBlock"] = values.LightBlock,
        ["lightingWeight"] = values.LightingWeight,
    };

    public static JsonObject Merge(JsonNode? inherited, JsonObject overrides)
    {
        JsonObject result = ToJson(Read(inherited));
        foreach ((string id, JsonNode? value) in overrides)
            result[id] = value?.DeepClone();
        return result;
    }

    public static JsonObject? EditOverride(JsonNode? current, string id, JsonNode? value)
    {
        JsonObject result = current?.DeepClone() as JsonObject ?? [];
        if (value is null)
            result.Remove(id);
        else
            result[id] = value.DeepClone();
        return result.Count == 0 ? null : result;
    }
}
