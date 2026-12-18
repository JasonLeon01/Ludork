using System.Text.Json.Nodes;

namespace Ludork.Services.Mcp;

internal record ToolDefinition(string Name, string Description, McpAccess Access, JsonObject Schema,
    ToolExecution Execution, string? PluginId, bool OpenWorld, bool Preview)
{
    internal bool Writes => Access is McpAccess.Edit or McpAccess.Delete;
    internal string FullName => "ludork_" + Name;
}
