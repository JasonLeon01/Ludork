using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Services.Mcp;

internal sealed class ToolsetRegistry<TTool> where TTool : ToolDefinition
{
    private readonly Dictionary<string, TTool> tools = new(StringComparer.Ordinal);

    internal ToolsetRegistry(params IEnumerable<TTool>[] toolsets)
    {
        foreach (IEnumerable<TTool> toolset in toolsets)
            foreach (TTool tool in toolset)
                tools.Add(tool.FullName, tool);
    }

    internal IEnumerable<TTool> Tools => tools.Values;

    internal IEnumerable<TTool> ListVisible(Func<ToolDefinition, bool> allows) => Tools.Where(tool => allows(tool));

    internal TTool Resolve(Func<ToolDefinition, bool> allows, string name, JsonObject arguments)
    {
        if (!tools.TryGetValue(name, out TTool? tool))
            throw new McpException("unknown_tool", "Unknown Ludork tool.");
        if (!allows(tool))
            throw new McpException("permission_denied", "This connection does not grant access to the tool.");
        McpSchema.Validate(tool.Schema, arguments, "arguments");
        return tool;
    }
}
