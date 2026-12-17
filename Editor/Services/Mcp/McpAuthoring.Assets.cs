using Avalonia.Media.Imaging;
using Ludork.Models;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json;
using System.Text.Json.Nodes;

namespace Ludork.Services.Mcp;

internal static partial class McpAuthoring
{
    private static void checkBlueprintFields(ProjectDataStore store, JsonObject fields)
    {
        if (fields.ContainsKey("graph"))
            only(objectField(fields, "graph"), "nodeGraph", "startNodes");
        if (fields.ContainsKey("parent"))
        {
            string parent = text(fields, "parent");
            if (BlueprintReference.IsReference(parent))
                CheckKey(store, "Blueprints", BlueprintReference.NormalizeKey(parent));
            else
                checkType(store, LuaMetadataType.Parse(parent));
        }
        if (fields.ContainsKey("attrDefs"))
            foreach ((string name, JsonNode? _) in objectField(fields, "attrDefs"))
                checkType(store, LuaMetadataType.Parse(objectField(fields["attrDefs"]!.AsObject(), name)["type"]));
        if (fields["attrs"] is JsonObject attrs && attrs.ContainsKey("scriptPath"))
        {
            string path = stringField(attrs, "scriptPath");
            if (path.Length == 0)
                return;
            if (ScriptMixinPaths.Normalize(path) != path || !path.Split('/').All(McpFiles.ValidSegment)
                || !EditorPathSandbox.TryResolve(store.ProjectPath, ScriptMixinPaths.GetScriptPath(store.ProjectPath, path), out _)
                || !EditorPathSandbox.TryResolve(store.ProjectPath, ScriptMixinPaths.GetMetadataPath(store.ProjectPath, path),
                    out _, allowMissing: true))
                throw invalid("scriptPath must name an existing Lua file under Scripts/Mixins without links.");
        }
    }

    private static void checkType(ProjectDataStore store, LuaMetadataType type)
    {
        if (type.Kind is LuaMetadataTypeKind.Named or LuaMetadataTypeKind.Enum)
        {
            string[] parts = type.Name.Split('.');
            if (!parts.All(McpFiles.ValidSegment))
                throw invalid("Expected a qualified project type.");
            if (parts.Length > 1)
            {
                string module = Path.Combine("Scripts", string.Join('/', parts[..^1]));
                if (!EditorPathSandbox.TryResolve(store.ProjectPath, module + "_meta.lua", out _, allowMissing: true)
                    || !EditorPathSandbox.TryResolve(store.ProjectPath, Path.Combine(module, parts[^1])
                        + (type.Kind == LuaMetadataTypeKind.Enum ? ".lua" : "_meta.lua"), out _, allowMissing: true))
                    throw invalid("Type metadata paths cannot contain links.");
            }
        }
        foreach (LuaMetadataType argument in type.Arguments)
            checkType(store, argument);
    }

