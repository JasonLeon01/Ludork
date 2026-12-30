using Ludork.Plugin.Abstractions;
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

internal enum ProjectOpenPreparation
{
    None,
    Export,
    ConstructAndExport
}

public sealed class ProjectExportService : IDisposable
{
    private const int RecordVersion = 1;
    private static readonly JsonSerializerOptions jsonOptions = new()
    {
        PropertyNamingPolicy = JsonNamingPolicy.CamelCase,
        WriteIndented = true,
        NewLine = "\n",
    };
    private readonly string projectPath;
    private readonly string recordPath;
    private readonly ProjectStateWorker stateWorker;
    private readonly GeneralEnumService generalEnums;
    private readonly IEditorPluginRuntime? pluginRuntime;
    private readonly ProjectOperationPipeline pipeline;
    private readonly SemaphoreSlim operationLock = new(1, 1);
    private readonly CancellationTokenSource lifetime = new();
    private readonly FileSystemWatcher watcher;
    private bool disposed;

    public ProjectExportService(string projectPath, ProjectStateWorker stateWorker, IEditorPluginRuntime? pluginRuntime = null)
    {
        this.projectPath = Path.GetFullPath(projectPath);
        recordPath = Path.Combine(this.projectPath, ProjectToolConstants.EditorCacheDirectory, "ProjectExport.json");
        this.stateWorker = stateWorker;
        generalEnums = new GeneralEnumService(this.projectPath);
        this.pluginRuntime = pluginRuntime ?? TextHintService.Runtime;
        pipeline = new ProjectOperationPipeline(this.projectPath, this.pluginRuntime);
        watcher = new FileSystemWatcher(this.projectPath)
        {
            IncludeSubdirectories = true,
            NotifyFilter = NotifyFilters.FileName | NotifyFilters.DirectoryName | NotifyFilters.LastWrite,
        };
        watcher.Created += onFileChanged;
        watcher.Deleted += onFileChanged;
        watcher.Changed += onFileChanged;
        watcher.Renamed += onFileRenamed;
        watcher.Error += (_, _) => RefreshAvailability();
        watcher.EnableRaisingEvents = true;
        RefreshAvailability();
    }

    public bool HasSuccessfulExport { get; private set; }
    public string Detail { get; private set; } = string.Empty;
    public event EventHandler? Changed;

    internal async Task<ProjectOpenPreparation> GetOpenPreparationAsync(CancellationToken cancellationToken = default)
    {
        cancellationToken.ThrowIfCancellationRequested();
        ObjectDisposedException.ThrowIf(disposed, this);
        using CancellationTokenSource cancellation = CancellationTokenSource.CreateLinkedTokenSource(cancellationToken, lifetime.Token);
        await operationLock.WaitAsync(cancellation.Token);
        try
        {
            if (readRecord() is not { Complete: true } record)
                return ProjectOpenPreparation.ConstructAndExport;
            return await inspectDeclaredFilesAsync(files =>
            {
                EditorValidationBatch.ForEachFile(files.PluginInputFiles,
                    path => resolveDeclaredFile(path, cancellation.Token), cancellation.Token);
                if (!EditorValidationBatch.RunFiles(files.OutputFiles,
                    path => File.Exists(resolveDeclaredFile(path, cancellation.Token)), cancellation.Token).All(exists => exists))
                    return ProjectOpenPreparation.ConstructAndExport;
                if (!files.General.Blueprints.HasModifiedOutputs(record.Snapshot.Blueprints)
                    && equalHashes(record.Snapshot.Materials.Outputs, files.General.Materials.Current.Outputs))
                    return ProjectOpenPreparation.None;
                ExportSnapshot current = captureSnapshot(files, cancellation.Token, includeOutputs: true);
                return sameInputs(record.Snapshot, current) && sameGeneratedDependencies(record.Snapshot, current)
                    ? ProjectOpenPreparation.Export : ProjectOpenPreparation.None;
            }, cancellation.Token);
        }
        catch (AssetCompilationException)
        {
            return ProjectOpenPreparation.None;
        }
        catch (Exception exception) when (isExportException(exception))
        {
            throw new ProjectStateCheckException("Export state check failed: " + exception.Message, exception);
        }
        finally
        {
            operationLock.Release();
        }
    }

