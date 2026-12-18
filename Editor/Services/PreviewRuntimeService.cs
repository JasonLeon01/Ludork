using Avalonia.Threading;
using Ludork.Models;
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

public sealed class PreviewRuntimeService : IDisposable, IAsyncDisposable
{
    private const string RegistryFileName = "UiPreview.registry.json";
    private readonly DispatcherTimer timer;
    private readonly ProjectAssetPaths? assetPaths;
    private readonly SemaphoreSlim refreshLock = new(1, 1);
    private readonly SemaphoreSlim suspensionLock = new(1, 1);
    private readonly object connectionSync = new();
    private readonly HashSet<PreviewHostConnection> connections = [];
    private Task connectionShutdown = Task.CompletedTask;
    private SnapshotReadResult? published;
    private string? recoveryAttemptStamp;
    private string? recoveryError;
    private bool sourceUnavailable = true;
    private volatile bool disposed;
    private int suspensionCount;
    private long resourceRevision;

    public PreviewRuntimeService(string projectPath, ProjectDataStore? gameData = null)
    {
        ProjectPath = Path.GetFullPath(projectPath);
        assetPaths = gameData?.AssetPaths;
        timer = new DispatcherTimer { Interval = TimeSpan.FromSeconds(1) };
        timer.Tick += onTimerTick;
        timer.Start();
        StatusMessage = LocaleService.Get("UI_PREVIEW_COMPILE_REQUIRED");
        _ = RefreshAsync();
    }

    internal PreviewAssetProjection? CreateAssetProjection() => assetPaths is null ? null : new PreviewAssetProjection(assetPaths);

    public string ProjectPath { get; }
    public PreviewRuntimeSnapshot? Current => published?.Snapshot;
    public bool IsReady => !disposed && !IsSuspended && Current is not null && !sourceUnavailable;
    internal bool IsSuspended => Volatile.Read(ref suspensionCount) != 0;
    public string StatusMessage { get; private set; } = string.Empty;
    public event EventHandler? Changed;
    public event EventHandler? ResourcesInvalidated;
    internal long ResourceRevision => Interlocked.Read(ref resourceRevision);

    public void InvalidateResources()
    {
        if (disposed)
            return;
        Interlocked.Increment(ref resourceRevision);
        ResourcesInvalidated?.Invoke(this, EventArgs.Empty);
    }

    public async Task RefreshAsync(CancellationToken cancellationToken = default)
    {
        if (disposed || IsSuspended)
            return;
        await refreshLock.WaitAsync(cancellationToken).ConfigureAwait(false);
        try
        {
            if (disposed || IsSuspended)
                return;
            try
            {
                SnapshotReadResult next = await Task.Run(() => ReadWithRecovery(
                    ProjectPath, published, cancellationToken, this), cancellationToken).ConfigureAwait(false);
                applyState(next, next.Building ? LocaleService.Get("UI_PREVIEW_BUILD_REQUIRED")
                    : next.Snapshot is null ? LocaleService.Get("UI_PREVIEW_COMPILE_REQUIRED") : string.Empty);
            }
            catch (Exception exception) when (IsSnapshotException(exception))
            {
                applyState(null, LocaleService.Get("UI_PREVIEW_SNAPSHOT_INVALID") + Environment.NewLine + exception.Message);
            }
        }
        finally
        {
            refreshLock.Release();
        }
    }

    public async Task<IAsyncDisposable> SuspendAsync()
    {
        await suspensionLock.WaitAsync().ConfigureAwait(false);
        try
        {
            ObjectDisposedException.ThrowIf(disposed, this);
            Interlocked.Increment(ref suspensionCount);
            try
            {
                if (suspensionCount == 1)
                {
                    await refreshLock.WaitAsync().ConfigureAwait(false);
                    try
                    {
                        clearSnapshot();
                    }
                    finally
                    {
                        refreshLock.Release();
                    }
                    Changed?.Invoke(this, EventArgs.Empty);
                    PreviewHostConnection[] active;
                    lock (connectionSync)
                        active = connections.ToArray();
                    await Task.WhenAll(active.Select(connection => connection.SuspendAsync())).ConfigureAwait(false);
                }
                return new Suspension(this);
            }
            catch
            {
                Interlocked.Decrement(ref suspensionCount);
                throw;
            }
        }
        finally
        {
            suspensionLock.Release();
        }
    }