    private static void editAsset(ProjectDataStore store, string section, string key, JsonObject changes)
    {
        JsonObject current = store.GetReferenceSection(section)[key];
        JsonObject candidate = (JsonObject)current.DeepClone();
        string[] names = section switch
        {
            "Blueprints" => ["parent", "attrs", "attrDefs", "graph"],
            "CommonFunctions" => ["parent", "nodeGraph", "startNodes"],
            "UI" => ["type", "designSize", "palette", "root", "animations"],
            "Animations" => ["name", "frameRate", "assets", "timeLines", "timeTags"],
            "Particles" => ["name", "seed", "simulationRate", "timeTags", "tracks", "soundTracks"],
            "Subtitles" => ["type", "sections"],
            "Materials" => ["version", "parameters", "graph", "rendering", "editor"],
            "Curves" => ["type", "name", "defaultValue", "preInfinity", "postInfinity", "keys"],
            "TextConfigs" => (JsonScalar.String(current["type"]) == "plainTextConfig"
                ? AssetDataService.createPlainTextConfig(key) : AssetDataService.createRichTextConfig(key)).Select(pair => pair.Key).ToArray(),
            _ => throw invalid($"Unsupported section {section}.")
        };
        only(changes, names);
        foreach ((string name, JsonNode? value) in changes)
        {
            if (name == "type" && !JsonNode.DeepEquals(current[name], value))
                throw invalid("Create another resource to change its type.");
            if (value is null || current[name] is JsonNode existing && !sameKind(existing, value))
                throw invalid($"Invalid value for {section}/{key}.{name}.");
            candidate[name] = value.DeepClone();
        }
        if (JsonNode.DeepEquals(current, candidate))
            return;
        bool changed = section switch
        {
            "Blueprints" => store.Blueprints.UpdateBlueprint(key, candidate),
            "CommonFunctions" => store.Blueprints.UpdateCommonFunction(key, candidate),
            "UI" => store.UiAssets.UpdateUiAsset(key, candidate),
            "Animations" => store.Assets.UpdateAnimation(key, candidate),
            "Particles" => store.Assets.UpdateParticle(key, candidate),
            "Subtitles" => store.Subtitles.UpdateSubtitle(key, candidate),
            "Materials" => store.Assets.UpdateMaterial(key, candidate),
            "Curves" => store.Assets.UpdateCurve(key, candidate),
            "TextConfigs" => store.Assets.UpdateTextConfig(key, candidate),
            _ => false
        };
        require(changed, $"Cannot update {section}/{key}.");
    }

    private static bool sameKind(JsonNode expected, JsonNode value) =>
        expected.GetValueKind() == value.GetValueKind()
        || expected.GetValueKind() is JsonValueKind.True or JsonValueKind.False
            && value.GetValueKind() is JsonValueKind.True or JsonValueKind.False;

    private static void validateParticleReferences(ProjectDataStore store, JsonObject data)
    {
        HashSet<string> assets = new(StringComparer.Ordinal);
        foreach (JsonObject track in (data["tracks"] as JsonArray ?? []).OfType<JsonObject>())
        {
            if (track["ribbon"] is JsonObject && JsonScalar.String(track["texture"]) is { Length: > 0 } texture)
                assets.Add(texture);
            bool distortion = ParticleAssetSchema.UsesDistortion(track);
            if (distortion && JsonScalar.String(track["distortion"]!["type"]) == "texture")
                assets.Add(text(track["distortion"]!.AsObject(), "texture"));
            foreach (string channel in ParticleAssetSchema.MotionChannels(track))
            {
                if (channel == "distortion" && !distortion)
                    continue;
                if (JsonScalar.String(track["curves"]?[channel]) is string key)
                    require(store.Assets.CurvesData.TryGetValue(key, out CurveSnapshot? curve) && curve.Type == "curve",
                        $"Particle {channel} requires a scalar curve: {key}.");
            }
        }
        foreach (JsonObject sound in (data["soundTracks"] as JsonArray ?? []).OfType<JsonObject>())
            foreach (JsonObject item in (sound["events"] as JsonArray ?? []).OfType<JsonObject>())
                assets.Add(text(item, "asset"));
        ProjectAssetPaths paths = store.AssetPaths;
        checkErrors(EditorValidationBatch.RunFiles(assets.ToArray(), path =>
            paths.TryResolveAsset(path, out _) ? "" : $"Cannot resolve particle asset {path}.")
            .Where(error => error.Length > 0));
    }

    private static void validateAnimation(JsonObject candidate)
    {
        require(JsonScalar.FiniteNumber(candidate["frameRate"]) > 0, "frameRate must be positive.");
        if (candidate["assets"] is not JsonArray assets || assets.Any(item => !JsonScalar.TryGetString(item, out _))
            || candidate["timeLines"] is not JsonArray timelines)
            throw invalid("Animation requires an assets array of paths and a timeLines array.");
        foreach (JsonNode? timeline in timelines)
        {
            if (timeline is not JsonObject line || line["timeSegments"] is not JsonArray segments)
                throw invalid("Each timeline requires a timeSegments array.");
            foreach (JsonNode? segment in segments)
                if (segment is not JsonObject entry || (uint)integer(entry, "asset") >= assets.Count)
                    throw invalid("Segment asset index is outside the assets array.");
        }
    }

