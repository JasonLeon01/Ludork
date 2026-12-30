using Ludork.Models;
using Ludork.Plugin.Abstractions;
using Microsoft.Win32.SafeHandles;
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.IO.MemoryMappedFiles;
using System.Linq;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

public enum PreviewHostConnectionState
{
    Unavailable,
    Starting,
    Ready,
    Faulted,
}

public sealed record PreviewFramePixels(int Width, int Height, int Stride, byte[] Pixels);

public sealed class PreviewHostConnection : IDisposable, IAsyncDisposable
{
    public const int ProtocolVersion = RuntimeConstants.PreviewVersion;
    internal const string FramePixelFormat = "Bgra8888Premultiplied";

    private sealed class RequestLengthException()
        : IOException($"PreviewHost requests must contain between 1 byte and {RuntimeConstants.PreviewMessageBytes / (1024 * 1024)} MiB.")
    {
    }

    private static readonly JsonFrameProtocol protocol = new(
        RuntimeConstants.PreviewMessageBytes,
        "PreviewHost returned an invalid message length.",
        "PreviewHost returned invalid JSON.",
        static () => new RequestLengthException(),
        "PreviewHost closed the protocol stream.");

    private readonly string projectPath;
    private readonly PreviewRuntimeService runtime;
    private readonly PreviewAssetProjection? assetProjection;
    private readonly SemaphoreSlim startLock = new(1, 1);
    private readonly SemaphoreSlim stopLock = new(1, 1);
    private PreviewRuntimeSnapshot? activeSnapshot;
    private long activeResourceRevision;
    private long connectionGeneration;
    private readonly SemaphoreSlim protocolLock = new(1, 1);
    private readonly object processSync = new();
    private readonly TaskCompletionSource shutdownCompletion = new(TaskCreationOptions.RunContinuationsAsynchronously);
    private readonly object sharedMemorySync = new();
    private readonly HashSet<string> sharedMemoryFiles = new(FileSystemPaths.PlatformComparer);
    private readonly Dictionary<string, (MemoryMappedFile Mapping, MemoryMappedViewAccessor View, long Capacity)> sharedMemoryMappings = new(FileSystemPaths.PlatformComparer);
    private readonly Queue<string> sharedMemoryMappingOrder = new();
    private readonly ConditionalWeakTable<JsonObject, PreviewFramePixels> framePixels = new();
    private Process? process;
    private Stream? input;
    private Stream? output;
    private string? lastStandardError;
    private volatile bool disposed;

    public PreviewHostConnection(PreviewRuntimeService runtime)
    {
        this.runtime = runtime;
        assetProjection = runtime.CreateAssetProjection();
        projectPath = runtime.ProjectPath;
        StatusMessage = runtime.StatusMessage;
        runtime.RegisterConnection(this);
        runtime.Changed += onRuntimeChanged;
        runtime.ResourcesInvalidated += onRuntimeChanged;
    }

    public event EventHandler? StateChanged;

    public PreviewHostConnectionState State { get; private set; } = PreviewHostConnectionState.Unavailable;
    public string StatusMessage { get; private set; } = string.Empty;
    public bool IsReady => State == PreviewHostConnectionState.Ready
        && matchesCurrentSnapshot();
    public IReadOnlySet<string> Capabilities { get; private set; } = new HashSet<string>(StringComparer.Ordinal);
    internal Task Shutdown => shutdownCompletion.Task;
    internal long ConnectionGeneration => Interlocked.Read(ref connectionGeneration);

    public async Task<bool> StartAsync(CancellationToken cancellationToken = default)
    {
        await startLock.WaitAsync(cancellationToken).ConfigureAwait(false);
        try
        {
            return await startAsync(cancellationToken).ConfigureAwait(false);
        }
        finally
        {
            startLock.Release();
        }
    }

