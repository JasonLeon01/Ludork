using Avalonia.Threading;
using Ludork.Models;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

public sealed class PreviewRuntimeService : IDisposable, IAsyncDisposable
{
    private readonly ProjectStateWorker stateWorker;
    private readonly DispatcherTimer timer;
    private readonly ProjectAssetPaths assetPaths;
    private readonly SemaphoreSlim refreshLock = new(1, 1);
    private readonly SemaphoreSlim suspensionLock = new(1, 1);
    private readonly object connectionSync = new();
    private readonly HashSet<PreviewHostConnection> connections = [];
    private Task connectionShutdown = Task.CompletedTask;
    private volatile bool disposed;
    private int suspensionCount;
    private long resourceRevision;

    public PreviewRuntimeService(ProjectDataStore gameData, ProjectStateWorker stateWorker)
    {
        this.stateWorker = stateWorker;
        ProjectPath = gameData.ProjectPath;
        assetPaths = gameData.AssetPaths;
        timer = new DispatcherTimer { Interval = TimeSpan.FromSeconds(1) };
        timer.Tick += onTimerTick;
        timer.Start();
        StatusMessage = LocaleService.Get("UI_PREVIEW_COMPILE_REQUIRED");
        _ = RefreshAsync();
    }

    internal PreviewAssetProjection CreateAssetProjection() => new(assetPaths);

    public string ProjectPath { get; }
    public PreviewRuntimeSnapshot? Current { get; private set; }
    public bool IsReady => !disposed && !IsSuspended && Current is not null;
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
                ProjectStateWorker.PreviewResult next = await stateWorker.ReadPreviewAsync(cancellationToken).ConfigureAwait(false);
                applyState(next.Snapshot, next.Error is not null
                    ? LocaleService.Get("UI_PREVIEW_SNAPSHOT_INVALID") + Environment.NewLine + next.Error
                    : next.Building ? LocaleService.Get("UI_PREVIEW_BUILD_REQUIRED")
                    : next.Snapshot is null ? LocaleService.Get("UI_PREVIEW_COMPILE_REQUIRED") : string.Empty);
            }
            catch (Exception exception) when (disposed && !cancellationToken.IsCancellationRequested
                && exception is OperationCanceledException or ObjectDisposedException)
            {
            }
            catch (ProjectStateCheckException exception)
            {
                EditorLog.Warning("PreviewRuntime", $"Preview runtime state check failed for {ProjectPath}: {exception.Message}");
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
        Current = null;
        StatusMessage = LocaleService.Get("UI_PREVIEW_BUILD_REQUIRED");
        Interlocked.Increment(ref resourceRevision);
    }

    private void applyState(PreviewRuntimeSnapshot? next, string message)
    {
        if (disposed)
            return;
        PreviewRuntimeSnapshot? previous = Current;
        string previousMessage = StatusMessage;
        Current = next;
        StatusMessage = message;
        if (previous?.BuildId != Current?.BuildId
            || previous?.RegistryHash != Current?.RegistryHash
            || previous?.HostPath != Current?.HostPath
            || previousMessage != StatusMessage)
        {
            if (Current is not null)
                EditorLog.Info("PreviewRuntime", $"Preview runtime ready for {ProjectPath} (buildId={Current.BuildId}).");
            else if (!string.IsNullOrWhiteSpace(StatusMessage))
                EditorLog.Debug("PreviewRuntime", $"Preview runtime unavailable for {ProjectPath}: {StatusMessage}");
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

    private sealed class Suspension(PreviewRuntimeService runtime) : IAsyncDisposable
    {
        private PreviewRuntimeService? owner = runtime;

        public ValueTask DisposeAsync()
        {
            PreviewRuntimeService? current = Interlocked.Exchange(ref owner, null);
            return current is null ? ValueTask.CompletedTask : current.resumeAsync();
        }
    }
}