    private async ValueTask resumeAsync()
    {
        await suspensionLock.WaitAsync().ConfigureAwait(false);
        try
        {
            if (Interlocked.Decrement(ref suspensionCount) == 0 && !disposed)
                await RefreshAsync().ConfigureAwait(false);
        }
        finally
        {
            suspensionLock.Release();
        }
    }

    private void clearSnapshot()
    {
        published = null;
        recoveryAttemptStamp = null;
        recoveryError = null;
        sourceUnavailable = true;
        StatusMessage = LocaleService.Get("UI_PREVIEW_BUILD_REQUIRED");
        Interlocked.Increment(ref resourceRevision);
    }

    private void applyState(SnapshotReadResult? next, string message)
    {
        if (disposed)
            return;
        PreviewRuntimeSnapshot? previous = Current;
        string previousMessage = StatusMessage;
        bool previouslyUnavailable = sourceUnavailable;
        if (next?.Building == true)
        {
            recoveryAttemptStamp = null;
            recoveryError = null;
        }
        if (next?.Snapshot is not null)
        {
            published = next;
            recoveryAttemptStamp = null;
            recoveryError = null;
        }
        sourceUnavailable = next?.Snapshot is null;
        StatusMessage = message;
        if (previous?.BuildId != Current?.BuildId
            || previous?.RegistryHash != Current?.RegistryHash
            || previous?.HostPath != Current?.HostPath
            || previousMessage != StatusMessage
            || previouslyUnavailable != sourceUnavailable)
        {
            Changed?.Invoke(this, EventArgs.Empty);
        }
    }

    public void Dispose()
    {
        if (disposed)
            return;
        disposed = true;
        timer.Stop();
        timer.Tick -= onTimerTick;
        PreviewHostConnection[] active;
        lock (connectionSync)
            active = connections.ToArray();
        foreach (PreviewHostConnection connection in active)
            connection.Dispose();
        connectionShutdown = Task.WhenAll(active.Select(connection => connection.Shutdown));
    }

    public async ValueTask DisposeAsync()
    {
        Dispose();
        await connectionShutdown.ConfigureAwait(false);
        await refreshLock.WaitAsync().ConfigureAwait(false);
        refreshLock.Release();
    }

    internal void RegisterConnection(PreviewHostConnection connection)
    {
        lock (connectionSync)
        {
            ObjectDisposedException.ThrowIf(disposed, this);
            connections.Add(connection);
        }
    }

    internal void UnregisterConnection(PreviewHostConnection connection)
    {
        lock (connectionSync)
            connections.Remove(connection);
    }

    private async void onTimerTick(object? sender, EventArgs args)
    {
        if (refreshLock.CurrentCount != 0)
            await RefreshAsync();
    }

    internal static SnapshotReadResult ReadWithRecovery(string projectPath, SnapshotReadResult? previous,
        CancellationToken cancellationToken, PreviewRuntimeService? runtime = null)
    {
        cancellationToken.ThrowIfCancellationRequested();
        SnapshotReadResult next;
        try
        {
            next = readPublished(projectPath, previous);
        }
        catch (Exception exception) when (IsSnapshotException(exception))
        {
            if (!recoverStandaloneRegistry(projectPath, runtime, cancellationToken))
                throw;
            return readPublished(projectPath, null);
        }
        return next.MetadataMissing && recoverStandaloneRegistry(projectPath, runtime, cancellationToken)
            ? readPublished(projectPath, null) : next;
    }

