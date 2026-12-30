using Ludork.Models;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Services;

internal sealed class BlueprintCastCatalog
{
    private const string Prefix = "Cast.";
    private readonly Dictionary<string, string> parents = new(StringComparer.Ordinal);
    private readonly Dictionary<string, string> declaredParents = new(StringComparer.Ordinal);
    private readonly IReadOnlyList<LuaTypeReference> targets;
    private BlueprintGraphNodeDefinition[]? definitions;

    internal BlueprintCastCatalog(LuaMetadataService metadata, IReadOnlyDictionary<string, JsonObject>? blueprints)
    {
        LuaTypeMetadata[] types = metadata.EnumerateTypes()
            .Where(item => item.Type.ModuleName is not null && !JsonScalar.Bool(item.Meta, "StaticOnly")
                && (item.ModuleReturn || item.Bases.Count != 0 || metadata.HasClassDeclaration(item.Type.QualifiedName)))
            .ToArray();
        string[] scripts = types.Select(item => ScriptPath(item.Type)).OfType<string>()
            .Distinct(StringComparer.Ordinal).ToArray();
        HashSet<string> missing = EditorValidationBatch.RunFiles(scripts, script =>
            System.IO.File.Exists(System.IO.Path.Combine(metadata.ProjectPath, script)) ? null : script)
            .OfType<string>().ToHashSet(StringComparer.Ordinal);
        Dictionary<string, LuaTypeReference> targets = new(StringComparer.Ordinal);
        Dictionary<string, string> modules = new(StringComparer.Ordinal);
        foreach (LuaTypeMetadata item in types)
        {
            if (missing.Count != 0 && ScriptPath(item.Type) is string script && missing.Contains(script))
                continue;
            targets.Add(item.Type.QualifiedName, item.Type);
            if (item.ModuleReturn && item.Type.ModuleName is string module)
                modules[module] = item.Type.QualifiedName;
        }
        if (blueprints is not null)
        {
            foreach ((string key, JsonObject blueprint) in blueprints)
            {
                string parent = BlueprintReference.GetParent(blueprint);
                declaredParents.Add(key, parent);
                string reference = BlueprintReference.ToReference(key);
                parents.Add(reference, modules.GetValueOrDefault(parent, parent));
            }
            foreach (string reference in parents.Keys.ToArray())
            {
                string root = reference;
                HashSet<string> visited = new(StringComparer.Ordinal);
                while (parents.TryGetValue(root, out string? parent) && visited.Add(root))
                    root = parent;
                if (!targets.ContainsKey(root))
                    parents.Remove(reference);
                else
                    targets.Add(reference, LuaTypeReference.Parse(reference));
            }
        }
        this.targets = targets.Values.ToArray();
    }

    internal IReadOnlyList<BlueprintGraphNodeDefinition> Definitions =>
        definitions ??= targets.Select(BlueprintNodeDefinitionCatalog.CreateCastDefinition).ToArray();

    internal static string? ScriptPath(LuaTypeReference target) =>
        target.ModuleName is null or "Engine" or "GlobalCore" or "GlobalFunctions" ? null
        : RuntimeConstants.ScriptGroup + "/" + target.ModuleName.Replace('.', '/') + RuntimeConstants.LuaSourceExtension;

    internal bool HasParent(string key, JsonObject? blueprint) =>
        blueprint is not null && declaredParents.TryGetValue(key, out string? parent)
        && parent == BlueprintReference.GetParent(blueprint);

    internal bool IsAssignable(string source, string target, Func<string, string, bool> assignable)
    {
        while (parents.TryGetValue(source, out string? parent))
        {
            if (source == target)
                return true;
            source = parent;
        }
        return assignable(source, target);
    }

    internal static string Path(string target) => Prefix + target;

    internal static string? Target(string? path) =>
        path?.StartsWith(Prefix, StringComparison.Ordinal) == true ? path[Prefix.Length..] : null;

    internal static string? ProjectTarget(string? path) =>
        Target(path) is string target && BlueprintReference.IsReference(target) ? target : null;

    internal static IEnumerable<string> Targets(JsonObject source)
    {
        if ((source["graph"] ?? source)["nodeGraph"] is not JsonObject events)
            yield break;
        foreach ((_, JsonNode? graph) in events)
        {
            if (graph?["nodes"] is not JsonArray nodes)
                continue;
            foreach (JsonObject node in nodes.OfType<JsonObject>())
                if (Target(JsonScalar.String(node["nodeFunction"])) is string { Length: > 0 } target)
                    yield return target;
        }
    }
}
