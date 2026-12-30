using Ludork.Models;
using System;
using System.ComponentModel;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

public sealed class ProjectStateWorker : IDisposable
{
    private static readonly FileFingerprintCache toolFiles = new(StringComparer.Ordinal);
    private static readonly JsonSerializerOptions snapshotOptions = new()
    {
        PropertyNamingPolicy = JsonNamingPolicy.CamelCase,
        RespectRequiredConstructorParameters = true,
        RespectNullableAnnotations = true,
    };
    private readonly string projectPath;
    private readonly SemaphoreSlim requestLock = new(1, 1);
    private readonly CancellationTokenSource lifetime = new();
    private Process? process;
    private Task<string>? errorOutput;
    private string? toolPath;
    private string? toolIdentity;
    private PreviewRuntimeSnapshot? preview;
    private PreviewRuntimeSnapshot? xcodePreview;
    private long requestId;
    private volatile bool disposed;

    public ProjectStateWorker(string projectPath)
    {
        this.projectPath = Path.GetFullPath(projectPath);
        _ = warmUpAsync();
    }

    internal sealed record PreviewResult(PreviewRuntimeSnapshot? Snapshot, bool Building = false, string? Error = null);

    internal Task<PreviewResult> ReadPreviewAsync(CancellationToken cancellationToken, bool xcodeProject = false)
    {
        bool useXcodePreview = xcodeProject && OperatingSystem.IsWindows();
        return executeAsync(RuntimeConstants.WorkerPreview, cancellationToken, null,
            (result, _) => readPreview(result, useXcodePreview), useXcodePreview);
    }

    private PreviewResult readPreview(JsonElement result, bool xcodeProject)
    {
        PreviewRuntimeSnapshot? current = xcodeProject ? xcodePreview : preview;
        PreviewResult next = result.GetProperty("status").GetString() switch
        {
            RuntimeConstants.WorkerReady => new(result.GetProperty("snapshot").Deserialize<PreviewRuntimeSnapshot>(snapshotOptions)
                ?? throw new InvalidDataException("Project state checker returned an empty preview snapshot.")),
            RuntimeConstants.WorkerUnchanged => new(current ?? throw new InvalidDataException(
                "Project state checker reported an unchanged preview without a current snapshot.")),
            RuntimeConstants.WorkerBuilding => new(null, Building: true),
            RuntimeConstants.WorkerMissing => new(null),
            RuntimeConstants.WorkerInvalid => new(null, Error: result.GetProperty("detail").GetString()
                ?? throw new InvalidDataException("Project state checker returned an empty preview error.")),
            _ => throw new InvalidDataException("Project state checker returned an invalid preview status."),
        };
        if (xcodeProject)
            xcodePreview = next.Snapshot;
        else
            preview = next.Snapshot;
        return next;
    }

    public Task<(JsonElement Result, string ToolIdentity)> ExecuteAsync(
        string operation, CancellationToken cancellationToken, string? configuration = null)
        => executeAsync(operation, cancellationToken, configuration, static (result, identity) => (result.Clone(), identity));

    private async Task<T> executeAsync<T>(string operation, CancellationToken cancellationToken,
        string? configuration, Func<JsonElement, string, T> readResult, bool xcodeProject = false)
    {
        ObjectDisposedException.ThrowIf(disposed, this);
        using CancellationTokenSource cancellation = CancellationTokenSource.CreateLinkedTokenSource(cancellationToken, lifetime.Token);
        await requestLock.WaitAsync(cancellation.Token).ConfigureAwait(false);
        try
        {
            string path = EditorRuntimePaths.FindToolchainExecutable()
                ?? throw new IOException("Toolchain was not found in the editor installation.");
            string identity = await hashToolAsync(path, cancellation.Token).ConfigureAwait(false);
            if (process is null || process.HasExited || toolPath != path || toolIdentity != identity)
            {
                resetProcess();
                startProcess(path, identity, cancellation.Token);
            }
            Process active = process!;
            using CancellationTokenRegistration registration = cancellation.Token.Register(() => ToolProcessRunner.TryKillProcessTree(active));
            long id = ++requestId;
            string request = JsonSerializer.Serialize(new { version = RuntimeConstants.WorkerVersion, id, operation, configuration, xcodeProject });
            await active.StandardInput.WriteLineAsync(request.AsMemory(), cancellation.Token).ConfigureAwait(false);
            await active.StandardInput.FlushAsync(cancellation.Token).ConfigureAwait(false);
            string? line = await active.StandardOutput.ReadLineAsync(cancellation.Token).ConfigureAwait(false);
            if (line is null)
            {
                string detail = errorOutput is not null && (active.HasExited || errorOutput.IsCompletedSuccessfully)
                    ? (await errorOutput.WaitAsync(cancellation.Token).ConfigureAwait(false)).Trim()
                    : string.Empty;
                throw new IOException(("Project state checker exited without a response. " + detail).TrimEnd());
            }
            using JsonDocument document = JsonDocument.Parse(line);
            JsonElement response = document.RootElement;
            if (response.ValueKind != JsonValueKind.Object || !response.TryGetProperty("id", out JsonElement responseId)
                || responseId.ValueKind != JsonValueKind.Number || !responseId.TryGetInt64(out long received) || received != id)
                throw new InvalidDataException("Project state checker returned an invalid response ID.");
            if (response.TryGetProperty("error", out JsonElement error))
                throw new InvalidDataException(error.GetString());
            JsonElement result = response.GetProperty("result");
            validateResult(operation, result);
            if (await hashToolAsync(path, cancellation.Token).ConfigureAwait(false) != identity)
                throw new IOException("Toolchain changed during the check. Try the operation again.");
            cancellation.Token.ThrowIfCancellationRequested();
            return readResult(result, identity);
        }
        catch (OperationCanceledException)
        {
            resetProcess();
            throw;
        }
        catch (Exception exception) when (exception is Win32Exception or IOException or UnauthorizedAccessException
            or InvalidDataException or JsonException or InvalidOperationException or FormatException
            or System.Collections.Generic.KeyNotFoundException)
        {
            resetProcess();
            cancellation.Token.ThrowIfCancellationRequested();
            EditorLog.Warning("StateWorker", $"Project state check failed ({operation}) for {projectPath}: {exception.Message}");
            throw new ProjectStateCheckException($"Project state check failed ({operation}): {exception.Message}", exception);
        }
        finally
        {
            requestLock.Release();
        }
    }