    private async Task<bool> startAsync(CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        if (disposed || runtime.IsSuspended)
            return false;
        await runtime.RefreshAsync(cancellationToken).ConfigureAwait(false);
        if (disposed)
            return false;
        lock (processSync)
        {
            if (process is { HasExited: false } && input is not null && output is not null && IsReady)
                return true;
        }
        PreviewRuntimeSnapshot? snapshot = runtime.Current;
        if (snapshot is null || !runtime.IsReady)
        {
            await stopConnectedProcessAsync(cancellationToken).ConfigureAwait(false);
            setState(PreviewHostConnectionState.Unavailable, runtime.StatusMessage);
            return false;
        }
        await stopConnectedProcessAsync(cancellationToken).ConfigureAwait(false);
        if (disposed || !runtime.IsReady
            || snapshot.BuildId != runtime.Current?.BuildId
            || snapshot.RegistryHash != runtime.Current?.RegistryHash
            || snapshot.HostPath != runtime.Current?.HostPath)
            return false;
        cancellationToken.ThrowIfCancellationRequested();
        activeSnapshot = snapshot;
        activeResourceRevision = runtime.ResourceRevision;
        setState(PreviewHostConnectionState.Starting, string.Empty);
        lastStandardError = null;
        ProcessStartInfo startInfo = new()
        {
            FileName = snapshot.HostPath,
            Arguments = "--stdio",
            WorkingDirectory = projectPath,
            UseShellExecute = false,
            CreateNoWindow = true,
            RedirectStandardInput = true,
            RedirectStandardOutput = true,
            RedirectStandardError = true,
        };
        try
        {
            lock (processSync)
            {
                if (disposed || !matchesCurrentSnapshot())
                    return false;
                process = Process.Start(startInfo);
                if (process is null)
                {
                    EditorLog.Error("PreviewHost", $"PreviewHost could not be started: {snapshot.HostPath}");
                    setState(PreviewHostConnectionState.Unavailable, "PreviewHost could not be started.");
                    return false;
                }
                EditorLog.Info("PreviewHost", $"Started PreviewHost (pid={process.Id}, buildId={snapshot.BuildId}, project={projectPath}).");
                process.EnableRaisingEvents = true;
                process.Exited += onProcessExited;
                process.ErrorDataReceived += onErrorDataReceived;
                process.BeginErrorReadLine();
                input = process.StandardInput.BaseStream;
                output = process.StandardOutput.BaseStream;
            }
        }
        catch (Win32Exception exception)
        {
            EditorLog.Error("PreviewHost", $"Failed to start PreviewHost ({snapshot.HostPath}): {exception.Message}", exception);
            setState(PreviewHostConnectionState.Unavailable, exception.Message);
            return false;
        }
        catch (InvalidOperationException exception)
        {
            EditorLog.Error("PreviewHost", $"Failed to start PreviewHost ({snapshot.HostPath}): {exception.Message}", exception);
            setState(PreviewHostConnectionState.Unavailable, exception.Message);
            return false;
        }
        JsonObject request = new()
        {
            ["type"] = RuntimeConstants.PreviewHandshake,
            ["protocolVersion"] = ProtocolVersion,
            ["adapterFingerprint"] = snapshot.AdapterFingerprint,
            ["registryHash"] = snapshot.RegistryHash,
            ["projectPath"] = projectPath,
        };
        try
        {
            JsonObject response = await ExchangeAsync(request, cancellationToken).ConfigureAwait(false);
            if (JsonScalar.String(response["type"]) != RuntimeConstants.PreviewHandshake
                || response["accepted"]?.GetValue<bool>() != true
                || response["protocolVersion"]?.GetValue<int>() != ProtocolVersion
                || JsonScalar.String(response["adapterFingerprint"]) != snapshot.AdapterFingerprint
                || JsonScalar.String(response["registryHash"]) != snapshot.RegistryHash)
            {
                string message = JsonScalar.String(response, "message", "PreviewHost protocol is incompatible.");
                EditorLog.Error("PreviewHost", $"PreviewHost handshake rejected for {projectPath}: {message}");
                await stopProcessAsync().ConfigureAwait(false);
                setState(
                    PreviewHostConnectionState.Faulted,
                    message);
                return false;
            }
            Capabilities = response["capabilities"] is JsonArray capabilityData
                ? capabilityData.OfType<JsonValue>()
                    .Select(value => value.TryGetValue(out string? text) ? text : null)
                    .Where(value => !string.IsNullOrWhiteSpace(value))
                    .Select(value => value!)
                    .ToHashSet(StringComparer.Ordinal)
                : new HashSet<string>(StringComparer.Ordinal);
            if (!Capabilities.Contains("persistentFrames"))
            {
                EditorLog.Error("PreviewHost", $"PreviewHost missing required persistentFrames capability for {projectPath}.");
                await stopProcessAsync().ConfigureAwait(false);
                Capabilities = new HashSet<string>(StringComparer.Ordinal);
                setState(PreviewHostConnectionState.Faulted, LocaleService.Get("UI_PREVIEW_SNAPSHOT_INVALID"));
                return false;
            }
        }
        catch (OperationCanceledException) when (cancellationToken.IsCancellationRequested)
        {
            await stopProcessAsync().ConfigureAwait(false);
            setState(PreviewHostConnectionState.Unavailable, string.Empty);
            throw;
        }
        catch (Exception exception) when (IsProtocolException(exception))
        {
            EditorLog.Error("PreviewHost", $"PreviewHost handshake protocol error for {projectPath}: {exception.Message}", exception);
            await stopProcessAsync().ConfigureAwait(false);
            setState(exception is RequestLengthException
                ? PreviewHostConnectionState.Unavailable
                : PreviewHostConnectionState.Faulted, exception.Message);
            return false;
        }
        if (!runtime.IsReady || snapshot.BuildId != runtime.Current?.BuildId
            || snapshot.RegistryHash != runtime.Current?.RegistryHash
            || snapshot.HostPath != runtime.Current?.HostPath)
        {
            await stopConnectedProcessAsync(cancellationToken).ConfigureAwait(false);
            setState(PreviewHostConnectionState.Unavailable, runtime.StatusMessage);
            return false;
        }
        Interlocked.Increment(ref connectionGeneration);
        EditorLog.Info("PreviewHost", $"PreviewHost ready for {projectPath} (capabilities={string.Join(",", Capabilities.OrderBy(value => value, StringComparer.Ordinal))}).");
        setState(PreviewHostConnectionState.Ready, runtime.StatusMessage);
        return !disposed && IsReady;
    }

