using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Services;

public static class MaterialAssetSchema
{
    internal static JsonObject EditableCopy(JsonObject source) =>
        new(source.Where(entry => entry.Key != "compiledContent").Select(entry =>
            new KeyValuePair<string, JsonNode?>(entry.Key, entry.Value?.DeepClone())));

    internal static bool ContentEquals(JsonObject? left, JsonObject? right)
    {
        if (ReferenceEquals(left, right))
            return true;
        if (left is null || right is null)
            return false;
        static bool isSource(string key) => key is not ("editor" or "compiledContent");
        if (left.Count(entry => isSource(entry.Key)) != right.Count(entry => isSource(entry.Key)))
            return false;
        foreach (KeyValuePair<string, JsonNode?> entry in left)
        {
            if (!isSource(entry.Key))
                continue;
            if (!right.TryGetPropertyValue(entry.Key, out JsonNode? value) || !JsonNode.DeepEquals(entry.Value, value))
                return false;
        }
        return true;
    }

    public static void ValidateReference(JsonNode? value, string path, ICollection<string> errors)
    {
        if (value is null)
            return;
        if (value is not JsonValue scalar || !scalar.TryGetValue<string>(out string? text)
            || text.Length != 0 && !GameDataPath.TryGetMaterialKey(text, out _))
            errors.Add(path + " must reference a Data/Materials/*.json file");
    }

    internal static void ValidateParameters(JsonNode? material, JsonNode? values, string path,
        IReadOnlyDictionary<string, JsonObject> materials, ICollection<string> errors, Func<string, bool>? textureExists = null)
    {
        if (values is null or JsonObject { Count: 0 })
            return;
        if (values is not JsonObject overrides)
        {
            errors.Add(path + " must be an object");
            return;
        }
        if (!GameDataPath.TryGetMaterialKey(JsonScalar.String(material), out string key)
            || materials.GetValueOrDefault(key)?["parameters"] is not JsonArray parameters)
        {
            errors.Add(path + " requires an existing material");
            return;
        }
        validateOverrides(key, overrides, path,
            id => parameters.OfType<JsonObject>().FirstOrDefault(item => JsonScalar.String(item["id"]) == id),
            (field, message) => errors.Add(field + " " + message), textureExists);
    }

    internal static void ValidateUiParameters(string key, JsonArray? parameters, JsonObject? overrides, string path,
        Func<string, bool> textureExists, Action<string, string> report)
    {
        string materialPath = path + ".material.parameters";
        if (parameters is null)
        {
            report(materialPath, "must be an array");
            return;
        }
        Dictionary<string, JsonObject> declared = new(StringComparer.Ordinal);
        for (int index = 0; index < parameters.Count; index++)
        {
            string source = $"{materialPath}[{index}]";
            if (parameters[index] is not JsonObject descriptor
                || JsonScalar.String(descriptor["id"]) is not { Length: > 0 } id
                || !declared.TryAdd(id, descriptor))
            {
                report(source + ".id", "must be a non-empty unique string");
                return;
            }
            string? type = JsonScalar.String(descriptor["type"]);
            if (type is null || type is not ("bool" or "texture") && !UiValidationSchema.Current.MaterialWidths.ContainsKey(type))
            {
                report(source + ".type", "is not a material parameter type");
                return;
            }
            if (!descriptor.ContainsKey("default"))
            {
                report(source + ".default", "is required");
                return;
            }
        }
        if (overrides is not null)
            validateOverrides(key, overrides, path + ".materialParameters", id => declared.GetValueOrDefault(id), report, textureExists);
    }

    private static void validateOverrides(string key, JsonObject overrides, string path,
        Func<string, JsonObject?> resolve, Action<string, string> report, Func<string, bool>? textureExists = null)
    {
        foreach ((string id, JsonNode? value) in overrides)
        {
            JsonObject? descriptor = resolve(id);
            if (descriptor is null || !validParameter(descriptor, value))
                report($"{path}.{id}", $"is invalid for {key}");
            else if (textureExists is not null && JsonScalar.String(descriptor["type"]) == "texture"
                     && JsonScalar.String(value) is { Length: > 0 } texture && !textureExists(texture))
                report($"{path}.{id}", $"texture was not found: {texture}");
        }
    }

    private static bool validParameter(JsonObject parameter, JsonNode? value)
    {
        string? type = JsonScalar.String(parameter["type"]);
        if (type == "texture")
            return JsonScalar.TryGetString(value, out string texture) && (texture.Length == 0 || GameAssetPath.IsCanonical(texture));
        if (type == "bool")
            return value is JsonValue boolean && boolean.TryGetValue<bool>(out _);
        static bool numeric(JsonNode? node, out double number) =>
            JsonScalar.TryGetFiniteNumber(node, out number) && number is >= -float.MaxValue and <= float.MaxValue;
        double minimum = -float.MaxValue;
        double maximum = float.MaxValue;
        if (parameter.ContainsKey("min") && !numeric(parameter["min"], out minimum)
            || parameter.ContainsKey("max") && !numeric(parameter["max"], out maximum))
            return false;
        bool inRange(JsonNode? node) => numeric(node, out double number)
            && (type != "color" || number is >= 0 and <= 1)
            && number >= minimum && number <= maximum;
        if (type is null || !UiValidationSchema.Current.MaterialWidths.TryGetValue(type, out int count))
            return false;
        if (count == 1)
            return inRange(value);
        return value is JsonArray array && array.Count == count && array.All(inRange);
    }

    public static IReadOnlyList<string> Validate(JsonObject asset, string key)
    {
        List<string> errors = [];
        string path = "Materials/" + key;
        if (asset["version"] is not JsonValue version || !version.TryGetValue<int>(out int number) || number != 1)
            errors.Add(path + ".version must be 1");
        if (asset["parameters"] is not JsonArray)
            errors.Add(path + ".parameters must be an array");
        if (asset["graph"] is not JsonObject graph || graph["nodes"] is not JsonArray)
            errors.Add(path + ".graph.nodes must be an array");
        return errors;
    }
}
