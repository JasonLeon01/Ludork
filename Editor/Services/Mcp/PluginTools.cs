using Avalonia.Threading;
using Ludork.Plugin.Abstractions;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Text.RegularExpressions;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services.Mcp;

internal static class PluginTools
{
    internal static IReadOnlyList<McpTool> Create(string id, string pluginDirectory,
        IReadOnlyList<PluginToolset> sets, IEnumerable<McpTool> existing)
    {
        if (sets.Count == 0)
            return [];
        HashSet<string> names = existing.Select(tool => tool.FullName).ToHashSet(StringComparer.Ordinal);
        List<McpTool> tools = [];
        string prefix = "plugin_" + Regex.Replace(id.ToLowerInvariant(), "[^a-z0-9_]", "_") + "_";
        foreach (PluginToolset set in sets)
        {
            validateName(set.Name);
            foreach (PluginToolDefinition definition in set.Tools)
            {
                validateName(definition.Name);
                ArgumentException.ThrowIfNullOrWhiteSpace(definition.Description);
                ArgumentNullException.ThrowIfNull(definition.Handler);
                string name = prefix + set.Name + "_" + definition.Name;
                JsonObject schema = definition.InputSchema.DeepClone().AsObject();
                McpSchema.CheckPluginInput(schema);
                McpAccess access = definition.Access switch
                {
                    PluginToolAccess.Read => McpAccess.Read,
                    PluginToolAccess.Edit => McpAccess.Edit,
                    PluginToolAccess.Run => McpAccess.Run,
                    PluginToolAccess.Delete => McpAccess.Delete,
                    _ => throw new ArgumentException("Invalid plug-in tool access.")
                };
                if (access == McpAccess.Delete)
                {
                    add(new McpTool(name + "_preview", "Preview deletion and get a single-use confirmation. " + definition.Description,
                        access, schema.DeepClone().AsObject(), (context, args, token) =>
                            executeAsync(context, id, name, pluginDirectory, definition, args, token), PluginId: id, Preview: true));
                    schema["properties"]!["confirmation"] = McpSchema.String("Confirmation from ludork_" + name + "_preview.");
                    schema["required"]!.AsArray().Add("confirmation");
                    add(new McpTool(name, definition.Description + " Deletes immediately. Preview first with ludork_" + name + "_preview.",
                        access, schema, (context, args, token) => McpFiles.DeleteAsync(context, args, token, name), PluginId: id));
                }
                else
                {
                    add(new McpTool(name, definition.Description, access, schema, (context, args, token) =>
                        executeAsync(context, id, name, pluginDirectory, definition, args, token),
                        access == McpAccess.Run ? ToolExecution.StartTask : ToolExecution.Standard, id));
                }
            }
        }
        return tools;

        void add(McpTool tool)
        {
            if (!names.Add(tool.FullName))
                throw new InvalidOperationException($"Duplicate plug-in tool: {tool.FullName}");
            tools.Add(tool);
        }
    }

    private static void validateName(string name)
    {
        if (!Regex.IsMatch(name, @"\A[a-z][a-z0-9_]*\z"))
            throw new ArgumentException($"Invalid tool or toolset name: {name}");
    }

    private static async Task<object> executeAsync(McpContext context, string id, string name, string pluginDirectory,
        PluginToolDefinition definition, JsonObject args, CancellationToken token)
    {
        JsonObject input = args.DeepClone().AsObject();
        input.Remove("revision");
        if (definition.Access == PluginToolAccess.Run)
            return context.Tasks.StartPlugin(id, "ludork_" + name, cancellation =>
                callAsync(context, pluginDirectory, definition, input, cancellation));
        if (definition.Access == PluginToolAccess.Delete)
            context.PendingFileDeletion = null;
        string revision = context.Revision;
        JsonNode? result = await callAsync(context, pluginDirectory, definition, input, token);
        context.CheckOpen();
        if (definition.Access == PluginToolAccess.Read)
        {
            if (revision != context.Revision)
                throw new McpException("revision_conflict", "Project changed during the plug-in read. Inspect the current working copy.");
            return result!;
        }
        await context.CheckCurrentAsync(args["revision"]!.GetValue<string>(), token);
        if (definition.Access == PluginToolAccess.Delete)
        {
            if (result is not JsonValue value || !value.TryGetValue(out string? path))
                throw new McpException("invalid_arguments", "Deletion preview must return a project-relative file path.");
            return await McpFiles.PreviewDeletionAsync(context, args, token, name, path);
        }

        if (result is not JsonObject edit || edit["arguments"] is not JsonObject fields
            || edit["operation"]?.GetValue<string>() is not string operation
            || operation is not ("resource_edit" or "resource_create" or "resource_batch" or "map_paint" or "map_layers"
                or "map_actors" or "map_replace_region" or "world_place"))
            throw new McpException("invalid_arguments", "Expected a supported resource or map edit.");
        JsonObject changes = fields.DeepClone().AsObject();
        changes["revision"] = args["revision"]!.DeepClone();
        McpTool target = McpRegistry.BuiltIn.Resolve(context.Options.Allows, "ludork_" + operation, changes);
        return await target.Execute(context, changes, token);
    }

    private static async Task<JsonNode?> callAsync(McpContext context, string pluginDirectory,
        PluginToolDefinition definition, JsonObject input, CancellationToken token)
    {
        using CancellationTokenSource lifetime = CancellationTokenSource.CreateLinkedTokenSource(token);
        CancellationToken active = lifetime.Token;
        async Task<JsonObject> readAsync(string section, string key, CancellationToken cancellation)
        {
            return await Dispatcher.UIThread.InvokeAsync(async () =>
            {
                active.ThrowIfCancellationRequested();
                cancellation.ThrowIfCancellationRequested();
                context.CheckOpen();
                JsonObject args = new() { ["section"] = section, ["key"] = key };
                McpTool read = McpRegistry.BuiltIn.Resolve(context.Options.Allows, "ludork_resource_read", args);
                object data = await read.Execute(context, args, active);
                return JsonSerializer.SerializeToNode(data, McpRegistry.Json)!.AsObject();
            });
        }

        void log(string line)
        {
            if (definition.Access == PluginToolAccess.Run && !active.IsCancellationRequested)
                context.Tasks.WriteLine(line);
        }

        try
        {
            PluginToolContext plugin = await Dispatcher.UIThread.InvokeAsync(() =>
            {
                active.ThrowIfCancellationRequested();
                context.CheckOpen();
                return new PluginToolContext(readAsync, log)
                {
                    Revision = context.Revision,
                    MapEditorHost = new McpMapEditorHost(context, pluginDirectory, definition.Access, active),
                };
            });
            JsonNode? result = await definition.Handler(plugin, input, active);
            active.ThrowIfCancellationRequested();
            return result?.DeepClone();
        }
        catch (Exception) when (!token.IsCancellationRequested)
        {
            throw new McpException("plugin_failed", "The plug-in tool failed.");
        }
        finally
        {
            lifetime.Cancel();
        }
    }
}
