using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Services;

internal static class ActorMaterialReference
{
    public static bool IsField(string name, string? sourceClass) => name == "material" && sourceClass == "Engine.Actor";

    public static IEnumerable<KeyValuePair<string, JsonNode?>> ResolveAttributes(
        JsonObject attributes,
        Func<string, (string? SourceClass, JsonNode? Value)> readParent)
    {
        IEnumerable<KeyValuePair<string, JsonNode?>> result = attributes;
        if (attributes["material"] is JsonValue material && !attributes.ContainsKey("materialParameters")
            && readParent("material") is ("Engine.Actor", var inherited)
            && JsonScalar.String(material) != JsonScalar.String(inherited, string.Empty)
            && readParent("materialParameters").Value is JsonObject { Count: > 0 })
            result = result.Append(new KeyValuePair<string, JsonNode?>("materialParameters", new JsonObject()));
        if (attributes[SurfacePropertyFields.Name] is JsonObject surface
            && readParent(SurfacePropertyFields.Name) is ("Engine.Actor", var baseSurface))
        {
            JsonObject resolved = SurfacePropertyFields.Merge(baseSurface, surface);
            result = result.Select(entry => entry.Key == SurfacePropertyFields.Name
                ? new KeyValuePair<string, JsonNode?>(entry.Key, resolved) : entry);
        }
        return result;
    }
}
