using Ludork.Models;
using Ludork.Plugin.Abstractions;
using Ludork.Services.BlueprintAssistant;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services.Mcp;

internal static class McpResources
{
    internal static IEnumerable<McpTool> Tools()
    {
        JsonObject section = McpSchema.String("Managed section", McpAuthoring.Sections);
        JsonObject query = McpSchema.String("Case-insensitive search text");
        JsonObject offset = McpSchema.Integer("First result, starting at zero");
        JsonObject limit = McpSchema.Integer("Number of results");
        yield return new("resource_list", "List working resources including unsaved documents and unloaded maps, up to 200 per page.",
            McpAccess.Read, McpSchema.Object(("section", section, false), ("query", query, false),
                ("offset", offset, false), ("limit", limit, false)),
            (context, args, _) => Task.FromResult(list(context, args)));
        yield return new("resource_schema", "Describe editable fields, types, constraints and an example for resource creation, editing or validation.",
            McpAccess.Read, McpSchema.Object(("section", section, true), ("key", McpSchema.String("Existing resource key to resolve variant fields."), false)),
            (context, args, _) => Task.FromResult(describe(context, args)));
        yield return new("resource_read", "Read the editable working copy. Maps and UI use extensionless keys. GameVariables use variable names.",
            McpAccess.Read, McpSchema.Object(("section", section, true), ("key", McpSchema.String("Resource key"), true)),
            (context, args, _) => Task.FromResult(read(context, args)));
        yield return new("asset_list", "Browse one Assets directory including pending paths. Use a returned directory as the next input.",
            McpAccess.Read, McpSchema.Object(("directory", McpSchema.String("Project-relative directory, default Assets"), false),
                ("query", query, false), ("offset", offset, false), ("limit", limit, false)),
            (context, args, _) => Task.FromResult(assets(context, args)));
        yield return new("ui_controls", "Find available native and nested UI controls with properties, defaults and child rules.",
            McpAccess.Read, McpSchema.Object(("query", query, false), ("offset", offset, false), ("limit", limit, false)),
            (context, args, _) => Task.FromResult<object>(new
            {
                ready = context.Session.UiControlRegistry.IsReady,
                controls = context.Session.UiControlRegistry.GetDescriptors().Where(item => matches(item.ControlId, args))
                    .Skip(skip(args)).Take(take(args)).ToArray()
            }));
        yield return new("api_search", "Look up Lua and bound native types, bases and callable Blueprint nodes with pins. Optionally supply a Blueprint key for member context.",
            McpAccess.Read, McpSchema.Object(("query", query, false), ("blueprint", McpSchema.String("Blueprint key"), false),
                ("limit", limit, false)), (context, args, _) => Task.FromResult(api(context, args)));
        yield return new("source_search", "Search allowed project sources or read a range from a project-relative source path.",
            McpAccess.Read, McpSchema.Object(("query", query, false), ("path", McpSchema.String("Read this file instead of searching"), false),
                ("startLine", McpSchema.Integer("First line, starting at one"), false), ("limit", limit, false)),
            (context, args, token) => Task.Run(() => source(context, args), token));
        yield return new("docs_search", "Search the versioned official manual online, or read a page by its document key.",
            McpAccess.Read, McpSchema.Object(("query", query, false), ("key", McpSchema.String("Document key to read"), false),
                ("startLine", McpSchema.Integer("First line, starting at one"), false), ("limit", limit, false)), docsAsync, OpenWorld: true);
    }

    private static int skip(JsonObject args) => Math.Max(0, args["offset"]?.GetValue<int>() ?? 0);
    private static int take(JsonObject args) => Math.Clamp(args["limit"]?.GetValue<int>() ?? 50, 1, 200);
    private static bool matches(string text, JsonObject args) =>
        text.Contains(args["query"]?.GetValue<string>() ?? "", StringComparison.OrdinalIgnoreCase);

    private static object list(McpContext context, JsonObject args)
    {
        string? filter = args["section"]?.GetValue<string>();
        ProjectDataStore data = context.Data;
        List<object> items = [];
        int total = 0;
        foreach (string section in McpAuthoring.Sections.Where(value => filter is null || value == filter))
        {
            IEnumerable<string> keys = section switch
            {
                "GameVariables" => context.Session.GameVariables.Variables.Select(variable => variable.Name),
                "Maps" => data.Maps.MapCatalog.Where(entry => entry.Kind != MapCatalogEntryKind.WorldMap).Select(entry => entry.Key),
                _ => data.GetReferenceSection(section).Keys
            };
            foreach (string key in keys.Where(key => matches(key, args)).Order(StringComparer.Ordinal))
            {
                if (total++ < skip(args) || items.Count == take(args))
                    continue;
                EditorDocument? document = section == "GameVariables" ? context.Session.GameVariables.Document : data.Documents.Find(section, key);
                items.Add(new { section, key, modified = document?.IsModified ?? false,
                    path = context.Relative(document?.Path ?? data.getSectionDataPath(section, key)) });
            }
        }
        return new { total, items };
    }

