using Ludork.Models;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

public sealed class ProjectExternalChangeService : IDisposable
{
    private readonly ProjectDataStore gameData;
    private readonly ProjectSaveService save;
    private readonly object sync = new();
    private readonly Dictionary<string, string> baseline;
    private readonly CancellationTokenSource lifetime = new();
    private long baselineRevision;
    private bool disposed;

    public ProjectExternalChangeService(ProjectDataStore gameData, ProjectSaveService save)
    {
        this.gameData = gameData;
        this.save = save;
        baseline = new Dictionary<string, string>(gameData.InitialDiskSnapshot.Fingerprints, gameData.FileSystemComparer);
        EditorFileSaveBatch.FilesCommitted += acceptWrites;
    }

    public bool IsSynchronizing { get; private set; }
    public event EventHandler<ExternalFilesSynchronizedEventArgs>? Synchronized;

    public async Task<bool> SynchronizeAsync(
        Func<IReadOnlyList<ExternalFileChange>, Task<IReadOnlySet<string>?>> resolveConflicts,
        CancellationToken cancellationToken = default, IProgress<EditorOperationProgress>? progress = null)
    {
        ObjectDisposedException.ThrowIf(disposed, this);
        if (IsSynchronizing)
            return false;
        using CancellationTokenSource request = CancellationTokenSource.CreateLinkedTokenSource(lifetime.Token, cancellationToken);
        CancellationToken token = request.Token;
        IsSynchronizing = true;
        try
        {
            save.FlushPendingChanges();
            for (int attempt = 0; attempt < 3; attempt++)
            {
                token.ThrowIfCancellationRequested();
                long documentRevision = gameData.Documents.Revision;
                Dictionary<string, string> previous;
                long revision;
                lock (sync)
                {
                    previous = new(baseline, gameData.FileSystemComparer);
                    revision = baselineRevision;
                }
                ProjectAssetExternalSnapshot assetSnapshot = await gameData.AssetPaths.CaptureExternalChangesAsync(token);
                ProjectDiskSnapshot current = await Task.Run(() => ProjectDiskSnapshot.Capture(gameData, token, progress, previous: previous), token);
                token.ThrowIfCancellationRequested();
                lock (sync)
                    if (revision != baselineRevision)
                        continue;
                ExternalFileChange[] changes = await Task.Run(() => previous.Keys.Concat(current.Fingerprints.Keys)
                    .Distinct(gameData.FileSystemComparer).OrderBy(path => path, gameData.FileSystemComparer)
                    .Where(path => previous.GetValueOrDefault(path) != current.Fingerprints.GetValueOrDefault(path))
                    .Select(path => new ExternalFileChange(path, previous.GetValueOrDefault(path),
                        current.Fingerprints.GetValueOrDefault(path), current.Data.GetValueOrDefault(path)))
                    .Concat(assetSnapshot.Changes).DistinctBy(change => change.Path, gameData.FileSystemComparer).ToArray(), token);
                if (gameData.Documents.Revision != documentRevision)
                    continue;
                if (changes.Length == 0)
                    return true;
                EditorDocumentState?[] saved = changes.Select(change => gameData.Documents.FindByPath(change.Path)?.SavedState).ToArray();
                bool[] unchanged = await Task.Run(() => EditorValidationBatch.Run(Enumerable.Range(0, changes.Length).ToArray(),
                    index => gameData.SameEmbeddedSource(saved[index], changes[index]), token), token);
                if (gameData.Documents.Revision != documentRevision)
                    continue;
                lock (sync)
                {
                    if (baselineRevision != revision)
                        continue;
                    if (unchanged.All(value => value))
                    {
                        foreach (ExternalFileChange change in changes)
                            baseline[change.Path] = change.Fingerprint!;
                        baselineRevision++;
                        return true;
                    }
                }
                changes = changes.Where((_, index) => !unchanged[index]).ToArray();
                HashSet<string> pending = save.PendingInputPaths.ToHashSet(gameData.FileSystemComparer);
                EditorDocument[] dirty = gameData.Documents.All.Where(document => document.IsModified
                    || pending.Contains(document.Path) || pending.Contains(document.SavedPath)).ToArray();
                HashSet<string> dirtyPaths = dirty.SelectMany(document => new[] { document.Path, document.SavedPath })
                    .ToHashSet(gameData.FileSystemComparer);
                IReadOnlyList<EditorDocument[]> assetGroups = gameData.AssetPaths.GetExternalChangeGroups();
                ExternalFileChange[] conflicts = changes.Where(change => dirtyPaths.Contains(change.Path)
                    || assetGroups.Any(group => gameData.AssetPaths.IsExternalChangeRelated(group, change.Path))).ToArray();
                List<EditorDocument[]> renamedGroups = [.. assetGroups];
                HashSet<EditorDocument> grouped = assetGroups.SelectMany(group => group).ToHashSet();
                foreach (EditorDocument world in dirty.Where(document => document.Section == "WorldMaps"
                    && !gameData.FileSystemComparer.Equals(document.Path, document.SavedPath)))
                {
                    string source = Path.GetDirectoryName(world.SavedPath)!;
                    string destination = Path.GetDirectoryName(world.Path)!;
                    EditorDocument[] group = dirty.Where(document => ReferenceEquals(document, world)
                        || document.Section == "Maps" && (gameData.IsSameOrChildPath(source, document.SavedPath)
                            || gameData.IsSameOrChildPath(destination, document.Path))).ToArray();
                    renamedGroups.Add(group);
                    grouped.UnionWith(group);
                }
                renamedGroups.AddRange(dirty.Where(document => !grouped.Contains(document)
                    && !gameData.FileSystemComparer.Equals(document.Path, document.SavedPath)).Select(document => new[] { document }));
                EditorLog.Info("ExternalChanges", $"Detected {changes.Length} external change(s) in {gameData.ProjectPath} ({conflicts.Length} conflict(s)).");
                IReadOnlySet<string>? selected = conflicts.Length == 0
                    ? new HashSet<string>(gameData.FileSystemComparer) : await resolveConflicts(conflicts);
                token.ThrowIfCancellationRequested();
                if (selected is null)
                {
                    EditorLog.Info("ExternalChanges", $"External change sync cancelled by user for {gameData.ProjectPath}.");
                    return false;
                }
                HashSet<string> keep = new(selected, gameData.FileSystemComparer);
                HashSet<EditorDocument> relatedDocuments = [];
                foreach (EditorDocument[] group in renamedGroups)
                {
                    HashSet<string> paths = group.SelectMany(document => new[] { document.Path, document.SavedPath })
                        .ToHashSet(gameData.FileSystemComparer);
                    bool assetGroup = group[0].Section == ProjectAssetPaths.Section;
                    ExternalFileChange[] affected = conflicts.Where(change => assetGroup
                        ? gameData.AssetPaths.IsExternalChangeRelated(group, change.Path) : paths.Contains(change.Path)).ToArray();
                    if (affected.Length == 0)
                        continue;
                    if (affected.Select(change => keep.Contains(change.Path)).Distinct().Count() != 1)
                        throw new InvalidDataException(LocaleService.Get("EXTERNAL_RENAME_SELECTION") + Environment.NewLine
                            + string.Join(Environment.NewLine, affected.Select(change => change.Path)));
                    relatedDocuments.UnionWith(group);
                    if (affected.Any(change => keep.Contains(change.Path)))
                        keep.UnionWith(paths);
                }
                foreach (EditorDocument document in dirty.Where(document => keep.Contains(document.Path) || keep.Contains(document.SavedPath)))
                {
                    keep.Add(document.Path);
                    keep.Add(document.SavedPath);
                }
                HashSet<string> relatedPaths = relatedDocuments.SelectMany(document => new[] { document.SavedPath, document.Path })
                    .ToHashSet(gameData.FileSystemComparer);
                relatedPaths.ExceptWith(changes.Select(change => change.Path));
                ProjectDiskSnapshot confirmed = await Task.Run(() => ProjectDiskSnapshot.Capture(gameData, token, progress, "EXTERNAL_RECHECKING", contentPaths: relatedPaths), token);
                bool confirmedMatches = await Task.Run(() => current.Matches(confirmed) && assetSnapshot.Inputs.IsCurrent(), token);
                token.ThrowIfCancellationRequested();
                lock (sync)
                    if (revision != baselineRevision || !confirmedMatches)
                        continue;
                if (gameData.Documents.Revision != documentRevision)
                    continue;
                Dictionary<string, ExternalFileChange> related = changes.ToDictionary(change => change.Path, gameData.FileSystemComparer);
                foreach (string path in relatedPaths)
                    related.Add(path, new ExternalFileChange(path, previous.GetValueOrDefault(path),
                        confirmed.Fingerprints.GetValueOrDefault(path), confirmed.Data.GetValueOrDefault(path)));
                await gameData.ApplyDiskChangesAsync(related.Values.ToArray(), keep, progress, token, async () =>
                {
                    ProjectDiskSnapshot latest = await Task.Run(() => ProjectDiskSnapshot.Capture(gameData, token, progress, "EXTERNAL_RECHECKING"), token);
                    bool matches = await Task.Run(() => current.Matches(latest) && assetSnapshot.Inputs.IsCurrent(), token);
                    lock (sync)
                        return revision == baselineRevision && matches;
                });
                lock (sync)
                {
                    baseline.Clear();
                    foreach (KeyValuePair<string, string> pair in current.Fingerprints)
                        baseline[pair.Key] = pair.Value;
                    baselineRevision++;
                }
                progress?.Report(new("EDIT_OPERATION_APPLYING", Completed: changes.Length, Total: changes.Length));
                await EditorUiBatch.YieldAsync();
                EditorLog.Info("ExternalChanges", $"Applied {changes.Length} external change(s) in {gameData.ProjectPath} (keptLocal={keep.Count}).");
                Synchronized?.Invoke(this, new ExternalFilesSynchronizedEventArgs(changes.Select(change => change.Path).ToArray()));
                return true;
            }
            EditorLog.Warning("ExternalChanges", $"External change sync aborted after retries for {gameData.ProjectPath}: files kept changing.");
            throw new IOException(LocaleService.Get("EDIT_OPERATION_INPUTS_CHANGED"));
        }
        finally
        {
            IsSynchronizing = false;
        }
    }

