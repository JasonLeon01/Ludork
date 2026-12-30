using Ludork.Models;
using Ludork.Plugin.Abstractions;
using System;
using System.Text.Json.Nodes;

namespace Ludork.Services;

public static class BlueprintNodeDisplayText
{
    public static string GetTitle(
        BlueprintGraphNodeDefinition definition,
        string? projectPath = null)
    {
        if (BlueprintCastCatalog.Target(definition.RuntimePath) is not null)
            return GetGraphTitle(definition.RuntimePath, definition, projectPath);
        if (definition.RuntimePath.StartsWith("super.", StringComparison.Ordinal))
        {
            return "Parent: " + DisplayNameService.Resolve(
                DisplayNameKind.BlueprintNode,
                definition.MemberName,
                projectPath);
        }
        string? explicitName = GetExplicitDisplayName(definition);
        string displayName = DisplayNameService.Resolve(
            DisplayNameKind.BlueprintNode,
            definition.MemberName,
            projectPath,
            explicitName);
        return definition.IsParent && explicitName is null
            ? $"(parent){displayName}"
            : displayName;
    }

    public static string GetGraphTitle(
        string nodeFunction,
        BlueprintGraphNodeDefinition? definition,
        string? projectPath = null)
    {
        (string key, string prefix, string? explicitName) = GetGraphParts(
            nodeFunction,
            GetExplicitDisplayName(definition));
        if (string.IsNullOrWhiteSpace(key))
            return explicitName ?? nodeFunction;
        string displayName = DisplayNameService.Resolve(
            DisplayNameKind.BlueprintNode,
            key,
            projectPath,
            explicitName);
        return prefix.Length == 0 ? displayName : prefix + displayName;
    }

    public static (string Key, string Prefix, string? ExplicitName) GetGraphParts(
        string nodeFunction,
        string? explicitDisplayName)
    {
        if (nodeFunction.StartsWith("super.", StringComparison.Ordinal))
            return (nodeFunction[6..], "Parent: ", null);
        int separator = nodeFunction.LastIndexOf('.');
        string memberName = separator >= 0 && separator < nodeFunction.Length - 1
            ? nodeFunction[(separator + 1)..]
            : nodeFunction;
        if (BlueprintCastCatalog.Target(nodeFunction) is string target)
            return (memberName, "Cast To ", BlueprintReference.IsReference(target)
                ? BlueprintReference.NormalizeKey(target) : memberName);
        bool isParent = explicitDisplayName is null
            && !nodeFunction.Contains('.', StringComparison.Ordinal)
            && !string.IsNullOrWhiteSpace(memberName);
        return (memberName, isParent ? "(parent)" : string.Empty, explicitDisplayName);
    }

    public static string? GetExplicitDisplayName(BlueprintGraphNodeDefinition? definition)
    {
        return definition?.Meta["DisplayName"] is JsonValue value
            && value.TryGetValue(out string? displayName)
                ? displayName
                : null;
    }
}
