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
        IReadOnlyDictionary<string, JsonObject> materials, ICollection<string> errors)
    {
        if (values is null or JsonObject { Count: 0 })
            return;
        if (values is not JsonObject overrides)
        {
            errors.Add(path + " must be an object");
            return;
        }
        if (!GameDataPath.TryGetMaterialKey(JsonScalar.String(material), out string key)
            || !materials.TryGetValue(key, out JsonObject? asset) || asset["parameters"] is not JsonArray parameters)
        {
            errors.Add(path + " requires an existing material");
            return;
        }
        foreach ((string id, JsonNode? value) in overrides)
        {
            JsonObject? descriptor = parameters.OfType<JsonObject>().FirstOrDefault(item => JsonScalar.String(item["id"]) == id);
            if (descriptor is null || !validParameter(descriptor, value))
                errors.Add($"{path}.{id} is invalid for {key}");
        }
    }

    private static bool validParameter(JsonObject parameter, JsonNode? value)
    {
        string? type = JsonScalar.String(parameter["type"]);
        if (type == "texture")
            return JsonScalar.TryGetString(value, out string texture) && (texture.Length == 0 || GameAssetPath.IsCanonical(texture));
        if (type == "bool")
            return value is JsonValue boolean && boolean.TryGetValue<bool>(out _);
        bool inRange(JsonNode? node) => JsonScalar.TryGetFiniteNumber(node, out double number)
            && (type != "color" || number is >= 0 and <= 1)
            && number >= JsonScalar.Number(parameter["min"], double.NegativeInfinity)
            && number <= JsonScalar.Number(parameter["max"], double.PositiveInfinity);
        if (type == "float")
            return inRange(value);
        int count = type switch { "vec2" => 2, "vec3" => 3, "vec4" or "color" => 4, _ => -1 };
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
