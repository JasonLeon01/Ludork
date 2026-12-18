using System;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services.Mcp;

internal enum McpAccess
{
    Read,
    Edit,
    Run,
    Delete
}

internal enum ToolExecution
{
    Standard,
    Observe,
    Exclusive,
    StartTask,
    Local
}

internal sealed record McpTool(string Name, string Description, McpAccess Access, JsonObject Schema,
    Func<McpContext, JsonObject, CancellationToken, Task<object>> Execute,
    ToolExecution Execution = ToolExecution.Standard, string? PluginId = null, bool OpenWorld = false, bool Preview = false)
    : ToolDefinition(Name, Description, Access, prepareSchema(Access, Schema), Execution, PluginId, OpenWorld, Preview)
{
    private static JsonObject prepareSchema(McpAccess access, JsonObject schema)
    {
        if (access is McpAccess.Edit or McpAccess.Delete)
        {
            schema["properties"]!.AsObject().Add("revision", McpSchema.String(
                "Current project revision returned by Ludork. For save, first call ludork_project_changes."));
            schema["required"]!.AsArray().Add("revision");
        }
        return schema;
    }
}

internal sealed class McpException(string code, string message) : Exception(message)
{
    public string Code { get; } = code;
}