    private static SnapshotReadResult readPublished(string projectPath, SnapshotReadResult? previous)
    {
        string metadataRoot = Path.Combine(projectPath, ProjectToolConstants.EditorCacheDirectory);
        if (OperatingSystem.IsWindows())
        {
            string projectFile = Path.Combine(projectPath, "Main.proj");
            if (File.Exists(projectFile))
            {
                using JsonDocument project = JsonDocument.Parse(File.ReadAllText(projectFile));
                if (project.RootElement.TryGetProperty("Cpp", out JsonElement cpp) && cpp.ValueKind == JsonValueKind.True)
                {
                    string ownershipPath = Path.Combine(metadataRoot, "WindowsNativeToolchain.json");
                    requireNotLink(ownershipPath);
                    if (!File.Exists(ownershipPath))
                        return new SnapshotReadResult(null, null, null, Building: true);
                    using JsonDocument ownership = JsonDocument.Parse(File.ReadAllText(ownershipPath));
                    string? selected = ProjectConfigService.ReadCompilerPath(projectPath);
                    if (!ownership.RootElement.TryGetProperty("compiler", out JsonElement compiler)
                        || compiler.ValueKind != JsonValueKind.String
                        || !WindowsCompilerService.SameCompiler(selected, compiler.GetString())
                        || selected is not null && !File.Exists(selected))
                        return new SnapshotReadResult(null, null, null, Building: true);
                }
            }
        }
        string manifestPath = Path.Combine(metadataRoot, "Preview.json");
        string registryPath = Path.Combine(metadataRoot, RegistryFileName);
        requireNotLink(metadataRoot);
        string buildingPath = Path.Combine(metadataRoot, "Preview.building");
        requireNotLink(buildingPath);
        if (Path.Exists(buildingPath))
            return new SnapshotReadResult(null, null, null, Building: true);
        requireNotLink(manifestPath);
        requireNotLink(registryPath);
        if (!File.Exists(manifestPath) || !File.Exists(registryPath))
            return new SnapshotReadResult(null, null, null, MetadataMissing: true);
        using FileStream manifest = openSharedRead(manifestPath);
        using MemoryStream buffer = new();
        manifest.CopyTo(buffer);
        byte[] manifestBytes = buffer.ToArray();
        string nextHash = hash(manifestBytes);
        JsonObject manifestData = readObject(manifestBytes);
        requireFields(manifestData, ["formatVersion", "buildId", "platform", "architecture", "configuration",
            "files", "registryHash", "adapterFingerprint", "runtimeDirectory"]);
        require(manifestData["formatVersion"]?.GetValue<int>() == 1, "Unsupported UI preview manifest version.");
        string root = resolveRuntimeDirectory(projectPath, readString(manifestData, "runtimeDirectory"));
        if (previous?.Snapshot is not null && nextHash == previous.Hash)
        {
            string stamp = createSourceStamp(root, previous.Snapshot.Files, registryPath);
            if (stamp == previous.Stamp)
                return Path.Exists(buildingPath)
                    ? new SnapshotReadResult(null, null, null, Building: true)
                    : previous;
        }
        (PreviewRuntimeSnapshot snapshot, string verifiedStamp) = readSnapshot(root, registryPath, manifestData);
        if (Path.Exists(buildingPath))
            return new SnapshotReadResult(null, null, null, Building: true);
        return new SnapshotReadResult(nextHash, verifiedStamp, snapshot);
    }

