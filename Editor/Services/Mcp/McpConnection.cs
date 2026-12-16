using System;
using System.Diagnostics;
using System.IO;
using System.IO.Pipes;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services.Mcp;

internal sealed class McpConnection(McpOptions options) : IDisposable
{
    private readonly SemaphoreSlim serial = new(1);
    private NamedPipeClientStream? pipe;

    internal async Task<JsonObject> InvokeAsync(string tool, JsonObject arguments, CancellationToken token)
    {
        await serial.WaitAsync(token);
        try
        {
            if (pipe is null)
            {
                using EditorLaunchService identity = new();
                pipe = new NamedPipeClientStream(".", identity.McpPipeName, PipeDirection.InOut,
                    PipeOptions.CurrentUserOnly | PipeOptions.Asynchronous);
                try
                {
                    await pipe.ConnectAsync(300, token);
                }
                catch (TimeoutException)
                {
                    startDesktop();
                    await pipe.ConnectAsync(30000, token);
                }
                await McpPipe.WriteAsync(pipe, JsonSerializer.SerializeToNode(options)!.AsObject(), token);
            }
            await McpPipe.WriteAsync(pipe, new JsonObject { ["tool"] = tool, ["args"] = arguments }, token);
            return await McpPipe.ReadAsync(pipe, token);
        }
        catch (Exception error) when (error is IOException or OperationCanceledException or TimeoutException
            or InvalidDataException or UnauthorizedAccessException or System.ComponentModel.Win32Exception)
        {
            pipe?.Dispose();
            pipe = null;
            if (token.IsCancellationRequested)
                throw;
            throw new McpException("connection_lost", "Check the editor and inspect current state before retrying. " + error.Message);
        }
        finally
        {
            serial.Release();
        }
    }

    private static void startDesktop()
    {
        ProcessStartInfo start = new(EditorRuntimePaths.EditorExecutable)
        {
            UseShellExecute = false,
            WorkingDirectory = EditorRuntimePaths.IsWindowsPackage ? EditorRuntimePaths.ContentRoot : EditorRuntimePaths.DevelopmentRoot,
            RedirectStandardInput = true,
            RedirectStandardOutput = true,
            RedirectStandardError = true
        };
        Process process = Process.Start(start) ?? throw new IOException("Could not launch Ludork.");
        process.StandardInput.Close();
        process.BeginOutputReadLine();
        process.BeginErrorReadLine();
        process.Exited += (_, _) => process.Dispose();
        process.EnableRaisingEvents = true;
    }

    public void Dispose()
    {
        pipe?.Dispose();
        serial.Dispose();
    }
}