    public void RefreshAvailability()
    {
        if (disposed)
            return;
        bool available = readRecord() is not null;
        if (available == HasSuccessfulExport)
            return;
        HasSuccessfulExport = available;
        Changed?.Invoke(this, EventArgs.Empty);
    }

    public async Task<bool> CheckAsync(CancellationToken cancellationToken = default,
        bool xcodeProject = false, bool liveDebug = false)
    {
        using CancellationTokenSource cancellation = CancellationTokenSource.CreateLinkedTokenSource(cancellationToken, lifetime.Token);
        await operationLock.WaitAsync(cancellation.Token);
        try
        {
            ExportRecord? record = readRecord();
            if (record is null || !record.Complete)
                return setResult(false, "Export the project before playing.");
            (ExportSnapshot snapshot, GeneralDataExport general) = await captureSnapshotAsync(cancellation.Token, xcodeProject);
            if (general.ObsoletePaths.Length != 0 || !sameInputs(record.Snapshot, snapshot)
                || !equalHashes(record.Snapshot.Outputs, snapshot.Outputs) || !sameEmbeddedOutputs(record.Snapshot, snapshot))
                return setResult(false, "Export inputs or generated files have changed.");
            if (liveDebug && !await Task.Run(
                () => BlueprintDebugCache.IsCurrent(projectPath, record.Snapshot.Blueprints.DebugHash), cancellation.Token))
                return setResult(false, "Blueprint debug cache is missing or outdated. Export the project before Live Debug.");
            return setResult(true, string.Empty);
        }
        catch (Exception exception) when (isExportException(exception) || exception is ProjectStateCheckException)
        {
            return setResult(false, exception.Message);
        }
        finally
        {
            RefreshAvailability();
            operationLock.Release();
        }
    }

