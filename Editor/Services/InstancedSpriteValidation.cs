using Ludork.Models;
using SkiaSharp;
using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Services;

internal sealed class InstancedSpriteValidation
{
    private readonly IReadOnlyDictionary<string, JsonObject> materials;
    private readonly ConcurrentDictionary<string, SKImageInfo> dimensions;
    private readonly Func<string, string?> resolveTexture;

    public InstancedSpriteValidation(ProjectDataStore store)
    {
        ProjectAssetPaths assets = store.AssetPaths;
        materials = store.GetReferenceSection("Materials");
        dimensions = new(store.FileSystemComparer);
        resolveTexture = reference => assets.TryResolveAsset(reference, out string file) && store.TryResolveProjectPath(file, out _)
            ? file : null;
    }

    public InstancedSpriteValidation(string projectPath, IReadOnlyDictionary<string, JsonObject> materials)
    {
        this.materials = materials;
        dimensions = new(StringComparer.Ordinal);
        resolveTexture = reference => GameAssetPath.TryResolveExistingFile(projectPath, reference, out string file)
            ? file : null;
    }

    internal static bool CanInvalidateMapOverrides(ResolvedBlueprintClass previous, ResolvedBlueprintClass current)
    {
        JsonNode? before = previous.ComponentsOfType(InstancedSpriteFields.ComponentType).FirstOrDefault()?.Value;
        JsonNode? after = current.ComponentsOfType(InstancedSpriteFields.ComponentType).FirstOrDefault()?.Value;
        if (!JsonNode.DeepEquals(before?["texture"], after?["texture"])
            || !JsonNode.DeepEquals(before?["material"], after?["material"]))
            return true;
        (long width, long height) = requiredAtlasSize(before?["instances"] as JsonArray);
        (long nextWidth, long nextHeight) = requiredAtlasSize(after?["instances"] as JsonArray);
        return nextWidth > width || nextHeight > height;
    }

    private static (long Width, long Height) requiredAtlasSize(JsonArray? instances)
    {
        long width = 0;
        long height = 0;
        if (instances is not null)
            foreach (JsonNode? item in instances)
                if (item?["textureRect"]?[0] is JsonArray rect)
                {
                    width = Math.Max(width, JsonScalar.Int64(rect[0]) + Math.Max(0, JsonScalar.Int64(rect[2])));
                    height = Math.Max(height, JsonScalar.Int64(rect[1]) + Math.Max(0, JsonScalar.Int64(rect[3])));
                }
        return (width, height);
    }

    internal IReadOnlyList<string> Validate(ResolvedBlueprintClass resolved, string prefix = "", JsonObject? overrides = null)
    {
        ResolvedBlueprintField? group = resolved.ComponentsOfType(InstancedSpriteFields.ComponentType).FirstOrDefault();
        if (group?.Value is not JsonObject component || overrides is not null && !overrides.ContainsKey(group.Name))
            return [];
        string path = overrides is null ? $"components[{group.Name}].attrs" : $"componentOverrides.{group.Name}";
        return Validate(component, prefix + path);
    }

    public IReadOnlyList<string> Validate(JsonObject component, string path)
    {
        List<string> errors = [];
        JsonNode? material = component["material"];
        MaterialAssetSchema.ValidateReference(material, path + ".material", errors);
        if (GameDataPath.TryGetMaterialKey(JsonScalar.String(material), out string key) && !materials.ContainsKey(key))
            errors.Add(path + ".material was not found: " + key);
        MaterialAssetSchema.ValidateParameters(material, component["materialParameters"], path + ".materialParameters",
            materials, errors, reference => resolveTexture(reference) is not null);
        string texture = JsonScalar.String(component, "texture", string.Empty);
        (int, int)? bounds = null;
        if (texture.Length != 0)
        {
            if (resolveTexture(texture) is not string file)
                errors.Add(path + ".texture was not found in the project: " + texture);
            else if (dimensions.GetOrAdd(file, readDimensions) is { Width: > 0, Height: > 0 } size)
                bounds = (size.Width, size.Height);
            else
                errors.Add(path + ".texture could not be read: " + texture);
        }
        if (!component.TryGetPropertyValue("instances", out JsonNode? value))
            return errors;
        if (value is not JsonArray instances)
        {
            errors.Add(path + ".instances must be an array");
            return errors;
        }
        for (int index = 0; index < instances.Count; index++)
        {
            if (InstancedSpriteFields.InstanceError(instances[index], $"{path}.instances[{index}]", bounds) is string issue)
            {
                errors.Add(issue);
                break;
            }
        }
        return errors;
    }

    internal static string? NodeInputError(LuaMetadataService? metadata, LuaMetadataType type, JsonNode? value,
        string blueprint, string path)
    {
        if (value is null || !string.IsNullOrWhiteSpace(JsonScalar.String(value)))
            return null;
        BlueprintAttributeSchema? schema = metadata is null ? null : new BlueprintAttributeSchema(metadata);
        string? checkRecord(LuaMetadataType recordType, JsonNode? record, string location)
        {
            if (schema is null)
                return InstancedSpriteFields.InstanceError(record, location);
            schema.ValidateValue(recordType, record, blueprint, location);
            return null;
        }
        try
        {
            if (type.Kind != LuaMetadataTypeKind.List)
                return checkRecord(type, value, path);
            if (value is not JsonArray instances)
                return path + " must be an array of sprite instances";
            for (int index = 0; index < instances.Count; index++)
                if (string.IsNullOrWhiteSpace(JsonScalar.String(instances[index]))
                    && checkRecord(type.Arguments[0], instances[index], $"{path}[{index}]") is string issue)
                    return issue;
        }
        catch (InvalidDataException error)
        {
            return error.Message;
        }
        return null;
    }

    private static SKImageInfo readDimensions(string file)
    {
        using SKCodec? codec = SKCodec.Create(file);
        return codec?.Info ?? default;
    }
}