    private static void validateCurve(JsonObject candidate)
    {
        int components = AssetDataService.curveComponentCount(text(candidate, "type"));
        bool valid(JsonNode? value) => components == 1 ? JsonScalar.TryGetFiniteNumber(value, out _)
            : value is JsonArray array && array.Count == components && array.All(item => JsonScalar.TryGetFiniteNumber(item, out _));
        if (!valid(candidate["defaultValue"]) || candidate["keys"] is not JsonArray keys)
            throw invalid("Curve requires a correctly sized defaultValue and a keys array.");
        double last = double.NegativeInfinity;
        foreach (JsonNode? key in keys)
        {
            if (key is not JsonObject point || !JsonScalar.TryGetFiniteNumber(point["time"], out double time)
                || time < last || !valid(point["value"]) || point.ContainsKey("arriveTangent") && !valid(point["arriveTangent"])
                || point.ContainsKey("leaveTangent") && !valid(point["leaveTangent"]))
                throw invalid("Curve keys must be ordered by time with matching value and tangent sizes.");
            last = time;
        }
    }

    private static void editTileset(ProjectDataStore store, string section, string key, JsonObject changes)
    {
        only(changes, "name", "fileName", "metadata");
        bool auto = section == "AutoTiles";
        JsonObject current = store.GetReferenceSection(section)[key];
        if (changes.ContainsKey("name"))
            store.Assets.UpdateTilesetName(key, auto, text(changes, "name"));
        if (changes.ContainsKey("fileName") && !JsonNode.DeepEquals(current["fileName"], changes["fileName"]))
        {
            string path = text(changes, "fileName");
            using Bitmap image = imageFor(store, path);
            require(store.Assets.UpdateTilesetImage(key, auto, path, image.PixelSize.Width, image.PixelSize.Height),
                $"Cannot use {path} for {section}/{key}. Check image dimensions.");
            current = store.GetReferenceSection(section)[key];
        }
        if (!changes.ContainsKey("metadata"))
            return;
        string file = JsonScalar.String(current["fileName"], string.Empty)!;
        int count = auto ? 1 : tileCount(store, current);
        foreach (JsonObject edit in items(changes, "metadata"))
        {
            only(edit, "property", "indices", "value");
            string property = text(edit, "property");
            JsonNode value = edit["value"] ?? throw invalid($"Missing value for {property}.");
            int[] indices = auto ? [0] : (edit["indices"] as JsonArray ?? []).Select(node =>
                node is JsonValue scalar && scalar.TryGetValue(out int index) ? index : throw invalid("Expected integer tile indices.")).ToArray();
            require(indices.Length > 0 && indices.All(index => index >= 0 && index < count)
                && TilesetMetadata.IsValidValue(property, value, auto), $"Invalid tile indices or value for {property}.");
            if (indices.Any(index => !JsonNode.DeepEquals(TilesetMetadata.Read(current, property, index, auto), value)))
                require(store.Assets.UpdateTilesetMetadata(key, auto, file, property, value, indices, count), $"Cannot update {property}.");
        }
    }

    private static Bitmap imageFor(ProjectDataStore store, string path)
    {
        if (!store.AssetPaths.TryResolveAsset(path, out string file)
            || !EditorPathSandbox.TryResolve(store.ProjectPath, file, out _))
            throw invalid($"Cannot resolve image {path}.");
        return new Bitmap(file);
    }

    private static int tileCount(ProjectDataStore store, JsonObject tileset)
    {
        string? path = JsonScalar.String(tileset["fileName"]);
        if (string.IsNullOrEmpty(path))
            return (tileset["passable"] as JsonArray)?.Count ?? 0;
        using Bitmap image = imageFor(store, path);
        int size = Math.Max(store.Configs.getCellSize(), 1);
        return image.PixelSize.Width / size * (image.PixelSize.Height / size);
    }
}