    public async Task<ProjectExportResult> ExportAsync(
        Action<string> writeOutput,
        CancellationToken cancellationToken = default,
        ProjectExternalChangeService? externalChanges = null,
        bool xcodeProject = false)
    {
        using CancellationTokenSource cancellation = CancellationTokenSource.CreateLinkedTokenSource(cancellationToken, lifetime.Token);
        await operationLock.WaitAsync(cancellation.Token);
        Stopwatch stopwatch = Stopwatch.StartNew();
        EditorLog.Info("Export", $"Starting project export for {projectPath} (xcodeProject={xcodeProject}).");
        try
        {
            ExportRecord? previous = readRecord();
            if (previous is not null)
                await writeRecordAsync(previous with { Complete = false }, cancellation.Token);
            (ExportSnapshot before, GeneralDataExport general) = await captureSnapshotAsync(cancellation.Token, xcodeProject, includeOutputs: false);
            PluginResult hooks = await pipeline.ExecuteAsync(ProjectOperationKind.Export, writeOutput, cancellation.Token);
            if (!hooks.Success)
                return ProjectExportResult.Failed(hooks.Error);
            SaveResult generation = await Task.Run(() => generalEnums.Generate(general, cancellation.Token), cancellation.Token);
            cancellation.Token.ThrowIfCancellationRequested();
            if (!generation.Success)
                return ProjectExportResult.Failed(generation.Details);
            generation = await UiAssetGenerationService.ExecuteAsync(
                projectPath, "generate", writeOutput, cancellation.Token);
            if (!generation.Success)
                return ProjectExportResult.Failed(generation.Details);
            (ExportSnapshot after, GeneralDataExport exported) = await captureSnapshotAsync(cancellation.Token, xcodeProject);
            if (!sameInputs(before, after) || !sameEmbeddedOutputs(before, after))
                return ProjectExportResult.Failed("Export inputs changed during export. Export the project again.");
            if (exported.ObsoletePaths.Length != 0)
                return ProjectExportResult.Failed("Obsolete General Data outputs remain: " + string.Join(", ", exported.ObsoletePaths));
            string[] missing = after.Outputs.Where(pair => pair.Value == "missing").Select(pair => pair.Key).ToArray();
            if (missing.Length != 0)
                return ProjectExportResult.Failed("Export outputs are missing: " + string.Join(", ", missing));
            ExportSnapshot? prior = previous is { Complete: true } && previous.Snapshot.GeneratorIdentity == after.GeneratorIdentity
                ? previous.Snapshot : null;
            BlueprintExport.Snapshot? cached = prior is not null && sameGeneratedDependencies(prior, after)
                ? prior.Blueprints : null;
            EditorFileSaveBatch batch = new(FileSystemPathIdentity.GetProjectComparer(projectPath));
            BlueprintExport.Snapshot compiled = await Task.Run(
                () => exported.Blueprints.CompileAsync(exported, cached, batch, cancellation.Token), cancellation.Token);
            MaterialExport.Snapshot materials = await Task.Run(() => exported.Materials.CompileAsync(
                after.Inputs, prior?.Inputs, prior?.Materials, batch, cancellation.Token), cancellation.Token);
            (ExportSnapshot verified, _) = await captureSnapshotAsync(cancellation.Token, xcodeProject);
            if (!sameInputs(after, verified) || !equalHashes(after.Outputs, verified.Outputs)
                || !sameEmbeddedOutputs(after, verified))
                return ProjectExportResult.Failed("Export inputs changed during export. Export the project again.");
            ExportRecord record = new(RecordVersion, true, after with { Blueprints = compiled, Materials = materials });
            batch.Write(recordPath, JsonSerializer.SerializeToUtf8Bytes(record, jsonOptions));
            generation = await Task.Run(() => batch.Execute(cancellationToken: cancellation.Token,
                canWrite: () => exported.Blueprints.CanWrite(externalChanges, cancellation.Token)
                    && exported.Materials.CanWrite(externalChanges, cancellation.Token)), cancellation.Token);
            cancellation.Token.ThrowIfCancellationRequested();
            if (!generation.Success)
                return ProjectExportResult.Failed(generation.Details);
            setResult(true, string.Empty);
            writeOutput(LocaleService.Get("EXPORT_COMPLETE"));
            EditorLog.Info("Export", $"Project export completed for {projectPath} in {stopwatch.ElapsedMilliseconds} ms.");
            return ProjectExportResult.Completed();
        }
        catch (OperationCanceledException)
        {
            EditorLog.Info("Export", $"Project export cancelled for {projectPath} after {stopwatch.ElapsedMilliseconds} ms.");
            return ProjectExportResult.CancelledResult();
        }
        catch (AssetCompilationException exception)
        {
            EditorLog.Warning("Export", $"Project export asset compilation failed for {projectPath} after {stopwatch.ElapsedMilliseconds} ms: {exception.Message}");
            return ProjectExportResult.Failed(exception.Message) with { AssetCompilationError = true };
        }
        catch (Exception exception) when (isExportException(exception) || exception is ProjectStateCheckException)
        {
            EditorLog.Error("Export", $"Project export failed for {projectPath} after {stopwatch.ElapsedMilliseconds} ms: {exception.Message}", exception);
            return ProjectExportResult.Failed(exception.Message);
        }
        finally
        {
            RefreshAvailability();
            operationLock.Release();
        }
    }

    private Task<(ExportSnapshot, GeneralDataExport)> captureSnapshotAsync(
        CancellationToken cancellationToken, bool xcodeProject, bool includeOutputs = true)
        => inspectDeclaredFilesAsync(files => (captureSnapshot(files, cancellationToken, includeOutputs), files.General),
            cancellationToken, xcodeProject);

    private ExportSnapshot captureSnapshot(ExportFiles files, CancellationToken cancellationToken, bool includeOutputs)
    {
        SortedDictionary<string, string> outputs = new(StringComparer.Ordinal);
        addHashes(files.PluginInputFiles, files.Inputs, cancellationToken);
        if (includeOutputs)
            addHashes(files.OutputFiles, outputs, cancellationToken);
        else
            EditorValidationBatch.ForEachFile(files.OutputFiles,
                path => resolveDeclaredFile(path, cancellationToken), cancellationToken);
        BlueprintExport.Snapshot blueprints = files.General.Blueprints.Capture(files.OutputFiles, cancellationToken);
        return new ExportSnapshot(files.GeneratorIdentity, files.Participants, files.Inputs, outputs, blueprints, files.General.Materials.Current);
    }