    private static (PreviewRuntimeSnapshot Snapshot, string Stamp) readSnapshot(
        string root,
        string registryPath,
        JsonObject manifest)
    {
        string buildId = readHash(manifest, "buildId");
        string registryHash = readHash(manifest, "registryHash");
        string fingerprint = readHash(manifest, "adapterFingerprint");
        string platform = OperatingSystem.IsWindows() ? "win32"
            : OperatingSystem.IsMacOS() ? "darwin" : OperatingSystem.IsLinux() ? "linux" : string.Empty;
        string architecture = RuntimeInformation.ProcessArchitecture switch
        {
            Architecture.X64 => "x64",
            Architecture.Arm64 => "arm64",
            Architecture.X86 => "x86",
            Architecture.Arm => "arm",
            _ => string.Empty,
        };
        require(platform.Length != 0 && readString(manifest, "platform") == platform,
            "UI preview runtime platform does not match this editor.");
        require(architecture.Length != 0 && readString(manifest, "architecture") == architecture,
            "UI preview runtime architecture does not match this editor.");
        require(readString(manifest, "configuration") is "Debug" or "Release", "Invalid UI preview configuration.");
        string hostName = OperatingSystem.IsWindows() ? "PreviewHost.exe" : "PreviewHost";
        IReadOnlyList<string> files = readFiles(manifest);
        require(files.Contains(hostName, StringComparer.Ordinal), "UI preview manifest must list its executable.");
        string verifiedStamp = createSourceStamp(root, files, registryPath);
        require(runtimeDigest(root, files, registryPath) == buildId, "UI preview runtime files do not match the build ID.");
        string hostPath = Path.Combine(root, hostName);
        requireNotLink(hostPath);
        require(File.Exists(hostPath), "The project UI preview executable is missing.");
        requireNotLink(registryPath);
        using FileStream registryStream = openSharedRead(registryPath);
        using MemoryStream registryBuffer = new();
        registryStream.CopyTo(registryBuffer);
        byte[] registryBytes = registryBuffer.ToArray();
        require(hash(registryBytes) == registryHash, "UI registry hash does not match Preview.json.");
        JsonObject registry = readObject(registryBytes);
        requireFields(registry, ["formatVersion", "adapterFingerprint", "controls"]);
        require(registry["formatVersion"]?.GetValue<int>() == 1, "Unsupported UI registry version.");
        require(readHash(registry, "adapterFingerprint") == fingerprint, "UI registry fingerprint does not match Preview.json.");
        JsonArray controls = registry["controls"] as JsonArray
            ?? throw new InvalidDataException("UI registry controls must be an array.");
        List<UiControlDescriptor> descriptors = [];
        HashSet<string> controlIds = new(StringComparer.Ordinal);
        foreach (JsonNode? value in controls)
        {
            JsonObject control = value as JsonObject
                ?? throw new InvalidDataException("UI registry control must be an object.");
            requireFields(control, ["controlId", "source", "adapter", "displayName", "category",
                "childPolicy", "slotType", "textKind", "properties"]);
            string controlId = readString(control, "controlId");
            require(UiControlRegistryService.IsCanonicalControlId(controlId), "Invalid UI control ID.");
            require(controlIds.Add(controlId), "Duplicate UI control: " + controlId);
            require(readString(control, "source") == "system", "Compiled UI controls must have system source.");
            require(readString(control, "adapter") == controlId, "UI control must identify its canonical native adapter.");
            string childPolicy = readString(control, "childPolicy");
            string? slotType = readNullableString(control, "slotType");
            string? textKind = readNullableString(control, "textKind");
            require(childPolicy is "none" or "single" or "multiple", "Invalid UI child policy.");
            require(slotType is null or "canvas" or "list", "Invalid UI slot type.");
            require((childPolicy == "none") == (slotType is null), "Inconsistent UI child policy and slot type.");
            require(textKind is null or "plain" or "rich", "Invalid UI text kind.");
            JsonArray properties = control["properties"] as JsonArray
                ?? throw new InvalidDataException("UI control properties must be an array.");
            List<UiControlPropertyDescriptor> propertyDescriptors = [];
            HashSet<string> propertyIds = new(StringComparer.Ordinal);
            foreach (JsonNode? propertyValue in properties)
            {
                JsonObject property = propertyValue as JsonObject
                    ?? throw new InvalidDataException("UI control property must be an object.");
                requireFields(property, ["id", "displayName", "type", "required", "default", "editorOnly", "adapterProperty"]);
                string id = readString(property, "id");
                require(propertyIds.Add(id), "Duplicate UI property: " + id);
                string type = readString(property, "type");
                bool editorOnly = readBoolean(property, "editorOnly");
                bool adapterProperty = readBoolean(property, "adapterProperty");
                require(!editorOnly || !adapterProperty, "Editor-only UI property cannot belong to the adapter.");
                require(UiAssetValidationService.IsPropertyValueValid(property["default"], type),
                    "Invalid UI property default: " + controlId + "." + id);
                propertyDescriptors.Add(new UiControlPropertyDescriptor(
                    id,
                    readString(property, "displayName"),
                    type,
                    readBoolean(property, "required"),
                    property["default"]?.DeepClone(),
                    editorOnly,
                    adapterProperty));
            }
            require(textKind is null || propertyIds.Contains("textConfig"), "Text control has no textConfig property.");
            descriptors.Add(new UiControlDescriptor(
                controlId, "system", readString(control, "displayName"), readString(control, "category"),
                readString(control, "adapter"), childPolicy, slotType, propertyDescriptors,
                TextKind: textKind));
        }
        require(descriptors.Count != 0, "UI registry has no controls.");
        require(UiControlRegistryService.CreateAdapterFingerprint(descriptors) == fingerprint,
            "UI registry descriptors do not match the adapter fingerprint.");
        require(createSourceStamp(root, files, registryPath) == verifiedStamp, "UI preview files changed during validation.");
        return (new PreviewRuntimeSnapshot(buildId, hostPath, registryHash, fingerprint, descriptors, files), verifiedStamp);
    }