    public async Task<JsonObject> ExchangeAsync(
        JsonObject request,
        CancellationToken cancellationToken = default)
    {
        await protocolLock.WaitAsync(cancellationToken).ConfigureAwait(false);
        try
        {
            Stream currentInput;
            Stream currentOutput;
            lock (processSync)
            {
                currentInput = input ?? throw new IOException("PreviewHost is not connected.");
                currentOutput = output ?? throw new IOException("PreviewHost is not connected.");
            }
            long exchangeStarted = Stopwatch.GetTimestamp();
            byte[] payload = Encoding.UTF8.GetBytes((assetProjection?.Project(request) ?? request).ToJsonString());
            double serializeMilliseconds = Stopwatch.GetElapsedTime(exchangeStarted).TotalMilliseconds;
            await protocol.WriteAsync(currentInput, payload, cancellationToken).ConfigureAwait(false);
            await currentInput.FlushAsync(cancellationToken).ConfigureAwait(false);

            JsonObject response = await protocol.ReadAsync(currentOutput, cancellationToken).ConfigureAwait(false);
            response["previewSerializeMs"] = serializeMilliseconds;
            response["previewExchangeMs"] = Stopwatch.GetElapsedTime(exchangeStarted).TotalMilliseconds;
            double pixelReadMilliseconds = await Task.Run(() =>
            {
                long started = Stopwatch.GetTimestamp();
                captureFramePixels(response);
                return Stopwatch.GetElapsedTime(started).TotalMilliseconds;
            }, cancellationToken).ConfigureAwait(false);
            response["previewPixelReadMs"] = pixelReadMilliseconds;
            return response;
        }
        catch (Exception exception) when (exception is not RequestLengthException && IsProtocolException(exception))
        {
            EditorLog.Error("PreviewHost", $"PreviewHost protocol fault for {projectPath}: {exception.Message}", exception);
            setState(PreviewHostConnectionState.Faulted, exception.Message);
            throw;
        }
        finally
        {
            protocolLock.Release();
        }
    }

    public PreviewFramePixels ReadFramePixels(JsonObject response, JsonObject? expectedSize = null,
        int maxDimension = int.MaxValue, bool requirePacked = true)
    {
        if (!framePixels.TryGetValue(response, out PreviewFramePixels? frame))
            throw new InvalidDataException("PreviewHost returned missing or truncated frame pixels.");
        if (frame.Width > maxDimension || frame.Height > maxDimension
            || requirePacked && (response["stride"] is null || frame.Stride != frame.Width * 4)
            || expectedSize is not null && (frame.Width != JsonScalar.Int32(expectedSize, "width")
                || frame.Height != JsonScalar.Int32(expectedSize, "height")))
            throw new InvalidDataException($"Invalid {JsonScalar.String(response, "type", "preview")} frame layout: {frame.Width}x{frame.Height}, stride {frame.Stride}.");
        return frame;
    }