    private async Task<TResult> inspectDeclaredFilesAsync<TResult>(Func<ExportFiles, TResult> inspect,
        CancellationToken cancellationToken, bool xcodeProject = false)
    {
        (JsonElement manifest, string toolIdentity) = await stateWorker.ExecuteAsync(RuntimeConstants.WorkerUiManifest, cancellationToken);
        ProjectStateWorker.PreviewResult preview = await stateWorker.ReadPreviewAsync(cancellationToken, xcodeProject);
        if (preview.Snapshot is null)
        {
            if (xcodeProject)
                throw new InvalidDataException($"{LocaleService.Get("PACK_XCODE_PREVIEW_REQUIRED")} {preview.Error}".TrimEnd());
            throw new InvalidDataException(preview.Error ?? "Material export requires a current PreviewHost build.");
        }
        return await Task.Run(() =>
        {
            GeneralDataExport general = new(projectPath, generalEnums, preview.Snapshot, cancellationToken);
            SortedDictionary<string, string> inputs = new(general.Inputs, StringComparer.Ordinal);
            foreach (JsonProperty property in manifest.GetProperty("inputs").EnumerateObject())
            {
                inputs[property.Name] = property.Value.GetString() ?? throw new InvalidDataException(property.Name);
            }
            EditorValidationBatch.ForEachFile(inputs.Keys.ToArray(),
                path => resolveDeclaredFile(path, cancellationToken), cancellationToken);
            IReadOnlyList<ProjectExportParticipant> participants = pluginRuntime?.GetExportParticipants(projectPath) ?? [];
            HashSet<string> pluginInputFiles = new(StringComparer.Ordinal);
            List<string> outputFiles = [];
            HashSet<string> outputOwners = new(StringComparer.OrdinalIgnoreCase)
            {
                MaterialExport.DefaultPath, BlueprintDebugCache.RelativePath,
            };
            IEnumerable<string> uiOutputs = manifest.GetProperty("outputPaths").EnumerateArray()
                .Select(value => value.GetString() ?? throw new InvalidDataException("Invalid UI output path"));
            foreach (string path in uiOutputs.Concat(general.OutputPaths))
            {
                if (!outputOwners.Add(path))
                    throw new InvalidDataException("Export outputs conflict on case-insensitive filesystems: " + path);
                outputFiles.Add(path);
            }
            foreach (ProjectExportParticipant participant in participants)
            {
                foreach (string path in participant.Files.InputPaths)
                {
                    if (!inputs.ContainsKey(path))
                        pluginInputFiles.Add(path);
                }
                foreach (string path in participant.Files.OutputPaths)
                {
                    if (!outputOwners.Add(path))
                        throw new InvalidDataException("Export outputs have multiple owners: " + path);
                    outputFiles.Add(path);
                }
            }
            if (outputOwners.Overlaps(inputs.Keys) || outputOwners.Overlaps(pluginInputFiles))
                throw new InvalidDataException("Export inputs and outputs must be separate files.");
            string generatorIdentity = typeof(ProjectExportService).Module.ModuleVersionId + ":" + toolIdentity;
            cancellationToken.ThrowIfCancellationRequested();
            return inspect(new ExportFiles(generatorIdentity, participants.Select(value => value.Identity).ToArray(),
                inputs, pluginInputFiles.ToArray(), outputFiles.ToArray(), general));
        }, cancellationToken);
    }

    private string resolveDeclaredFile(string relativePath, CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        string[] parts = relativePath.Split('/');
        if (Path.IsPathRooted(relativePath) || relativePath.Contains('\\') || relativePath.Contains(':')
            || parts.Any(part => part.Length == 0 || part is "." or ".."))
            throw new InvalidDataException("Export paths must be project-relative file paths: " + relativePath);
        string current = projectPath;
        foreach (string part in parts)
        {
            current = Path.Combine(current, part);
            if (EditorPathSandbox.IsLink(current))
                throw new InvalidDataException("Export paths must not contain symbolic links: " + relativePath);
        }
        if (Directory.Exists(current))
            throw new InvalidDataException("Export declarations must identify files: " + relativePath);
        return current;
    }

    private static string hashFile(string path, CancellationToken cancellationToken)
    {
        cancellationToken.ThrowIfCancellationRequested();
        using FileStream stream = File.OpenRead(path);
        string hash = Convert.ToHexStringLower(SHA256.HashData(stream));
        cancellationToken.ThrowIfCancellationRequested();
        return hash;
    }

    private void addHashes(string[] paths, SortedDictionary<string, string> destination,
        CancellationToken cancellationToken)
    {
        string[] hashes = EditorValidationBatch.RunFiles(paths, relativePath =>
        {
            string path = resolveDeclaredFile(relativePath, cancellationToken);
            return File.Exists(path) ? hashFile(path, cancellationToken) : "missing";
        }, cancellationToken);
        for (int index = 0; index < paths.Length; index++)
            destination.Add(paths[index], hashes[index]);
    }