    private static string resolveRuntimeDirectory(string projectPath, string relativePath)
    {
        string[] parts = relativePath.Split('/');
        require(!Path.IsPathRooted(relativePath) && !relativePath.Contains('\\')
            && !string.Equals(parts[0], ProjectToolConstants.EditorCacheDirectory, StringComparison.OrdinalIgnoreCase)
            && parts.All(isSafeFileName), "UI preview runtime directory must be a safe project-relative path.");
        string path = projectPath;
        foreach (string part in parts)
        {
            path = Path.Combine(path, part);
            requireNotLink(path);
        }
        return path;
    }

    private static bool recoverStandaloneRegistry(string projectPath, PreviewRuntimeService? runtime,
        CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        if (runtime?.disposed == true)
            return false;
        string metadataRoot = Path.Combine(projectPath, ProjectToolConstants.EditorCacheDirectory);
        requireNotLink(metadataRoot);
        string buildingPath = Path.Combine(metadataRoot, "Preview.building");
        requireNotLink(buildingPath);
        if (Path.Exists(buildingPath))
            return false;
        string configPath = Path.Combine(projectPath, "Main.proj");
        requireNotLink(configPath);
        if (!File.Exists(configPath))
            return false;
        JsonObject config = readObject(File.ReadAllBytes(configPath));
        if (config["Cpp"] is not JsonValue cppValue || !cppValue.TryGetValue(out bool cpp) || cpp)
            return false;
        string binaryRoot = Path.Combine(projectPath, "Binaries");
        requireNotLink(binaryRoot);
        string? toolPath = EditorRuntimePaths.FindToolchainTool(ToolchainTool.Build);
        string manifestPath = Path.Combine(metadataRoot, "Preview.json");
        string registryPath = Path.Combine(metadataRoot, RegistryFileName);
        requireNotLink(manifestPath);
        requireNotLink(registryPath);
        string createRecoveryStamp()
        {
            List<string> paths = [configPath, manifestPath, registryPath];
            if (toolPath is not null)
                paths.Add(toolPath);
            if (Directory.Exists(binaryRoot))
                paths.AddRange(Directory.EnumerateFiles(binaryRoot));
            string[] sortedPaths = paths.Order(Utf8NameComparer.Instance).ToArray();
            return string.Concat(EditorValidationBatch.RunFiles(sortedPaths, path => fileStamp(path, new FileInfo(path)), cancellationToken));
        }
        if (runtime is not null && runtime.recoveryAttemptStamp == createRecoveryStamp())
        {
            require(runtime.recoveryError is null, runtime.recoveryError ?? string.Empty);
            return false;
        }
        try
        {
            require(toolPath is not null, "Toolchain was not found in the editor installation.");
            if (runtime?.disposed == true || Path.Exists(buildingPath))
                return false;
            ProcessStartInfo startInfo = ToolchainProcess.CreateStartInfo(
                ToolchainTool.Build, ["preview", "ensure", projectPath], projectPath);
            ToolProcessResult result = ToolProcessRunner.CaptureAsync(startInfo, cancellationToken).GetAwaiter().GetResult();
            string outputText = result.StandardOutput.Trim();
            string errorText = result.StandardError.Trim();
            require(result.ExitCode == 0, errorText.Length != 0 ? errorText
                : outputText.Length != 0 ? outputText : "Standalone UI preview recovery failed.");
            require(Path.Exists(buildingPath) || File.Exists(manifestPath) && File.Exists(registryPath),
                "Standalone UI preview recovery did not produce its metadata files.");
            if (runtime is not null)
            {
                runtime.recoveryAttemptStamp = createRecoveryStamp();
                runtime.recoveryError = null;
            }
            return true;
        }
        catch (Exception exception) when (runtime is not null && IsSnapshotException(exception))
        {
            runtime.recoveryAttemptStamp = createRecoveryStamp();
            runtime.recoveryError = exception.Message;
            throw;
        }
    }

