using System;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.Runtime.ExceptionServices;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

internal static class ToolProcessRunner
{
    public static Task<ToolProcessResult> CaptureAsync(
        ProcessStartInfo startInfo, CancellationToken cancellationToken, TimeSpan? timeout = null)
    {
        return executeAsync(startInfo, null, null, null, cancellationToken, timeout, null, null);
    }

    public static Task<ToolProcessResult> StreamAsync(
        ProcessStartInfo startInfo,
        Func<StreamWriter, CancellationToken, Task>? writeInput,
        Action<string> writeOutput,
        Action<string> writeError,
        CancellationToken cancellationToken,
        Action<Process>? started = null,
        Action<Process>? finished = null)
    {
        return executeAsync(startInfo, writeInput, writeOutput, writeError, cancellationToken, null, started, finished);
    }

    private static async Task<ToolProcessResult> executeAsync(
        ProcessStartInfo startInfo,
        Func<StreamWriter, CancellationToken, Task>? writeInput,
        Action<string>? writeOutput,
        Action<string>? writeError,
        CancellationToken cancellationToken,
        TimeSpan? timeout,
        Action<Process>? started,
        Action<Process>? finished)
    {
        cancellationToken.ThrowIfCancellationRequested();
        using CancellationTokenSource cancellation = CancellationTokenSource.CreateLinkedTokenSource(cancellationToken);
        if (timeout is not null)
            cancellation.CancelAfter(timeout.Value);
        using Process process = new() { StartInfo = startInfo };
        if (!process.Start())
            throw new InvalidOperationException("The tool process could not start: " + startInfo.FileName);
        Task<string> output = readAsync(process, process.StandardOutput, writeOutput);
        Task<string> error = readAsync(process, process.StandardError, writeError);
        Task input = Task.CompletedTask;
        Exception? failure = null;
        using CancellationTokenRegistration registration = cancellation.Token.Register(() => TryKillProcessTree(process));
        try
        {
            started?.Invoke(process);
            if (startInfo.RedirectStandardInput)
                input = writeAsync(process, writeInput, cancellation.Token);
            await Task.WhenAll(process.WaitForExitAsync(), output, error, input).ConfigureAwait(false);
        }
        catch (Exception exception)
        {
            failure = exception;
        }
        finally
        {
            TryKillProcessTree(process);
            await process.WaitForExitAsync(CancellationToken.None).ConfigureAwait(false);
            try
            {
                await Task.WhenAll(output, error, input).ConfigureAwait(false);
            }
            catch (Exception exception)
            {
                failure ??= exception;
            }
            finished?.Invoke(process);
        }
        cancellationToken.ThrowIfCancellationRequested();
        if (cancellation.IsCancellationRequested)
            throw new TimeoutException("The tool process exceeded its time limit.", failure);
        if (failure is not null)
            ExceptionDispatchInfo.Capture(failure).Throw();
        return new(process.ExitCode, output.Result, error.Result);
    }

    private static async Task<string> readAsync(Process process, StreamReader reader, Action<string>? writeOutput)
    {
        try
        {
            if (writeOutput is null)
                return await reader.ReadToEndAsync().ConfigureAwait(false);
            while (await reader.ReadLineAsync().ConfigureAwait(false) is string line)
                writeOutput(line);
            return string.Empty;
        }
        catch
        {
            TryKillProcessTree(process);
            throw;
        }
    }

    private static async Task writeAsync(
        Process process, Func<StreamWriter, CancellationToken, Task>? writeInput, CancellationToken cancellationToken)
    {
        try
        {
            process.StandardInput.NewLine = "\n";
            if (writeInput is not null)
                await writeInput(process.StandardInput, cancellationToken).ConfigureAwait(false);
            await process.StandardInput.FlushAsync(cancellationToken).ConfigureAwait(false);
            process.StandardInput.Close();
        }
        catch
        {
            TryKillProcessTree(process);
            throw;
        }
    }

    internal static string? FindOnPath(string fileName, string? searchPath = null)
    {
        string path = searchPath ?? Environment.GetEnvironmentVariable("PATH") ?? string.Empty;
        foreach (string entry in path.Split(Path.PathSeparator, StringSplitOptions.RemoveEmptyEntries))
        {
            string directory = OperatingSystem.IsWindows() ? entry.Trim() : entry;
            if (directory.Length >= 2 && directory[0] == '"' && directory[^1] == '"')
                directory = directory[1..^1];
            if (!Path.IsPathFullyQualified(directory))
                continue;
            FileInfo candidate = new(Path.Combine(directory, fileName));
            if (!candidate.Exists)
                continue;
            if (!OperatingSystem.IsWindows())
            {
                const UnixFileMode execute = UnixFileMode.UserExecute | UnixFileMode.GroupExecute | UnixFileMode.OtherExecute;
                UnixFileMode mode = candidate.UnixFileMode;
                if (mode == (UnixFileMode)(-1) || (mode & execute) == 0)
                    continue;
            }
            return candidate.FullName;
        }
        return null;
    }

    internal static void TryKillProcessTree(Process process)
    {
        try
        {
            if (!process.HasExited)
                process.Kill(true);
        }
        catch (Exception exception) when (exception is Win32Exception or InvalidOperationException
            or AggregateException or NotSupportedException)
        {
        }
    }
}