    private static void validateResult(string operation, JsonElement result)
    {
        if (result.ValueKind != JsonValueKind.Object)
            throw new InvalidDataException("Project state checker returned an invalid result.");
        if (operation == RuntimeConstants.WorkerNativeCheck)
        {
            result.GetProperty("current").GetBoolean();
            if (result.GetProperty("detail").ValueKind != JsonValueKind.String)
                throw new InvalidDataException("Project state checker returned an invalid native build detail.");
        }
        else if (operation == RuntimeConstants.WorkerUiManifest)
        {
            foreach (JsonProperty input in result.GetProperty("inputs").EnumerateObject())
            {
                if (input.Value.ValueKind != JsonValueKind.String)
                    throw new InvalidDataException("Project state checker returned an invalid input fingerprint.");
            }
            foreach (JsonElement output in result.GetProperty("outputPaths").EnumerateArray())
            {
                if (output.ValueKind != JsonValueKind.String)
                    throw new InvalidDataException("Project state checker returned an invalid output path.");
            }
        }
    }

    private async Task warmUpAsync()
    {
        try
        {
            await ExecuteAsync(RuntimeConstants.WorkerReady, lifetime.Token).ConfigureAwait(false);
        }
        catch (Exception exception) when (exception is OperationCanceledException or ProjectStateCheckException or ObjectDisposedException)
        {
        }
    }

    private void startProcess(string path, string identity, CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        ProcessStartInfo startInfo = ToolchainProcess.CreateStartInfo(
            path, ToolchainTool.Build, ["project-state-worker", projectPath], projectPath);
        startInfo.RedirectStandardInput = true;
        startInfo.StandardInputEncoding = new UTF8Encoding(false);
        startInfo.Environment[ProjectToolConstants.ProcessorCountEnvironment] =
            EditorValidationBatch.FileWorkers.ToString(CultureInfo.InvariantCulture);
        process = new Process { StartInfo = startInfo };
        process.Start();
        EditorLog.Debug("StateWorker", $"Started project state worker (pid={process.Id}, project={projectPath}).");
        errorOutput = process.StandardError.ReadToEndAsync();
        toolPath = path;
        toolIdentity = identity;
    }

    private static Task<string> hashToolAsync(string path, CancellationToken cancellationToken)
    {
        return Task.Run(() =>
        {
            string root = Path.GetDirectoryName(path)!;
            string[] files = Directory.GetFiles(root, "*", SearchOption.AllDirectories)
                .OrderBy(file => Path.GetRelativePath(root, file).Replace(Path.DirectorySeparatorChar, '/'), StringComparer.Ordinal)
                .ToArray();
            byte[][] hashes = EditorValidationBatch.RunFiles<string, byte[], byte[]>(files, static () => new byte[65536],
                (buffer, file) => toolFiles.Read(file, buffer, cancellationToken, FileShare.Read | FileShare.Delete),
                cancellationToken: cancellationToken);
            using IncrementalHash digest = IncrementalHash.CreateHash(HashAlgorithmName.SHA256);
            for (int index = 0; index < files.Length; index++)
            {
                cancellationToken.ThrowIfCancellationRequested();
                string relative = Path.GetRelativePath(root, files[index]).Replace(Path.DirectorySeparatorChar, '/');
                digest.AppendData(Encoding.UTF8.GetBytes(relative + "\0"));
                digest.AppendData(hashes[index]);
            }
            toolFiles.RetainPaths(files);
            return Convert.ToHexStringLower(digest.GetHashAndReset());
        }, cancellationToken);
    }

    private void resetProcess()
    {
        if (process is not null)
        {
            ToolProcessRunner.TryKillProcessTree(process);
            process.Dispose();
        }
        process = null;
        preview = null;
        xcodePreview = null;
        errorOutput = null;
        toolPath = null;
        toolIdentity = null;
    }

    public void Dispose()
    {
        if (disposed)
            return;
        disposed = true;
        lifetime.Cancel();
        _ = disposeProcessAsync();
    }

    private async Task disposeProcessAsync()
    {
        await requestLock.WaitAsync().ConfigureAwait(false);
        try
        {
            resetProcess();
        }
        finally
        {
            requestLock.Release();
        }
    }
}
