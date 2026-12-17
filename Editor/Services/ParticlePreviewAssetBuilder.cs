using Ludork.Models;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Services;

internal static class ParticlePreviewAssetBuilder
{
    public static JsonObject Build(JsonObject source, IReadOnlyDictionary<string, CurveSnapshot> curves)
    {
        if (ParticleAssetSchema.Validate(source, JsonScalar.String(source["name"], "Preview")).FirstOrDefault() is string failure)
            return new JsonObject { ["previewError"] = failure };
        JsonObject asset = (JsonObject)source.DeepClone();
        asset["type"] = "particle";
        foreach (JsonObject track in (asset["tracks"] as JsonArray ?? []).OfType<JsonObject>())
            if (ParticleAssetSchema.ResolveCurveReferences(track, curves, expandForPreview: true) is string error)
                return new JsonObject { ["previewError"] = error };
        return asset;
    }
}