    private static JsonObject readObject(byte[] bytes)
    {
        using JsonDocument document = JsonDocument.Parse(new UTF8Encoding(false, true).GetString(bytes));
        validateUniqueFields(document.RootElement);
        return JsonNode.Parse(document.RootElement.GetRawText()) as JsonObject
            ?? throw new InvalidDataException("UI preview metadata must be a JSON object.");
    }

    private static void validateUniqueFields(JsonElement value)
    {
        if (value.ValueKind == JsonValueKind.Object)
        {
            HashSet<string> names = new(StringComparer.Ordinal);
            foreach (JsonProperty property in value.EnumerateObject())
            {
                require(names.Add(property.Name), "Duplicate UI preview JSON field: " + property.Name);
                validateUniqueFields(property.Value);
            }
        }
        else if (value.ValueKind == JsonValueKind.Array)
        {
            foreach (JsonElement item in value.EnumerateArray())
                validateUniqueFields(item);
        }
    }

    private static void requireFields(JsonObject value, string[] fields)
    {
        require(value.Count == fields.Length && fields.All(value.ContainsKey), "Unexpected UI preview metadata fields.");
    }

    private static void requireNotLink(string path)
    {
        require(!EditorPathSandbox.IsLink(path),
            "UI preview metadata and directories must not be links: " + path);
    }

    private static string readString(JsonObject value, string key)
    {
        string? result = value[key]?.GetValue<string>();
        require(!string.IsNullOrWhiteSpace(result) && result == result.Trim() && !result.Contains('\0'),
            "UI preview metadata requires " + key + " without surrounding whitespace or NUL.");
        return result!;
    }

    private static string? readNullableString(JsonObject value, string key)
    {
        require(value.ContainsKey(key), "UI preview metadata requires " + key + ".");
        return value[key] is null ? null : readString(value, key);
    }

    private static bool readBoolean(JsonObject value, string key)
    {
        return value[key]?.GetValue<bool>()
            ?? throw new InvalidDataException("UI preview metadata requires " + key + ".");
    }

    private static string readHash(JsonObject value, string key)
    {
        string result = readString(value, key);
        require(result.Length == 64 && result.All(character => character is >= '0' and <= '9' or >= 'a' and <= 'f'),
            "Invalid UI preview " + key + ".");
        return result;
    }

    private static string hash(byte[] value) => Convert.ToHexString(SHA256.HashData(value)).ToLowerInvariant();

    private static bool IsSnapshotException(Exception exception)
    {
        return exception is IOException or InvalidDataException or UnauthorizedAccessException
            or JsonException or InvalidOperationException or FormatException or OverflowException
            or DecoderFallbackException or Win32Exception;
    }

    private static IReadOnlyList<string> readFiles(JsonObject manifest)
    {
        JsonArray values = manifest["files"] as JsonArray
            ?? throw new InvalidDataException("UI preview files must be an array.");
        List<string> files = [];
        HashSet<string> seen = new(StringComparer.OrdinalIgnoreCase);
        foreach (JsonNode? value in values)
        {
            string? name = value?.GetValue<string>();
            require(name is not null && isSafeFileName(name), "UI preview files must use safe flat file names.");
            require(seen.Add(name!), "UI preview file names must be unique.");
            files.Add(name!);
        }
        require(files.Count != 0, "UI preview manifest has no files.");
        return files;
    }

    private static bool isSafeFileName(string name)
        => isSafePathSegment(name)
            && !string.Equals(name, "Preview.json", StringComparison.OrdinalIgnoreCase)
            && !string.Equals(name, RegistryFileName, StringComparison.OrdinalIgnoreCase);

    private static bool isSafePathSegment(string name)
    {
        string stem = name.Split('.')[0].ToUpperInvariant();
        if (stem is "CON" or "PRN" or "AUX" or "NUL" or "CLOCK$"
            || stem.Length == 4 && (stem.StartsWith("COM", StringComparison.Ordinal)
                || stem.StartsWith("LPT", StringComparison.Ordinal)) && "123456789¹²³".Contains(stem[3]))
        {
            return false;
        }
        return name.Length != 0 && name == name.Trim() && name is not ("." or "..")
            && !name.EndsWith(".", StringComparison.Ordinal)
            && name.IndexOfAny(['/', '\\', ':', '\0', '<', '>', '"', '|', '?', '*']) < 0
            && !name.Any(char.IsControl);
    }