    private static GameVariableDefinition requireVariable(McpContext context, string key)
    {
        if (!context.Session.GameVariables.TryGet(key, out GameVariableDefinition? item) || item is null)
            throw new McpException("not_found", "Unknown game variable.");
        return item;
    }

    private static EditorDocument requireDocument(McpContext context, string section, string key)
    {
        McpAuthoring.CheckKey(context.Data, section, key);
        EditorDocument? document = context.Data.GetDocument(section, key);
        if (document?.InternalData is null || document.Key != key || document.Section != section)
            throw new McpException("not_found", "Unknown resource. Use resource_list to check spelling and case.");
        return document;
    }

    private static object describe(McpContext context, JsonObject args)
    {
        string section = args["section"]!.GetValue<string>();
        string? key = args["key"]?.GetValue<string>();
        string? type = key is null ? null : section == "GameVariables"
            ? requireVariable(context, key).Type.ToString()
            : JsonScalar.String(requireDocument(context, section, key).InternalData!["type"]);
        return McpAuthoring.DescribeResource(context.Data, section, key, type);
    }

    private static object read(McpContext context, JsonObject args)
    {
        string section = args["section"]!.GetValue<string>();
        string key = args["key"]!.GetValue<string>();
        if (section == "GameVariables")
        {
            GameVariableDefinition item = requireVariable(context, key);
            return new { section, key, value = new { type = item.Type.ToString(), item.InitialValue, item.Remark } };
        }
        EditorDocument document = requireDocument(context, section, key);
        JsonObject value = document.Data!;
        BlueprintContent.Remove(section, value);
        return new { section, key, path = context.Relative(document.Path), value, document.IsModified, document.CanUndo, document.CanRedo };
    }

    private static object assets(McpContext context, JsonObject args)
    {
        string directory = args["directory"]?.GetValue<string>() ?? "Assets";
        if (directory != "Assets" && !directory.StartsWith("Assets/", StringComparison.Ordinal)
            || !directory.Split('/').All(McpFiles.ValidSegment)
            || !EditorPathSandbox.TryResolve(context.Data.ProjectPath, directory, out string path, allowMissing: true)
            || !context.Data.AssetPaths.DirectoryExists(path)
            || !EditorPathSandbox.TryResolve(context.Data.ProjectPath, context.Data.AssetPaths.ResolveReadPath(path), out _))
            throw new McpException("invalid_path", "Expected an Assets directory without links.");
        ProjectAssetPathEntry[] entries = context.Data.AssetPaths.EnumerateEntries(path)
            .Where(item => matches(Path.GetFileName(item.Path), args)).OrderBy(item => item.Path, StringComparer.Ordinal).ToArray();
        return new { total = entries.Length, items = entries.Skip(skip(args)).Take(take(args)).Select(item =>
            new { path = context.Relative(item.Path), item.IsDirectory, item.Length }).ToArray() };
    }

    private static object api(McpContext context, JsonObject args)
    {
        string? key = args["blueprint"]?.GetValue<string>();
        BlueprintGraphContext? graph = key is null ? null : new BlueprintGraphContext(
            context.Data.ReadReferenceBlueprint(key) ?? throw new McpException("not_found", "Unknown Blueprint."), key);
        using IDisposable read = context.Session.Metadata.BeginRead();
        string definitions = BlueprintAssistantWorkspace.QueryApiCatalog(context.Session.Metadata, context.Session.BlueprintClasses,
            graph, args["query"]?.GetValue<string>(), take(args));
        return new
        {
            types = context.Session.Metadata.EnumerateTypes().Where(item => matches(item.Type.QualifiedName, args))
                .Take(take(args)).Select(item => new { name = item.Type.QualifiedName, item.Attrs,
                    bases = item.Bases.Select(parent => parent.QualifiedName), item.MemberNames }).ToArray(),
            nodes = JsonNode.Parse(definitions)
        };
    }

    private static object source(McpContext context, JsonObject args)
    {
        ProjectSourceReader reader = new(context.Data.ProjectPath);
        if (args["path"] is JsonNode path)
            return new { text = reader.ReadProjectFile(path.GetValue<string>(), args["startLine"]?.GetValue<int>() ?? 1, take(args)) };
        if (args["query"] is not JsonNode query)
            throw new McpException("invalid_arguments", "Supply query or path.");
        return new { matches = reader.SearchProject(query.GetValue<string>(), take(args)) };
    }

    private static async Task<object> docsAsync(McpContext context, JsonObject args, CancellationToken token)
    {
        BlueprintAssistantDocumentationService docs = new();
        BlueprintAssistantToolResult result = args["key"] is JsonNode key
            ? await docs.ReadAsync(key.GetValue<string>(), args["startLine"]?.GetValue<int>() ?? 1, take(args), token)
            : await docs.SearchAsync(args["query"]?.GetValue<string>() ?? "", take(args), token);
        if (!result.Success)
            throw new McpException("documentation_error", result.Error);
        return new { version = EditorVersionService.DocumentationVersion, content = result.Content };
    }
}
