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

    internal static readonly ToolsetRegistry<McpTool> BuiltIn = new(
        McpProjects.Tools(),
        McpResources.Tools(),
        McpAuthoring.Tools(),
        McpFiles.Tools(),
        McpTasks.Tools(),
        McpPerformance.Tools(),
        McpBlueprintDebug.Tools(),
        McpLiveComponents.Tools(),
        [new McpTool("capabilities", "Discover the Ludork version, project, permissions, supported sections and available tools. Does not start the desktop.",
            McpAccess.Read, McpSchema.Object(), (context, _, _) => Task.FromResult<object>(Describe(context.Options, context.Registry)), ToolExecution.Local)]);

    internal static readonly ToolsetRegistry<ToolDefinition> Offline = new(BuiltIn.Tools);

    internal static JsonObject Describe<TTool>(McpOptions options, ToolsetRegistry<TTool> registry)
        where TTool : ToolDefinition => JsonSerializer.SerializeToNode(new
    {
        version = EditorVersionService.FullVersion, project = options.Project, permissions = options.Allow.Prepend("read"),
        importRoots = options.ImportRoots, allowedPlugins = options.AllowedPlugins, sections = McpAuthoring.Sections,
        operations = McpTasks.Operations,
        tools = registry.ListVisible(options.Allows)
            .ToDictionary(tool => tool.FullName, tool => tool.Access.ToString().ToLowerInvariant())
    }, Json)!.AsObject();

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