    private ExportRecord? readRecord()
    {
        try
        {
            if (!File.Exists(recordPath))
                return null;
            ExportRecord? record = JsonSerializer.Deserialize<ExportRecord>(File.ReadAllText(recordPath), jsonOptions);
            return record is { FormatVersion: RecordVersion, Snapshot: not null }
                && record.Snapshot.GeneratorIdentity is not null && record.Snapshot.Participants is not null
                && record.Snapshot.Inputs is not null && record.Snapshot.Outputs is not null
                && record.Snapshot.Blueprints is { Inputs: not null, Dependencies: not null, Outputs: not null }
                && record.Snapshot.Materials is { BuildId: not null, Outputs: not null }
                ? record : null;
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException or JsonException)
        {
            return null;
        }
    }

    private async Task writeRecordAsync(ExportRecord record, CancellationToken cancellationToken)
    {
        await FilePersistence.WriteAllTextAtomicAsync(
            recordPath, JsonSerializer.Serialize(record, jsonOptions), cancellationToken);
    }

    private static bool sameInputs(ExportSnapshot first, ExportSnapshot second) =>
        first.GeneratorIdentity == second.GeneratorIdentity
        && first.Materials.BuildId == second.Materials.BuildId
        && first.Participants.SequenceEqual(second.Participants, StringComparer.Ordinal)
        && equalHashes(first.Inputs, second.Inputs)
        && equalHashes(first.Blueprints.Inputs, second.Blueprints.Inputs)
        && equalHashes(first.Blueprints.Dependencies, second.Blueprints.Dependencies);

    private static bool sameEmbeddedOutputs(ExportSnapshot first, ExportSnapshot second) =>
        equalHashes(first.Blueprints.Outputs, second.Blueprints.Outputs)
        && equalHashes(first.Materials.Outputs, second.Materials.Outputs);

    private static bool sameGeneratedDependencies(ExportSnapshot first, ExportSnapshot second) =>
        first.Outputs.Keys.Concat(second.Outputs.Keys).Where(BlueprintExport.IsScriptDependency)
            .All(path => first.Outputs.GetValueOrDefault(path) == second.Outputs.GetValueOrDefault(path));

    private static bool equalHashes(SortedDictionary<string, string> first, SortedDictionary<string, string> second) =>
        first.Count == second.Count && first.All(pair => second.TryGetValue(pair.Key, out string? hash) && hash == pair.Value);

    private bool setResult(bool current, string detail)
    {
        Detail = detail;
        return current;
    }

    private static bool isExportException(Exception exception) => exception is IOException or InvalidDataException or UnauthorizedAccessException
        or JsonException or InvalidOperationException or ArgumentException or KeyNotFoundException or AssetCompilationException
        or Win32Exception or FormatException or OverflowException;

    private void onFileChanged(object sender, FileSystemEventArgs args)
    {
        if (isRecordPath(args.FullPath))
            RefreshAvailability();
    }

    private void onFileRenamed(object sender, RenamedEventArgs args)
    {
        if (isRecordPath(args.FullPath) || isRecordPath(args.OldFullPath))
            RefreshAvailability();
    }

    private bool isRecordPath(string path) => path.Equals(recordPath, StringComparison.OrdinalIgnoreCase)
        || path.Equals(Path.GetDirectoryName(recordPath), StringComparison.OrdinalIgnoreCase);

    public void Dispose()
    {
        if (disposed)
            return;
        disposed = true;
        watcher.Dispose();
        lifetime.Cancel();
    }

    private sealed record ExportRecord(int FormatVersion, bool Complete, ExportSnapshot Snapshot);

    private sealed record ExportFiles(string GeneratorIdentity, string[] Participants,
        SortedDictionary<string, string> Inputs, string[] PluginInputFiles, string[] OutputFiles, GeneralDataExport General);

    private sealed record ExportSnapshot(
        string GeneratorIdentity,
        string[] Participants,
        SortedDictionary<string, string> Inputs,
        SortedDictionary<string, string> Outputs,
        BlueprintExport.Snapshot Blueprints,
        MaterialExport.Snapshot Materials);
}
