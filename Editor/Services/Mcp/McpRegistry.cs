using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Threading.Tasks;

namespace Ludork.Services.Mcp;

internal static class McpRegistry
{
    internal static readonly JsonSerializerOptions Json = new() { PropertyNamingPolicy = JsonNamingPolicy.CamelCase };
    internal static readonly IReadOnlyDictionary<string, McpTool> Tools = build();

    private static Dictionary<string, McpTool> build()
    {
        McpTool capabilities = new("capabilities", "Discover the Ludork version, project, permissions, supported sections and available tools. Does not start the desktop.",
            McpAccess.Read, McpSchema.Object(), (context, _, _) => Task.FromResult<object>(Describe(context.Options)));
        Dictionary<string, McpTool> tools = new(StringComparer.Ordinal);
        foreach (McpTool tool in McpProjects.Tools().Concat(McpResources.Tools()).Concat(McpAuthoring.Tools())
            .Concat(McpFiles.Tools()).Concat(McpTasks.Tools()).Append(capabilities))
        {
            if (tool.Writes)
            {
                tool.Schema["properties"]!["revision"] = McpSchema.String(
                    "Current project revision returned by Ludork. For save, first call ludork_project_changes.");
                tool.Schema["required"]!.AsArray().Add("revision");
            }
            tools.Add(tool.FullName, tool);
        }
        return tools;
    }

    internal static JsonObject Describe(McpOptions options) => JsonSerializer.SerializeToNode(new
    {
        version = EditorVersionService.FullVersion, project = options.Project, permissions = options.Allow.Prepend("read"),
        importRoots = options.ImportRoots, sections = McpAuthoring.Sections,
        operations = McpTasks.Operations,
        tools = Tools.Values.Where(tool => options.Allows(tool.Access))
            .ToDictionary(tool => tool.FullName, tool => tool.Access.ToString().ToLowerInvariant())
    }, Json)!.AsObject();

    internal static McpTool Resolve(McpOptions options, string name, JsonObject arguments)
    {
        if (!Tools.TryGetValue(name, out McpTool? tool))
            throw new McpException("unknown_tool", "Unknown Ludork tool.");
        if (!options.Allows(tool.Access))
            throw new McpException("permission_denied", $"This connection does not grant {tool.Access}.");
        McpSchema.Validate(tool.Schema, arguments, "arguments");
        return tool;
    }

    internal static JsonObject Failure(Exception error)
    {
        string code = error switch
        {
            McpException mcp => mcp.Code,
            UnauthorizedAccessException => "permission_denied",
            OperationCanceledException => "cancelled",
            IOException => "io_error",
            ArgumentException or FormatException or JsonException or InvalidDataException or InvalidCastException
                or OverflowException or KeyNotFoundException => "invalid_arguments",
            _ => "operation_failed"
        };
        return new JsonObject { ["error"] = code, ["message"] = error.Message };
    }
}