    private static FileStream openSharedRead(string path)
        => new(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);

    private static string createSourceStamp(string directory, IReadOnlyList<string> files, string registryPath)
    {
        string[] names = files.Append(RegistryFileName).Order(Utf8NameComparer.Instance).ToArray();
        return string.Concat(EditorValidationBatch.RunFiles(names, name =>
        {
            FileInfo file = new(name == RegistryFileName ? registryPath : Path.Combine(directory, name));
            require(file.Exists, "UI preview file is missing: " + name);
            return fileStamp(name, file);
        }));
    }

    private static string fileStamp(string name, FileInfo file)
        => $"{name}\0{(file.Exists ? file.Length : -1)}:{file.LastWriteTimeUtc.Ticks}:{file.LinkTarget}\0";

    private static string readRelativeLink(FileInfo file, string directory, IReadOnlyList<string> files)
    {
        string target = file.LinkTarget ?? throw new InvalidDataException("UI preview link target is missing.");
        string normalized = target.Replace('\\', '/');
        require(!Path.IsPathRooted(target) && !normalized.Contains(':')
            && !normalized.Split('/').Any(part => part == ".."), "UI preview runtime links must stay relative to their directory.");
        string fullTarget = Path.GetFullPath(Path.Combine(directory, target));
        FileSystemInfo? resolved = file.ResolveLinkTarget(true);
        StringComparison comparison = OperatingSystem.IsWindows()
            ? StringComparison.OrdinalIgnoreCase : StringComparison.Ordinal;
        require(string.Equals(Path.GetDirectoryName(fullTarget), directory, comparison)
            && files.Contains(Path.GetFileName(fullTarget), StringComparer.Ordinal)
            && resolved is not null && resolved.Exists
            && string.Equals(Path.GetDirectoryName(resolved.FullName), directory, comparison)
            && files.Contains(resolved.Name, StringComparer.Ordinal),
            "UI preview runtime link escapes its listed files or is broken.");
        return normalized;
    }

    private static string runtimeDigest(string directory, IReadOnlyList<string> files, string registryPath)
    {
        requireNotLink(registryPath);
        string[] names = files.Append(RegistryFileName).Order(Utf8NameComparer.Instance).ToArray();
        string[] entries = EditorValidationBatch.RunFiles(names, name =>
        {
            FileInfo file = new(name == RegistryFileName ? registryPath : Path.Combine(directory, name));
            require((file.Attributes & FileAttributes.Directory) == 0,
                "UI preview runtime must contain only files.");
            if (file.LinkTarget is not null)
                return name + "\0L\0" + readRelativeLink(file, directory, files) + "\0";
            require(!EditorPathSandbox.IsLink(file), "Unsupported UI preview runtime file link.");
            using FileStream stream = openSharedRead(file.FullName);
            return name + "\0F\0" + Convert.ToHexStringLower(SHA256.HashData(stream)) + "\0";
        });
        using IncrementalHash digest = IncrementalHash.CreateHash(HashAlgorithmName.SHA256);
        foreach (string entry in entries)
            digest.AppendData(Encoding.UTF8.GetBytes(entry));
        return Convert.ToHexString(digest.GetHashAndReset()).ToLowerInvariant();
    }

    private sealed class Utf8NameComparer : IComparer<string>
    {
        public static Utf8NameComparer Instance { get; } = new();

        public int Compare(string? left, string? right)
        {
            return Encoding.UTF8.GetBytes(left ?? string.Empty).AsSpan()
                .SequenceCompareTo(Encoding.UTF8.GetBytes(right ?? string.Empty));
        }
    }

    internal sealed record SnapshotReadResult(
        string? Hash,
        string? Stamp,
        PreviewRuntimeSnapshot? Snapshot,
        bool Building = false,
        bool MetadataMissing = false);

    private sealed class Suspension(PreviewRuntimeService runtime) : IAsyncDisposable
    {
        private PreviewRuntimeService? owner = runtime;

        public ValueTask DisposeAsync()
        {
            PreviewRuntimeService? current = Interlocked.Exchange(ref owner, null);
            return current is null ? ValueTask.CompletedTask : current.resumeAsync();
        }
    }

    private static void require(bool condition, string message)
    {
        if (!condition)
            throw new InvalidDataException(message);
    }
}
