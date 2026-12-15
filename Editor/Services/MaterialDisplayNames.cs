using Ludork.Plugin.Abstractions;
using System.Text.Json.Nodes;

namespace Ludork.Services;

internal static class MaterialDisplayNames
{
    public static string Parameter(JsonObject parameter, string projectPath)
    {
        string id = parameter["id"]!.GetValue<string>();
        string? name = parameter["displayName"]?.GetValue<string>();
        return !string.IsNullOrWhiteSpace(name) && name != id ? name : Label(id, projectPath);
    }

    public static string Label(string key, string projectPath) =>
        DisplayNameService.Resolve(DisplayNameKind.Label, key, projectPath, key);

    public static string Node(string key, string projectPath, string? displayName = null) =>
        DisplayNameService.Resolve(DisplayNameKind.BlueprintNode, key, projectPath, displayName ?? key);
}