    private void captureFramePixels(JsonObject response)
    {
        if (response.ContainsKey("sharedMemory") || response.ContainsKey("pixels"))
            captureFrame(response);
        if (response["pages"] is JsonArray pages)
        {
            foreach (JsonObject page in pages.OfType<JsonObject>())
                captureFrame(page);
        }
    }

    private void captureFrame(JsonObject response)
    {
        int width = JsonScalar.Int32(response, "width");
        int height = JsonScalar.Int32(response, "height");
        if (width <= 0 || height <= 0 || width > int.MaxValue / 4)
            throw new InvalidDataException("PreviewHost returned invalid frame dimensions.");
        int minimumStride = width * 4;
        int stride = response["stride"] is null ? minimumStride : JsonScalar.Int32(response, "stride");
        if (stride < minimumStride || stride > Array.MaxLength / height)
            throw new InvalidDataException("PreviewHost returned an invalid frame stride or byte count.");
        byte[] pixels = readPixels(response, stride * height);
        framePixels.Add(response, new PreviewFramePixels(width, height, stride, pixels));
    }

    private byte[] readPixels(JsonObject response, int byteLength)
    {
        string base64 = JsonScalar.String(response, "pixels", "");
        if (base64.Length != 0)
        {
            byte[] pixels = Convert.FromBase64String(base64);
            if (pixels.Length != byteLength)
                throw new InvalidDataException("PreviewHost returned a truncated frame.");
            return pixels;
        }
        if (response["sharedMemory"] is not JsonObject sharedMemory)
            throw new InvalidDataException("PreviewHost did not return frame pixels.");
        string filePath = JsonScalar.String(sharedMemory, "filePath", "");
        long offset = sharedMemory["offset"]?.GetValue<long>() ?? 0;
        if (offset < 0 || byteLength < 0)
            throw new InvalidDataException("PreviewHost returned invalid shared memory bounds.");
        if (filePath.Length != 0)
        {
            string fullPath = validateSharedMemoryPath(filePath);
            lock (sharedMemorySync)
            {
                ObjectDisposedException.ThrowIf(disposed, this);
                if (!sharedMemoryMappings.TryGetValue(fullPath, out (MemoryMappedFile Mapping, MemoryMappedViewAccessor View, long Capacity) mapped))
                {
                    FileStream stream = new(fullPath, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
                    using (stream)
                    {
                        if (offset > stream.Length || byteLength > stream.Length - offset)
                            throw new InvalidDataException("PreviewHost returned truncated shared memory.");
                        MemoryMappedFile mapping = MemoryMappedFile.CreateFromFile(
                            stream, null, 0, MemoryMappedFileAccess.Read, HandleInheritability.None, true);
                        try
                        {
                            mapped = (mapping, mapping.CreateViewAccessor(0, 0, MemoryMappedFileAccess.Read), stream.Length);
                        }
                        catch
                        {
                            mapping.Dispose();
                            throw;
                        }
                    }
                    sharedMemoryMappings.Add(fullPath, mapped);
                    sharedMemoryMappingOrder.Enqueue(fullPath);
                    while (sharedMemoryMappingOrder.Count > 2)
                    {
                        string retiredPath = sharedMemoryMappingOrder.Dequeue();
                        (MemoryMappedFile Mapping, MemoryMappedViewAccessor View, long Capacity) retired = sharedMemoryMappings[retiredPath];
                        retired.View.Dispose();
                        retired.Mapping.Dispose();
                        sharedMemoryMappings.Remove(retiredPath);
                    }
                }
                if (offset > mapped.Capacity || byteLength > mapped.Capacity - offset)
                    throw new InvalidDataException("PreviewHost returned truncated shared memory.");
                byte[] fileBackedResult = copyPixels(mapped.View, offset, byteLength);
                sharedMemoryFiles.Add(fullPath);
                return fileBackedResult;
            }
        }
        string name = JsonScalar.String(sharedMemory, "name", "");
        if (name.Length == 0)
            throw new InvalidDataException("PreviewHost returned an invalid shared memory name.");
        if (!OperatingSystem.IsWindows())
            throw new InvalidDataException("PreviewHost must return file-backed shared memory on this platform.");
        using MemoryMappedFile file = MemoryMappedFile.OpenExisting(name, MemoryMappedFileRights.Read);
        using MemoryMappedViewAccessor view = file.CreateViewAccessor(offset, byteLength, MemoryMappedFileAccess.Read);
        return copyPixels(view, 0, byteLength);
    }

    private static byte[] copyPixels(MemoryMappedViewAccessor view, long offset, int byteLength)
    {
        byte[] pixels = GC.AllocateUninitializedArray<byte>(byteLength);
        SafeMemoryMappedViewHandle handle = view.SafeMemoryMappedViewHandle;
        bool referenceAdded = false;
        try
        {
            handle.DangerousAddRef(ref referenceAdded);
            nint address = checked(handle.DangerousGetHandle() + (nint)(view.PointerOffset + offset));
            Marshal.Copy(address, pixels, 0, byteLength);
        }
        finally
        {
            if (referenceAdded)
                handle.DangerousRelease();
        }
        return pixels;
    }

    public void Dispose()
    {
        Stream? currentInput;
        Process? currentProcess;
        lock (processSync)
        {
            if (disposed)
                return;
            disposed = true;
            currentInput = input;
            currentProcess = process;
            input = null;
            output = null;
            process = null;
            activeSnapshot = null;
        }
        runtime.Changed -= onRuntimeChanged;
        runtime.ResourcesInvalidated -= onRuntimeChanged;
        currentInput?.Dispose();
        if (currentProcess is not null)
        {
            currentProcess.Exited -= onProcessExited;
            currentProcess.ErrorDataReceived -= onErrorDataReceived;
            if (!currentProcess.HasExited)
                currentProcess.Kill(true);
            currentProcess.WaitForExit();
            currentProcess.Dispose();
        }
        cleanupSharedMemoryFiles();
        Capabilities = new HashSet<string>(StringComparer.Ordinal);
        setState(PreviewHostConnectionState.Unavailable, string.Empty);
        _ = finishDisposalAsync();
    }

    public ValueTask DisposeAsync()
    {
        Dispose();
        return new ValueTask(Shutdown);
    }

    private async Task finishDisposalAsync()
    {
        await startLock.WaitAsync().ConfigureAwait(false);
        startLock.Release();
        await stopLock.WaitAsync().ConfigureAwait(false);
        stopLock.Release();
        runtime.UnregisterConnection(this);
        shutdownCompletion.TrySetResult();
    }

    public static bool IsProtocolException(Exception exception)
    {
        return exception is IOException
            or InvalidDataException
            or JsonException
            or FormatException
            or OverflowException
            or ObjectDisposedException
            or EndOfStreamException;
    }

    private async Task stopProcessAsync()
    {
        await stopLock.WaitAsync().ConfigureAwait(false);
        try
        {
            await stopOwnedProcessAsync().ConfigureAwait(false);
        }
        finally
        {
            stopLock.Release();
        }
    }

    private async Task stopOwnedProcessAsync()
    {
        Stream? currentInput;
        Stream? currentOutput;
        Process? currentProcess;
        lock (processSync)
        {
            currentInput = input;
            currentOutput = output;
            currentProcess = process;
            input = null;
            output = null;
            process = null;
            activeSnapshot = null;
        }
        if (currentProcess is not null)
        {
            currentProcess.Exited -= onProcessExited;
            currentProcess.ErrorDataReceived -= onErrorDataReceived;
            try
            {
                if (!currentProcess.HasExited)
                    currentProcess.Kill(true);
                await currentProcess.WaitForExitAsync().ConfigureAwait(false);
            }
            catch
            {
                lock (processSync)
                {
                    if (process is null && !disposed)
                    {
                        process = currentProcess;
                        input = currentInput;
                        output = currentOutput;
                    }
                }
                throw;
            }
            currentProcess.Dispose();
        }
        if (currentInput is not null)
            await currentInput.DisposeAsync().ConfigureAwait(false);
        cleanupSharedMemoryFiles();
    }

    private void onProcessExited(object? sender, EventArgs args)
    {
        int? exitCode = null;
        if (sender is Process exitedProcess)
        {
            try
            {
                exitCode = exitedProcess.ExitCode;
            }
            catch (InvalidOperationException)
            {
            }
        }
        string message = string.IsNullOrWhiteSpace(lastStandardError)
            ? "PreviewHost exited."
            : lastStandardError;
        EditorLog.Error("PreviewHost", $"PreviewHost exited unexpectedly for {projectPath} (exitCode={(exitCode?.ToString() ?? "unknown")}): {message}");
        setState(PreviewHostConnectionState.Faulted, message);
        cleanupSharedMemoryFiles();
    }

    private void onErrorDataReceived(object sender, DataReceivedEventArgs args)
    {
        if (!string.IsNullOrWhiteSpace(args.Data))
        {
            lastStandardError = args.Data;
            EditorLog.Warning("PreviewHost", $"[stderr] {args.Data}");
        }
    }

    private void setState(PreviewHostConnectionState state, string message)
    {
        if (disposed && state != PreviewHostConnectionState.Unavailable)
            return;
        State = state;
        StatusMessage = message;
        StateChanged?.Invoke(this, EventArgs.Empty);
    }

    private void onRuntimeChanged(object? sender, EventArgs args)
    {
        bool sameSnapshot = matchesCurrentSnapshot();
        setState(sameSnapshot && State is PreviewHostConnectionState.Ready or PreviewHostConnectionState.Starting
            ? State : PreviewHostConnectionState.Unavailable, runtime.StatusMessage);
        if (!sameSnapshot)
            _ = stopForSnapshotChangeAsync();
    }

    private bool matchesCurrentSnapshot() => runtime.IsReady
        && activeResourceRevision == runtime.ResourceRevision
        && activeSnapshot is not null
        && activeSnapshot.BuildId == runtime.Current?.BuildId
        && activeSnapshot.RegistryHash == runtime.Current?.RegistryHash
        && activeSnapshot.HostPath == runtime.Current?.HostPath;

    private async Task stopForSnapshotChangeAsync()
    {
        Task stopping = stopProcessAsync();
        await startLock.WaitAsync().ConfigureAwait(false);
        try
        {
            await stopping.ConfigureAwait(false);
            if (disposed || matchesCurrentSnapshot())
                return;
            await stopConnectedProcessAsync(CancellationToken.None).ConfigureAwait(false);
            Capabilities = new HashSet<string>(StringComparer.Ordinal);
            setState(PreviewHostConnectionState.Unavailable, runtime.StatusMessage);
        }
        finally
        {
            startLock.Release();
        }
    }

    internal Task SuspendAsync() => stopForSnapshotChangeAsync();

    private async Task stopConnectedProcessAsync(CancellationToken cancellationToken)
    {
        await protocolLock.WaitAsync(cancellationToken).ConfigureAwait(false);
        try
        {
            await stopProcessAsync().ConfigureAwait(false);
        }
        finally
        {
            protocolLock.Release();
        }
    }

    private static string validateSharedMemoryPath(string value)
    {
        string path = Path.GetFullPath(value);
        string? directory = Path.GetDirectoryName(path);
        string temporary = Path.GetFullPath(Path.GetTempPath()).TrimEnd(Path.DirectorySeparatorChar);
        string name = Path.GetFileName(path);
        if (!string.Equals(directory?.TrimEnd(Path.DirectorySeparatorChar), temporary, FileSystemPaths.PlatformComparison)
            || !name.StartsWith("LudorkPreview-", StringComparison.Ordinal)
            || !name.EndsWith(".bin", StringComparison.Ordinal))
        {
            throw new InvalidDataException("PreviewHost returned an invalid shared memory path.");
        }
        return path;
    }

    private void cleanupSharedMemoryFiles()
    {
        string[] paths;
        lock (sharedMemorySync)
        {
            foreach ((MemoryMappedFile mapping, MemoryMappedViewAccessor view, long _) in sharedMemoryMappings.Values)
            {
                view.Dispose();
                mapping.Dispose();
            }
            sharedMemoryMappings.Clear();
            sharedMemoryMappingOrder.Clear();
            paths = sharedMemoryFiles.ToArray();
            sharedMemoryFiles.Clear();
        }
        foreach (string path in paths)
        {
            try
            {
                File.Delete(path);
            }
            catch (IOException)
            {
            }
            catch (UnauthorizedAccessException)
            {
            }
        }
    }
}
