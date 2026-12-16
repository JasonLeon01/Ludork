using ModelContextProtocol.Protocol;
using ModelContextProtocol.Server;
using System;
using System.IO;
using System.Linq;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services.Mcp;

internal static class McpHost
{
    internal static async Task<int> RunAsync(string[] args)
    {
        try
        {
            McpOptions options = McpOptions.Parse(args);
            using McpConnection connection = new(options);
            McpServerOptions serverOptions = new()
            {
                ServerInfo = new Implementation { Name = "Ludork", Version = EditorVersionService.FullVersion },
                Handlers = new McpServerHandlers
                {
                    ListToolsHandler = (_, _) => ValueTask.FromResult(new ListToolsResult
                    {
                        Tools = McpRegistry.Tools.Values.Where(tool => options.Allows(tool.Access))
                            .Select(tool => new Tool
                            {
                                Name = tool.FullName,
                                Description = tool.Description,
                                InputSchema = JsonSerializer.SerializeToElement(tool.Schema),
                                Annotations = new ToolAnnotations
                                {
                                    ReadOnlyHint = tool.Access == McpAccess.Read,
                                    DestructiveHint = tool.Access == McpAccess.Delete,
                                    OpenWorldHint = tool.Access == McpAccess.Run || tool.Name == "docs_search"
                                }
                            }).ToList()
                    }),
                    CallToolHandler = async (request, token) =>
                    {
                        JsonObject result;
                        try
                        {
                            string name = request.Params?.Name ?? string.Empty;
                            JsonObject arguments = JsonSerializer.SerializeToNode(request.Params?.Arguments)?.AsObject() ?? [];
                            McpTool tool = McpRegistry.Resolve(options, name, arguments);
                            result = tool.Name == "capabilities" ? McpRegistry.Describe(options)
                                : await connection.InvokeAsync(name, arguments, token);
                        }
                        catch (Exception error) when (!token.IsCancellationRequested)
                        {
                            result = McpRegistry.Failure(error);
                        }
                        return new CallToolResult
                        {
                            IsError = result["error"] is not null,
                            StructuredContent = JsonSerializer.SerializeToElement(result),
                            Content = [new TextContentBlock { Text = result.ToJsonString() }]
                        };
                    }
                }
            };
            await using McpServer server = McpServer.Create(new StdioServerTransport(serverOptions), serverOptions);
            await server.RunAsync();
            return 0;
        }
        catch (Exception error) when (error is ArgumentException or IOException or UnauthorizedAccessException
            or InvalidOperationException or JsonException)
        {
            Console.Error.WriteLine(error.Message);
            return 1;
        }
    }
}
