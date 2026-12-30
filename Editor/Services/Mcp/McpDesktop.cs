using Avalonia.Threading;
using System;
using System.IO;
using System.IO.Pipes;
using System.Linq;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services.Mcp;

internal static class McpDesktop
{
    internal static void Listen(App app, string pipeName, CancellationToken stopping)
        => _ = Task.Run(() => listenAsync(app, pipeName, stopping), stopping);

    private static async Task listenAsync(App app, string pipeName, CancellationToken stopping)
    {
        while (!stopping.IsCancellationRequested)
        {
            NamedPipeServerStream? pipe = null;
            try
            {
                pipe = new NamedPipeServerStream(pipeName, PipeDirection.InOut, NamedPipeServerStream.MaxAllowedServerInstances,
                    PipeTransmissionMode.Byte, PipeOptions.CurrentUserOnly | PipeOptions.Asynchronous);
                await pipe.WaitForConnectionAsync(stopping);
                _ = serveAsync(app, pipe, stopping);
                pipe = null;
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException)
            {
                EditorLog.Warning("Mcp", "MCP pipe listener error.", error);
                await Task.Delay(500, stopping);
            }
            finally
            {
                pipe?.Dispose();
            }
        }
    }

    private static async Task serveAsync(App app, NamedPipeServerStream pipe, CancellationToken stopping)
    {
        await using (pipe)
        {
            try
            {
                McpOptions options = (await McpPipe.ReadAsync(pipe, stopping)).Deserialize<McpOptions>()
                    ?? throw new InvalidDataException("Missing project connection settings.");
                options.Validate();
                EditorLog.Info("Mcp", $"MCP client connected for project: {options.Project}");
                McpContext? context = null;
                async Task<JsonObject> dispatchAsync(McpTool tool, JsonObject arguments, CancellationToken token)
                {
                    Task<JsonObject> call = await Dispatcher.UIThread.InvokeAsync(async () =>
                    {
                        if (context is null)
                        {
                            Views.MainWindow window = await app.ConnectProjectAsync(options, token);
                            ToolsetRegistry<McpTool> registry = new(McpRegistry.BuiltIn.Tools, app.Plugins?.GetTools(window.ProjectPath) ?? []);
                            ToolDefinition[] plugins = registry.ListVisible(options.Allows).Where(item => item.PluginId is not null).ToArray<ToolDefinition>();
                            if (plugins.Length != 0)
                            {
                                JsonObject snapshot = new() { ["pluginTools"] = JsonSerializer.SerializeToNode(plugins) };
                                await McpPipe.WriteAsync(pipe, snapshot, token);
                            }
                            context = new McpContext(window, options) { Registry = registry };
                        }
                        return await context.InvokeAsync(tool, arguments, token);
                    }, DispatcherPriority.Normal, token);
                    return await call;
                }

                Task<JsonObject>? nextRequest = null;
                while (!stopping.IsCancellationRequested)
                {
                    JsonObject request = await (nextRequest ?? McpPipe.ReadAsync(pipe, stopping));
                    nextRequest = null;
                    JsonObject response;
                    try
                    {
                        JsonObject arguments = request["args"]!.AsObject();
                        string name = request["tool"]!.GetValue<string>();
                        McpTool tool = (context?.Registry ?? McpRegistry.BuiltIn).Resolve(options.Allows, name, arguments);
                        using CancellationTokenSource? operation = tool.Name is "live_component_read" or "live_component_edit"
                            or "performance_scan" or "performance_attach"
                            ? CancellationTokenSource.CreateLinkedTokenSource(stopping) : null;
                        Task<JsonObject> call = dispatchAsync(tool, arguments, operation?.Token ?? stopping);
                        if (operation is not null && !call.IsCompleted)
                        {
                            nextRequest = McpPipe.ReadAsync(pipe, stopping);
                            if (await Task.WhenAny(call, nextRequest) == nextRequest && !nextRequest.IsCompletedSuccessfully)
                                operation.Cancel();
                        }
                        response = await call;
                    }
                    catch (Exception error) when (!stopping.IsCancellationRequested)
                    {
                        response = McpRegistry.Failure(error);
                    }
                    if (nextRequest is { IsCompleted: true, IsCompletedSuccessfully: false })
                        await nextRequest;
                    try
                    {
                        await McpPipe.WriteAsync(pipe, response, stopping);
                    }
                    catch (McpException error)
                    {
                        if (context is not null)
                            context.ReviewedRevision = null;
                        await McpPipe.WriteAsync(pipe, McpRegistry.Failure(error), stopping);
                    }
                }
            }
            catch (Exception error) when (error is IOException or InvalidDataException or JsonException
                or UnauthorizedAccessException or ArgumentException or OperationCanceledException)
            {
                if (error is not OperationCanceledException)
                    EditorLog.Warning("Mcp", "MCP pipe connection closed with error: " + error.Message);
            }
        }
    }
}
