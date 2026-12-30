using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

internal sealed class LocalServerSession(Action<string> writeOutput) : IAsyncDisposable
{
    private readonly Process process = new();
    private readonly TaskCompletionSource ready = new(TaskCreationOptions.RunContinuationsAsynchronously);
    private Task? exited;
    private readonly Queue<string> startupErrors = new();

    public async Task StartAsync(string projectPath, CancellationToken cancellationToken)
    {
        ProcessStartInfo info = await ServerNodeService.CreateStartInfoAsync(projectPath, cancellationToken);
        info.ArgumentList.Add("local");
        info.ArgumentList.Add(Path.GetFileName(projectPath));
        process.StartInfo = info;
        process.OutputDataReceived += (_, args) =>
        {
            if (args.Data == "LUDORK_SERVER_READY")
                ready.TrySetResult();
            else if (args.Data is not null)
                writeOutput("[Server] " + args.Data);
        };
        process.ErrorDataReceived += (_, args) =>
        {
            if (!string.IsNullOrWhiteSpace(args.Data))
            {
                if (!ready.Task.IsCompleted)
                {
                    if (startupErrors.Count == 4)
                        startupErrors.Dequeue();
                    startupErrors.Enqueue(args.Data);
                }
                writeOutput("[Server] " + args.Data);
            }
        };
        cancellationToken.ThrowIfCancellationRequested();
        writeOutput($"> {info.WorkingDirectory} (Run Local Server)");
        EditorLog.Info("Server", $"Starting local server for {projectPath} (workingDirectory={info.WorkingDirectory}).");
        if (!process.Start())
            throw new InvalidOperationException(LocaleService.Get("LUDORK_SERVER_START_FAILED"));
        process.BeginOutputReadLine();
        process.BeginErrorReadLine();
        exited = process.WaitForExitAsync();
        await Task.WhenAny(ready.Task, exited).WaitAsync(TimeSpan.FromMinutes(5), cancellationToken);
        cancellationToken.ThrowIfCancellationRequested();
        if (process.HasExited || !ready.Task.IsCompletedSuccessfully)
        {
            await exited;
            string detail = startupErrors.Count == 0
                ? LocaleService.Get("LUDORK_SERVER_START_FAILED")
                : string.Join(Environment.NewLine, startupErrors);
            EditorLog.Error("Server", $"Local server failed to start for {projectPath} (exitCode={(process.HasExited ? process.ExitCode : -1)}): {detail}");
            throw new InvalidOperationException(detail);
        }
        EditorLog.Info("Server", $"Local server ready for {projectPath} (pid={process.Id}).");
    }

    public async ValueTask DisposeAsync()
    {
        using (process)
        {
            if (exited is null || exited.IsCompleted)
                return;
            process.StandardInput.Close();
            try
            {
                await exited.WaitAsync(TimeSpan.FromSeconds(15));
                EditorLog.Info("Server", "Local server stopped cleanly.");
            }
            catch (TimeoutException)
            {
                EditorLog.Warning("Server", "Local server did not exit within 15s; killing process tree.");
                if (!process.HasExited)
                    process.Kill(entireProcessTree: true);
                await exited;
            }
        }
    }
}
