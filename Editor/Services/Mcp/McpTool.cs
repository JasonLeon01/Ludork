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

internal sealed record McpTool(string Name, string Description, McpAccess Access, JsonObject Schema,
    Func<McpContext, JsonObject, CancellationToken, Task<object>> Execute)
{
    internal bool Writes => Access is McpAccess.Edit or McpAccess.Delete;
    internal string FullName => "ludork_" + Name;
}

internal sealed class McpException(string code, string message) : Exception(message)
{
    public string Code { get; } = code;
}
