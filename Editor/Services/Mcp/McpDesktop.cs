using Avalonia.Threading;
using System;
using System.Diagnostics;
using System.IO;
using System.IO.Pipes;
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
                Trace.WriteLine(error);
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
                McpContext? context = null;
                while (!stopping.IsCancellationRequested)
                {
                    JsonObject request = await McpPipe.ReadAsync(pipe, stopping);
                    JsonObject response;
                    try
                    {
                        JsonObject arguments = request["args"]!.AsObject();
                        McpTool tool = McpRegistry.Resolve(options, request["tool"]!.GetValue<string>(), arguments);
                        Task<JsonObject> call = await Dispatcher.UIThread.InvokeAsync(async () =>
                        {
                            context ??= new McpContext(await app.ConnectProjectAsync(options, stopping), options);
                            return await context.InvokeAsync(tool, arguments, stopping);
                        }, DispatcherPriority.Normal, stopping);
                        response = await call;
                    }
                    catch (Exception error) when (!stopping.IsCancellationRequested)
                    {
                        response = McpRegistry.Failure(error);
                    }
                    try
                    {
                        await McpPipe.WriteAsync(pipe, response, stopping);
                    }
                    catch (McpException error)
                    {
                        await McpPipe.WriteAsync(pipe, McpRegistry.Failure(error), stopping);
                    }
                }
            }
            catch (Exception error) when (error is IOException or InvalidDataException or JsonException
                or UnauthorizedAccessException or ArgumentException or OperationCanceledException)
            {
                Trace.WriteLine(error.Message);
            }
        }
    }
}
