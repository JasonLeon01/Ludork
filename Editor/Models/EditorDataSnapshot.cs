using Ludork.Services;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Models;

public abstract class EditorDataSnapshot : IEditorDataSnapshot
{
    protected EditorDataSnapshot(JsonObject data) => SnapshotData = (JsonObject)data.DeepClone();
    protected JsonObject SnapshotData { get; }
    public JsonObject ToJson() => (JsonObject)SnapshotData.DeepClone();
    protected string Text(string name, string fallback = "") => JsonScalar.String(SnapshotData, name, fallback);
    protected double Number(string name, double fallback = 0) => JsonScalar.NumberFromText(SnapshotData[name], fallback);
    protected bool Boolean(string name, bool fallback = false) => JsonScalar.Bool(SnapshotData, name, fallback);
    protected JsonNode? ReadValue(string name) => SnapshotData[name]?.DeepClone();
    protected IReadOnlyList<T> Objects<T>(string name, Func<JsonObject, T> create) => (SnapshotData[name] as JsonArray ?? []).OfType<JsonObject>().Select(create).ToArray();
    protected IReadOnlyList<string> Strings(string name) => (SnapshotData[name] as JsonArray ?? []).Select(value => value?.GetValue<string>() ?? string.Empty).ToArray();
    protected IReadOnlyList<double> Numbers(string name) => (SnapshotData[name] as JsonArray ?? []).Select(value => JsonScalar.NumberFromText(value)).ToArray();
}
