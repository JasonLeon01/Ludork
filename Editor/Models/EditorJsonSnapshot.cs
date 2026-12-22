using Ludork.Services;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Models;

public abstract class EditorJsonSnapshot(JsonObject source) : EditorDataSnapshot(source)
{
    protected JsonObject ReadObject(string name) => SnapshotData[name]?.DeepClone() as JsonObject ?? [];
    protected JsonArray ReadArray(string name) => SnapshotData[name]?.DeepClone() as JsonArray ?? [];
    protected bool HasProperty(string name) => SnapshotData.ContainsKey(name);
    protected string? ReadString(string name) => JsonScalar.String(SnapshotData[name]);
    protected bool ReadBoolean(string name) => Boolean(name);
    protected double? ReadNumber(string name) => ReadFiniteNumber(SnapshotData[name]);

    protected static double? ReadFiniteNumber(JsonNode? value)
        => JsonScalar.TryGetFiniteNumber(value, out double number) ? number : null;

    protected int? ReadInteger(string name)
    {
        double? value = ReadNumber(name);
        return value is double number && number == Math.Truncate(number) && number >= int.MinValue && number <= int.MaxValue
            ? (int)number
            : null;
    }

    protected IReadOnlyDictionary<string, T> ReadObjects<T>(string name, Func<JsonObject, T> factory)
    {
        return SnapshotData[name] is JsonObject objects
            ? objects.Where(entry => entry.Value is JsonObject).ToDictionary(entry => entry.Key, entry => factory((JsonObject)entry.Value!), StringComparer.Ordinal)
            : new Dictionary<string, T>(StringComparer.Ordinal);
    }
}