    internal bool IsCurrent()
    {
        Dictionary<string, string> expected;
        lock (sync)
            expected = new(baseline, gameData.FileSystemComparer);
        ProjectDiskSnapshot current = ProjectDiskSnapshot.Capture(gameData, lifetime.Token);
        return ProjectDiskSnapshot.Equal(expected, current.Fingerprints);
    }

    internal bool MatchesSavedFile(string path, byte[] content)
    {
        string hash = Convert.ToHexString(SHA256.HashData(content));
        lock (sync)
            return baseline.GetValueOrDefault(path) == hash;
    }

    internal void AcceptFileOperations(IEnumerable<string> paths)
    {
        Dictionary<string, string?> fingerprints = new(gameData.FileSystemComparer);
        string[] roots = paths.Select(Path.GetFullPath).ToArray();
        lock (sync)
            foreach (string path in baseline.Keys.Where(path => roots.Any(root => gameData.IsSameOrChildPath(root, path))).ToArray())
                fingerprints[path] = null;
        IEnumerable<string> files = roots.SelectMany(path => File.Exists(path) ? new[] { path }
            : Directory.Exists(path) ? Directory.EnumerateFiles(path, "*", SearchOption.AllDirectories) : []);
        foreach ((string path, string? hash) in ProjectDiskSnapshot.ReadFingerprints(files, gameData.FileSystemComparer, lifetime.Token))
            fingerprints[path] = hash;
        acceptWrites(fingerprints);
    }

    private void acceptWrites(IReadOnlyDictionary<string, string?> fingerprints)
    {
        lock (sync)
        {
            if (disposed)
                return;
            bool changed = false;
            foreach (KeyValuePair<string, string?> pair in fingerprints)
            {
                if (DataConfig.isAnimationCache(pair.Key))
                    continue;
                if (!gameData.IsSameOrChildPath(Path.Combine(gameData.ProjectPath, "Data"), pair.Key)
                    && !gameData.IsSameOrChildPath(Path.Combine(gameData.ProjectPath, "Assets"), pair.Key))
                    continue;
                if (pair.Value is null)
                    changed |= baseline.Remove(pair.Key);
                else if (baseline.GetValueOrDefault(pair.Key) != pair.Value)
                {
                    baseline[pair.Key] = pair.Value;
                    changed = true;
                }
            }
            if (changed)
                baselineRevision++;
        }
    }

    public void Dispose()
    {
        lock (sync)
            disposed = true;
        EditorFileSaveBatch.FilesCommitted -= acceptWrites;
        lifetime.Cancel();
        lifetime.Dispose();
    }
}
