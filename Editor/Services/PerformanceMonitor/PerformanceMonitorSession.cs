using Avalonia.Threading;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Net.Sockets;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

internal sealed class PerformanceMonitorSession(ProjectConfigService project) : IDisposable
{
    internal enum AttachResult
    {
        Attached,
        Busy,
        Stale
    }

    private CancellationTokenSource? operation;
    private Task? receiving;
    private long targetsExpireAt;
    private bool disposed;

    internal event Action? Changed;
    internal event Action? SourceChanged;
    internal event Action<PerformanceSample, bool, bool>? SampleReceived;
    internal IReadOnlyList<PerformanceTarget> Targets { get; private set; } = [];
    internal IReadOnlyList<string> Diagnostics { get; private set; } = [];
    internal PerformanceTarget? Current { get; private set; }
    internal string Status { get; private set; } = LocaleService.Get("PERFORMANCE_MONITOR_LOCAL");
    internal PerformanceTarget? Source { get; private set; }
    internal bool IsRemote => Source is not null;
    internal bool Busy => operation is not null && Current is null;
    internal ulong DroppedBatches { get; private set; }

    private static bool isConnectionError(Exception error) =>
        error is IOException or SocketException or InvalidDataException or JsonException
            or OperationCanceledException or UnauthorizedAccessException or ObjectDisposedException;

    private string? readProjectId()
    {
        try
        {
            return project.ProjectId;
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or JsonException)
        {
            return null;
        }
    }

    private void notify(string status)
    {
        Status = status;
        if (!disposed)
            Changed?.Invoke();
    }

    internal async Task ScanAsync(CancellationToken token)
    {
        if (disposed || project.IsStandalone || operation is not null)
            return;
        Targets = [];
        Diagnostics = [];
        if (readProjectId() is not string projectId)
        {
            notify(LocaleService.Get("PERFORMANCE_MONITOR_NO_ID"));
            return;
        }
        using CancellationTokenSource source = CancellationTokenSource.CreateLinkedTokenSource(token);
        operation = source;
        notify(LocaleService.Get("PERFORMANCE_MONITOR_SCANNING"));
        string status;
        try
        {
            PerformanceDeviceScan scan = await PerformanceDevices.ScanAsync(source.Token);
            PerformanceTarget?[] found = new PerformanceTarget?[scan.Devices.Count];
            string?[] issues = new string?[found.Length];
            await EditorValidationBatch.ForEachFileAsync(Enumerable.Range(0, found.Length).ToArray(),
                async (index, cancellation) =>
                {
                    PerformanceDevice device = scan.Devices[index];
                    using CancellationTokenSource timeout = CancellationTokenSource.CreateLinkedTokenSource(cancellation);
                    timeout.CancelAfter(TimeSpan.FromSeconds(5));
                    try
                    {
                        await using PerformanceConnection connection =
                            await PerformanceConnection.OpenAsync(device, projectId, timeout.Token);
                        found[index] = await connection.IdentifyAsync(device, projectId, null, timeout.Token);
                    }
                    catch (Exception error) when (isConnectionError(error))
                    {
                        cancellation.ThrowIfCancellationRequested();
                        if (error is IOException and not EndOfStreamException && error.InnerException is null)
                            issues[index] = device.Name + " · " + error.Message;
                    }
                }, source.Token);
            source.Token.ThrowIfCancellationRequested();
            if (projectId != readProjectId())
                throw new InvalidDataException();
            Targets = found.OfType<PerformanceTarget>().ToArray();
            targetsExpireAt = Environment.TickCount64 + 60000;
            Diagnostics = scan.Diagnostics.Concat(issues.OfType<string>()).Distinct().ToArray();
            status = Targets.Count > 0
                ? string.Format(LocaleService.Get("PERFORMANCE_MONITOR_FOUND"), Targets.Count)
                : LocaleService.Get(found.Length == 0 ? "PERFORMANCE_MONITOR_NO_DEVICE" : "PERFORMANCE_MONITOR_NO_GAME");
        }
        catch (Exception error) when (isConnectionError(error))
        {
            status = LocaleService.Get("PERFORMANCE_MONITOR_SCAN_FAILED");
        }
        finally
        {
            operation = null;
        }
        notify(status);
        token.ThrowIfCancellationRequested();
    }

