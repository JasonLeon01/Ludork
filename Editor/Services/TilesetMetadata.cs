using Ludork.Models;
using System;
using System.Globalization;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Services;

internal static class TilesetMetadata
{
    public static readonly string[] MaterialTables = ["materials", "surfaceProperties", "materialParameters"];

    public static bool IsValidValue(string property, JsonNode value, bool isAutoTile)
    {
        return property switch
        {
            "passable" => value is JsonValue boolean && boolean.TryGetValue(out bool _),
            "material" or "materials" => (property == "material") == isAutoTile && value is JsonObject instance
                && JsonScalar.String(instance["material"]) is string path
                && instance["surfaceProperties"] is JsonObject surface && surface.All(pair => SurfacePropertyFields.IsValidValue(pair.Key, pair.Value))
                && instance["materialParameters"] is JsonObject parameters
                && (path.Length == 0 ? parameters.Count == 0 : GameDataPath.TryGetMaterialKey(path, out _)),
            "dir4" => !isAutoTile && value is JsonArray directions && directions.Count == 4
                && directions[0] is JsonValue down && down.TryGetValue(out bool _)
                && directions[1] is JsonValue left && left.TryGetValue(out bool _)
                && directions[2] is JsonValue right && right.TryGetValue(out bool _)
                && directions[3] is JsonValue up && up.TryGetValue(out bool _),
            _ => false,
        };
    }

    public static JsonNode Read(JsonObject source, string property, int index, bool isAutoTile)
    {
        if (property is "material" or "materials")
        {
            string key = index.ToString(CultureInfo.InvariantCulture);
            JsonNode? read(string name) => isAutoTile ? source[name] : source[name]?[key];
            return new JsonObject
            {
                ["material"] = JsonScalar.String(read(property), string.Empty),
                ["surfaceProperties"] = read("surfaceProperties")?.DeepClone() ?? new JsonObject(),
                ["materialParameters"] = read("materialParameters")?.DeepClone() ?? new JsonObject(),
            };
        }
        JsonNode? value = isAutoTile
            ? source[property]
            : source[property] is JsonArray values && index >= 0 && index < values.Count ? values[index] : null;
        return value?.DeepClone() ?? CreateDefaultValue(property, isAutoTile);
    }

    public static void Apply(JsonObject target, string property, JsonNode value, IReadOnlyList<int> indices, int count, bool isAutoTile)
    {
        if (property is "material" or "materials")
        {
            foreach (JsonDataEdit edit in MaterialEdits((JsonObject)value, indices, isAutoTile))
                edit.Apply(target);
            return;
        }
        if (isAutoTile)
        {
            target[property] = value.DeepClone();
            return;
        }
        JsonArray values = Resize(target, property, count, () => CreateDefaultValue(property, false));
        foreach (int index in indices)
            values[index] = value.DeepClone();
    }

    public static void ValidateMaterials(JsonObject source, bool isAutoTile, string path,
        IReadOnlyDictionary<string, JsonObject> materials, ICollection<string> errors)
    {
        if (isAutoTile)
        {
            MaterialAssetSchema.ValidateReference(source["material"], path + ".material", errors);
            validateSurface(source["surfaceProperties"], path + ".surfaceProperties", errors);
            MaterialAssetSchema.ValidateParameters(source["material"], source["materialParameters"],
                path + ".materialParameters", materials, errors);
            return;
        }
        foreach (string table in MaterialTables)
        {
            if (source[table] is not JsonObject entries)
            {
                if (table == "materials" || source.ContainsKey(table))
                    errors.Add($"{path}.{table} must be a sparse object");
                continue;
            }
            foreach ((string key, JsonNode? value) in entries)
            {
                string location = $"{path}.{table}.{key}";
                if (!int.TryParse(key, out int index) || index < 0 || index.ToString(CultureInfo.InvariantCulture) != key)
                    errors.Add($"{path}.{table} contains an invalid tile index: {key}");
                if (table == "materials")
                {
                    if (string.IsNullOrEmpty(JsonScalar.String(value)))
                        errors.Add(location + " requires a non-empty material path");
                    else
                        MaterialAssetSchema.ValidateReference(value, location, errors);
                }
                else if (value is not JsonObject)
                    errors.Add(location + " must be an object");
                else if (table == "surfaceProperties")
                    validateSurface(value, location, errors);
                else
                    MaterialAssetSchema.ValidateParameters((source["materials"] as JsonObject)?[key], value, location, materials, errors);
            }
        }
    }

    private static void validateSurface(JsonNode? value, string path, ICollection<string> errors)
    {
        if (value is JsonObject surface)
        {
            foreach ((string id, JsonNode? number) in surface)
                if (!SurfacePropertyFields.IsValidValue(id, number))
                    errors.Add($"{path}.{id} is unknown or outside its range");
        }
        else if (value is not null)
            errors.Add(path + " must be an object");
    }

    public static IEnumerable<JsonDataEdit> MaterialEdits(JsonObject value, IReadOnlyList<int> indices, bool isAutoTile)
    {
        JsonObject surface = (JsonObject)value["surfaceProperties"]!.DeepClone();
        foreach ((string id, double initial, _) in SurfacePropertyFields.Fields)
            if (JsonScalar.TryGetNumber(surface[id], out double number) && number == initial)
                surface.Remove(id);
        foreach (string table in MaterialTables)
        {
            string field = table == "materials" ? "material" : table;
            JsonNode entry = field == "surfaceProperties" ? surface : value[field]!;
            bool remove = entry is JsonObject obj ? obj.Count == 0 : !isAutoTile && entry.GetValue<string>().Length == 0;
            JsonDataEdit.Operation kind = remove ? JsonDataEdit.Operation.Remove : JsonDataEdit.Operation.Set;
            if (isAutoTile)
                yield return new JsonDataEdit(kind, [field], entry);
            else
                foreach (int index in indices)
                    yield return new JsonDataEdit(kind, [table, index.ToString(CultureInfo.InvariantCulture)], entry);
        }
    }

    public static void ResizeForImage(JsonObject target, int count)
    {
        Resize(target, "passable", count, () => JsonValue.Create(true)!);
        target["materials"] ??= new JsonObject();
        foreach (string table in MaterialTables)
            if (target[table] is JsonObject entries)
                foreach (string key in entries.Select(pair => pair.Key).ToArray())
                    if (!int.TryParse(key, out int index) || index < 0 || index >= count)
                        entries.Remove(key);
        Resize(target, "dir4", count, () => new JsonArray(true, true, true, true));
    }

    private static JsonNode CreateDefaultValue(string property, bool isAutoTile) => property switch
    {
        "passable" => JsonValue.Create(isAutoTile)!,
        "dir4" => new JsonArray(true, true, true, true),
        _ => throw new ArgumentException(nameof(property)),
    };

    private static JsonArray Resize(JsonObject target, string property, int count, Func<JsonNode> createValue)
    {
        JsonArray values = target[property] as JsonArray ?? new JsonArray();
        while (values.Count < count)
            values.Add(createValue());
        while (values.Count > count)
            values.RemoveAt(values.Count - 1);
        target[property] = values;
        return values;
    }
}
