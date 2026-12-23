using System;
using System.Collections.Generic;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Plugin.Abstractions;

public enum PluginToolAccess
{
    Read,
    Edit,
    Run,
    Delete
}

public sealed record PluginToolset(string Name, IReadOnlyList<PluginToolDefinition> Tools);

public sealed record PluginToolDefinition(string Name, string Description, PluginToolAccess Access,
    JsonObject InputSchema, Func<PluginToolContext, JsonObject, CancellationToken, Task<JsonNode?>> Handler);

public sealed record PluginToolContext(
    Func<string, string, CancellationToken, Task<JsonObject>> ReadResourceAsync,
    Action<string> WriteLine)
{
    public required string Revision { get; init; }
    public required IMapEditorHost MapEditorHost { get; init; }
}