    internal async Task<AttachResult> AttachAsync(string targetId, CancellationToken token)
    {
        if (disposed || project.IsStandalone)
            return AttachResult.Stale;
        if (operation is not null)
            return AttachResult.Busy;
        PerformanceTarget? target = Targets.FirstOrDefault(item => item.Id == targetId);
        if (target is null || Environment.TickCount64 >= targetsExpireAt || target.ProjectId != readProjectId())
        {
            Targets = Targets.Where(item => item.Id != targetId).ToArray();
            notify(LocaleService.Get("PERFORMANCE_MONITOR_STALE"));
            return AttachResult.Stale;
        }
        using CancellationTokenSource timeout = CancellationTokenSource.CreateLinkedTokenSource(token);
        timeout.CancelAfter(TimeSpan.FromSeconds(6));
        operation = timeout;
        Diagnostics = [];
        notify(LocaleService.Get("PERFORMANCE_MONITOR_ATTACHING"));
        PerformanceConnection? pending = null;
        try
        {
            pending = await PerformanceConnection.OpenAsync(target.Device, target.ProjectId, timeout.Token);
            await pending.IdentifyAsync(target.Device, target.ProjectId, target, timeout.Token);
            timeout.Token.ThrowIfCancellationRequested();
            if (target.ProjectId != readProjectId())
                throw new InvalidDataException();
        }
        catch (Exception error) when (isConnectionError(error))
        {
            if (pending is not null)
                await pending.DisposeAsync();
            operation = null;
            Targets = Targets.Where(item => item.Id != target.Id).ToArray();
            bool occupied = error is PerformanceConnection.OccupiedException;
            notify(occupied ? error.Message : LocaleService.Get("PERFORMANCE_MONITOR_STALE"));
            token.ThrowIfCancellationRequested();
            return occupied ? AttachResult.Busy : AttachResult.Stale;
        }

        CancellationTokenSource source = new();
        operation = source;
        Current = target;
        Source = target;
        DroppedBatches = 0;
        SourceChanged?.Invoke();
        notify(LocaleService.Get("PERFORMANCE_MONITOR_CONNECTED"));
        receiving = receiveAsync(pending, source);
        return AttachResult.Attached;
    }

    private async Task receiveAsync(PerformanceConnection connection, CancellationTokenSource source)
    {
        try
        {
            await using (connection.ConfigureAwait(false))
            {
                while (!source.IsCancellationRequested)
                {
                    (PerformanceSample sample, ulong skipped, bool reset) =
                        await connection.ReadAsync(source.Token).ConfigureAwait(false);
                    await Dispatcher.UIThread.InvokeAsync(() =>
                    {
                        if (disposed || operation != source || source.IsCancellationRequested)
                            return;
                        DroppedBatches += skipped;
                        SampleReceived?.Invoke(sample, skipped > 0, reset);
                        if (skipped > 0)
                            notify(string.Format(LocaleService.Get("PERFORMANCE_MONITOR_DROPPED_BATCHES"), DroppedBatches));
                    }, DispatcherPriority.Background, source.Token);
                }
            }
        }
        catch (Exception error) when (isConnectionError(error))
        {
        }
        finally
        {
            await Dispatcher.UIThread.InvokeAsync(() =>
            {
                if (operation == source)
                {
                    operation = null;
                    Current = null;
                    Targets = [];
                    receiving = null;
                    notify(LocaleService.Get(source.IsCancellationRequested
                        ? "PERFORMANCE_MONITOR_DETACHED" : "PERFORMANCE_MONITOR_LOST"));
                }
                source.Dispose();
            });
        }
    }

    internal async Task DetachAsync()
    {
        if (receiving is not Task active)
            return;
        operation?.Cancel();
        await active;
    }

    internal void SelectLocal()
    {
        if (disposed || !IsRemote || operation is not null)
            return;
        Source = null;
        DroppedBatches = 0;
        SourceChanged?.Invoke();
        notify(LocaleService.Get("PERFORMANCE_MONITOR_LOCAL"));
    }

    public void Dispose()
    {
        disposed = true;
        operation?.Cancel();
    }
}
