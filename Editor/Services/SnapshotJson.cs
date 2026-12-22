using System;
using System.Collections.Generic;
using System.Text.Json.Nodes;
using Ludork.Models;

namespace Ludork.Services;

internal static class SnapshotJson
{
    public static IReadOnlyDictionary<string, T> FromDictionary<T>(
        IReadOnlyDictionary<string, JsonObject> documents, Func<JsonObject, T> create)
        where T : IEditorDataSnapshot => new SnapshotDictionary<JsonObject, T>(documents, create);

    public static IReadOnlyDictionary<string, JsonObject> ToDictionary<T>(IReadOnlyDictionary<string, T> snapshots)
        where T : IEditorDataSnapshot => new SnapshotDictionary<T, JsonObject>(snapshots, value => value.ToJson());
}
