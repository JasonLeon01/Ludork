using Avalonia;
using Avalonia.Media.Imaging;
using Avalonia.Threading;
using Ludork.Plugin.Abstractions;
using Ludork.Plugin.Avalonia;
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

public sealed record ActorVisualDescriptor(
    string BlueprintReference,
    string TexturePath,
    PixelSize TextureSize,
    PixelRect BaseTextureRect,
    string Material,
    JsonObject MaterialParameters,
    Vector Translation,
    Vector Scale,
    Vector Origin,
    double Rotation,
    bool Visible,
    bool IsCharacter,
    bool Animated,
    double SwitchInterval,
    int FrameCount)
{
    public SurfaceProperties SurfaceProperties { get; init; } = SurfaceProperties.Default;
    internal InstancedSpriteVisual? InstancedSprites { get; init; }
    internal bool CanAnimateInstances => InstancedSprites is not null && Animated && FrameCount > 1 && BaseTextureRect.Width > 0
        && TextureSize.Width == BaseTextureRect.Width * FrameCount && BaseTextureRect.X % BaseTextureRect.Width == 0;
    public double MapPreviewOpacity => Visible ? 1.0 : 0.25;
    public bool RequiresRealtimePreview => Animated || Material.Length != 0 || InstancedSprites?.HasMaterial == true;
    public bool RequiresNativePreview => InstancedSprites is not null || Material.Length != 0 || SurfaceProperties != SurfaceProperties.Default;
    public bool RequiresPreviewService => Animated || RequiresNativePreview;

    public PixelRect GetTextureRect(TimeSpan elapsed)
    {
        if (!Animated || FrameCount <= 1)
            return BaseTextureRect;
        int frame = (int)(elapsed.TotalSeconds / Math.Max(0.001, SwitchInterval)) % FrameCount;
        int x = (BaseTextureRect.X + frame * BaseTextureRect.Width) % TextureSize.Width;
        return new PixelRect(x, BaseTextureRect.Y, BaseTextureRect.Width, BaseTextureRect.Height);
    }
}

public sealed record ActorPreviewAtlasItem(
    string Id,
    int Page,
    PixelRect Rect,
    Vector Offset,
    bool MaterialError,
    string Error);

public sealed record ActorPreviewBatchFrame(
    long Generation,
    IReadOnlyList<PreviewFramePixels> Pages,
    IReadOnlyList<ActorPreviewAtlasItem> Items);

public sealed partial class ActorPreviewService : IDisposable
{
    private const int MaximumSourceTextures = 128;
    private const long MaximumSourceTextureBytes = 128L * 1024L * 1024L;
    private readonly PreviewHostConnection connection;
    private readonly string projectPath;
    private readonly ProjectAssetPaths assetPaths;
    private readonly EditorThumbnailService thumbnails;
    private readonly Dictionary<string, SourceLoad> sourceLoads = new(StringComparer.Ordinal);
    private readonly Dictionary<string, TimeSpan> sourceFailures = new(StringComparer.Ordinal);
    private readonly Dictionary<ActorPreviewLease, FallbackLoad> fallbackLoads = [];
    private readonly DispatcherTimer timer;
    private readonly Stopwatch clock = Stopwatch.StartNew();
    private readonly CancellationTokenSource lifetime = new();
    private readonly HashSet<ActorPreviewLease> leases = [];
    private readonly Dictionary<string, CachedSourceTexture> sourceTextures = new(StringComparer.Ordinal);
    private readonly HashSet<WriteableBitmap> retiredAtlasPages = [];
    private List<WriteableBitmap> atlasPages = [];
    private long generation;
    private long sourceTextureAccessOrder;
    private long sourceTextureBytes;
    private bool inFlight;
    private bool refreshPending;
    private bool disposed;
    private Task? renderTask;
    private DateTime nextConnectionAttempt = DateTime.MinValue;

    public ActorPreviewService(PreviewRuntimeService runtime, EditorThumbnailService thumbnails, ProjectAssetPaths assetPaths)
    {
        this.thumbnails = thumbnails;
        this.assetPaths = assetPaths;
        projectPath = runtime.ProjectPath;
        connection = new PreviewHostConnection(runtime);
        connection.StateChanged += onConnectionStateChanged;
        timer = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(1000.0 / 30.0) };
        timer.Tick += onTimerTick;
    }

    public Func<JsonObject>? MaterialSnapshots { get; set; }

    public event EventHandler? StatusChanged;

    public TimeSpan Elapsed => clock.Elapsed;
    public bool IsAvailable => connection.IsReady && connection.Capabilities.Contains("actor");
    public string StatusMessage => connection.IsReady && !connection.Capabilities.Contains("actor")
        ? "PreviewHost does not support actor preview."
        : connection.StatusMessage;

    public ActorPreviewLease Acquire(ActorVisualDescriptor descriptor)
    {
        return Acquire(descriptor, 0, true);
    }

    public ActorPreviewLease Acquire(ActorVisualDescriptor descriptor, int presentationSize)
    {
        return Acquire(descriptor, presentationSize, true);
    }

    public ActorPreviewLease Acquire(
        ActorVisualDescriptor descriptor,
        int presentationSize,
        bool active)
    {
        return acquire(descriptor, presentationSize, active, null);
    }

    internal ActorPreviewLease AcquireStatic(ActorVisualDescriptor descriptor, TimeSpan elapsed)
    {
        return acquire(descriptor, 0, true, elapsed);
    }

    private ActorPreviewLease acquire(
        ActorVisualDescriptor descriptor,
        int presentationSize,
        bool active,
        TimeSpan? staticTime)
    {
        ObjectDisposedException.ThrowIf(disposed, this);
        ActorPreviewLease lease = new(this, descriptor, presentationSize, active, staticTime);
        leases.Add(lease);
        if (active && !lease.UsesAtlas)
        {
            PixelRect textureRect = lease.getTextureRect(clock.Elapsed);
            if (staticTime is null || !descriptor.RequiresNativePreview)
                updateFallback(lease, textureRect, forceSourceValidation: true);
        }
        ensureTimerState();
        if (active)
            Refresh();
        return lease;
    }

    public void Refresh()
    {
        if (disposed)
            return;
        ensureTimerState();
        if (inFlight)
        {
            refreshPending = true;
            return;
        }
        queueRender();
    }

    public void Dispose()
    {
        if (disposed)
            return;
        disposed = true;
        lifetime.Cancel();
        Task? pendingRender = renderTask;
        timer.Stop();
        timer.Tick -= onTimerTick;
        connection.StateChanged -= onConnectionStateChanged;
        foreach (ActorPreviewLease lease in leases.ToArray())
            lease.Dispose();
        leases.Clear();
        sourceTextures.Clear();
        sourceFailures.Clear();
        sourceTextureBytes = 0;
        foreach (WriteableBitmap page in atlasPages)
            page.Dispose();
        atlasPages.Clear();
        foreach (WriteableBitmap page in retiredAtlasPages)
            page.Dispose();
        retiredAtlasPages.Clear();
        connection.Dispose();
        if (pendingRender is null || pendingRender.IsCompleted)
        {
            lifetime.Dispose();
        }
        else
        {
            _ = pendingRender.ContinueWith(
                _ => lifetime.Dispose(),
                CancellationToken.None,
                TaskContinuationOptions.ExecuteSynchronously,
                TaskScheduler.Default);
        }
    }

    internal void release(ActorPreviewLease lease)
    {
        cancelFallback(lease);
        leases.Remove(lease);
        ensureTimerState();
    }

    internal void onLeaseActivityChanged(ActorPreviewLease lease)
    {
        if (!lease.IsActive)
            cancelFallback(lease);
        if (lease.UsesAtlas)
            lease.clearFrame(lease.getTextureRect(clock.Elapsed));
        ensureTimerState();
        Refresh();
    }

    internal void onLeaseDescriptorChanged(ActorPreviewLease lease)
    {
        cancelFallback(lease);
        PixelRect textureRect = lease.getTextureRect(clock.Elapsed);
        if (lease.UsesAtlas)
            lease.clearFrame(textureRect);
        else if (lease.IsActive && (!lease.IsStatic || !lease.Descriptor.RequiresNativePreview))
            updateFallback(lease, textureRect, forceSourceValidation: true);
        ensureTimerState();
        Refresh();
    }

    private void onTimerTick(object? sender, EventArgs args)
    {
        Refresh();
    }

    private void queueRender()
    {
        if (!disposed)
            renderTask = renderNextFrameAsync();
    }

    private async Task renderNextFrameAsync()
    {
        if (disposed || inFlight)
            return;
        List<ActorPreviewLease> active = leases.Where(lease => lease.IsActive && !lease.IsDisposed).ToList();
        if (active.Count == 0)
            return;
        inFlight = true;
        List<ActorPreviewLease> realtimeNative = [];
        List<ActorPreviewLease> staticNative = [];
        CancellationToken cancellationToken = lifetime.Token;
        try
        {
            TimeSpan elapsed = clock.Elapsed;
            foreach (ActorPreviewLease lease in active)
            {
                PixelRect textureRect = lease.getTextureRect(elapsed);
                if (lease.Descriptor.RequiresNativePreview)
                {
                    if (!lease.IsStatic)
                        realtimeNative.Add(lease);
                    else if (lease.NeedsNativeRender)
                        staticNative.Add(lease);
                }
                else if (lease.RenderedTextureRect != textureRect)
                    updateFallback(lease, textureRect);
            }
            if (realtimeNative.Count == 0 && staticNative.Count == 0)
                return;
            if (!IsAvailable && DateTime.UtcNow >= nextConnectionAttempt)
            {
                nextConnectionAttempt = DateTime.UtcNow.AddSeconds(1);
                await connection.StartAsync(cancellationToken);
            }
            if (disposed || cancellationToken.IsCancellationRequested)
                return;
            if (!IsAvailable)
            {
                foreach (ActorPreviewLease lease in realtimeNative.Concat(staticNative))
                    publishUnavailableFallback(lease, elapsed);
                return;
            }
            if (!connection.Capabilities.Contains(InstancedSpriteFields.PreviewCapability))
            {
                bool unsupported(ActorPreviewLease lease)
                {
                    if (lease.Descriptor.InstancedSprites is null)
                        return false;
                    cancelFallback(lease);
                    lease.clearFrame(lease.getTextureRect(elapsed), LocaleService.Get("SPRITE_INSTANCE_PREVIEW_UNAVAILABLE"));
                    return true;
                }
                realtimeNative.RemoveAll(unsupported);
                staticNative.RemoveAll(unsupported);
            }
            foreach (IGrouping<TimeSpan?, ActorPreviewLease> group in staticNative.GroupBy(lease => lease.StaticTime))
            {
                List<ActorPreviewLease> snapshots = group.ToList();
                TimeSpan snapshotTime = group.Key!.Value;
                ActorPreviewBatchFrame? staticFrame = await requestFrameAsync(
                    snapshots,
                    snapshotTime,
                    cancellationToken);
                if (!disposed && !cancellationToken.IsCancellationRequested && IsAvailable && staticFrame is not null)
                    publishFrame(staticFrame, snapshots, snapshotTime);
            }
            if (realtimeNative.Count != 0)
            {
                ActorPreviewBatchFrame? realtimeFrame = await requestFrameAsync(
                    realtimeNative,
                    elapsed,
                    cancellationToken);
                if (!disposed && !cancellationToken.IsCancellationRequested && IsAvailable && realtimeFrame is not null)
                    publishFrame(realtimeFrame, realtimeNative, elapsed);
            }
        }
        catch (OperationCanceledException) when (cancellationToken.IsCancellationRequested)
        {
        }
        catch (Exception exception) when (PreviewHostConnection.IsProtocolException(exception))
        {
            if (disposed)
                return;
            TimeSpan elapsed = clock.Elapsed;
            foreach (ActorPreviewLease lease in realtimeNative.Concat(staticNative))
                publishUnavailableFallback(lease, elapsed);
            StatusChanged?.Invoke(this, EventArgs.Empty);
        }
        finally
        {
            inFlight = false;
            if (!disposed && refreshPending)
            {
                refreshPending = false;
                queueRender();
            }
        }
    }

    private bool updateFallback(
        ActorPreviewLease lease,
        PixelRect textureRect,
        string? materialError = null,
        bool nativeRenderPending = false,
        bool forceSourceValidation = false)
    {
        if (disposed || lease.IsDisposed || !lease.IsActive)
            return false;
        if (lease.UsesAtlas || lease.Descriptor.TexturePath.Length == 0)
        {
            lease.clearFrame(textureRect);
            return false;
        }
        if (fallbackLoads.TryGetValue(lease, out FallbackLoad? pending))
        {
            pending.MaterialError = materialError ?? pending.MaterialError;
            pending.NativeRenderPending |= nativeRenderPending;
        }
        else
        {
            FallbackLoad request = new(CancellationTokenSource.CreateLinkedTokenSource(lifetime.Token), materialError, nativeRenderPending);
            fallbackLoads.Add(lease, request);
            prepareFallback(lease, lease.Descriptor, forceSourceValidation, request);
        }
        return true;
    }

    private async void prepareFallback(ActorPreviewLease lease, ActorVisualDescriptor descriptor,
        bool forceSourceValidation, FallbackLoad request)
    {
        CancellationToken token = request.Cancellation.Token;
        WriteableBitmap? frame = null;
        long publicationRevision = lease.PublicationRevision;
        try
        {
            SourceTexture? source = await getSourceTextureAsync(descriptor.TexturePath, forceSourceValidation, token);
            token.ThrowIfCancellationRequested();
            if (!canPublishFallback(lease, descriptor, publicationRevision, token))
                return;
            PixelRect textureRect = lease.getTextureRect(clock.Elapsed);
            if (source is null || textureRect.X < 0 || textureRect.Y < 0 || textureRect.Width <= 0 || textureRect.Height <= 0
                || textureRect.Right > source.Width || textureRect.Bottom > source.Height)
            {
                if (request.MaterialError is not null || request.NativeRenderPending)
                    lease.clearFrame(textureRect, request.MaterialError, request.NativeRenderPending);
                return;
            }
            frame = await Task.Run(() =>
            {
                byte[] pixels = source.Copy(textureRect, descriptor.SurfaceProperties, token);
                return lease.PrepareFallback(pixels, textureRect.Width, textureRect.Height, descriptor, token);
            }, token);
            token.ThrowIfCancellationRequested();
            if (!canPublishFallback(lease, descriptor, publicationRevision, token))
                return;
            lease.PublishFallback(frame, textureRect, request.MaterialError);
            frame = null;
            if (request.NativeRenderPending)
                lease.markNativeRenderDirty();
        }
        catch (OperationCanceledException) when (token.IsCancellationRequested)
        {
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException
            or ArgumentException or NotSupportedException or System.Runtime.InteropServices.ExternalException)
        {
            if (canPublishFallback(lease, descriptor, publicationRevision, token))
                lease.clearFrame(lease.getTextureRect(clock.Elapsed), request.MaterialError, request.NativeRenderPending);
        }
        finally
        {
            frame?.Dispose();
            if (fallbackLoads.TryGetValue(lease, out FallbackLoad? current) && ReferenceEquals(current, request))
                fallbackLoads.Remove(lease);
            request.Cancellation.Dispose();
        }
    }

    private void cancelFallback(ActorPreviewLease lease)
    {
        if (fallbackLoads.Remove(lease, out FallbackLoad? request))
            request.Cancellation.Cancel();
    }

    private bool canPublishFallback(ActorPreviewLease lease, ActorVisualDescriptor descriptor,
        long revision, CancellationToken cancellationToken)
    {
        return !disposed && !cancellationToken.IsCancellationRequested && !lease.IsDisposed && lease.IsActive
            && lease.Descriptor == descriptor && lease.PublicationRevision == revision;
    }

    private sealed class FallbackLoad(CancellationTokenSource cancellation, string? materialError, bool nativeRenderPending)
    {
        public CancellationTokenSource Cancellation { get; } = cancellation;
        public string? MaterialError { get; set; } = materialError;
        public bool NativeRenderPending { get; set; } = nativeRenderPending;
    }

    private void publishUnavailableFallback(ActorPreviewLease lease, TimeSpan elapsed)
    {
        PixelRect textureRect = lease.getTextureRect(elapsed);
        if (lease.IsStatic && lease.Descriptor.RequiresNativePreview)
        {
            if (lease.Frame is not null)
            {
                lease.markNativeRenderDirty();
                return;
            }
            string message = string.IsNullOrWhiteSpace(StatusMessage)
                ? lease.MaterialError ?? "Actor shader preview is unavailable."
                : StatusMessage;
            if (!updateFallback(lease, textureRect, message, true))
                lease.clearFrame(textureRect, message, true);
            return;
        }
        if (lease.RenderedTextureRect != textureRect)
            updateFallback(lease, textureRect);
    }

    private void ensureTimerState()
    {
        bool realtime = !disposed && leases.Any(lease => lease.IsActive && !lease.IsDisposed
            && !lease.IsStatic
            && (lease.Descriptor.Animated || IsAvailable && lease.Descriptor.RequiresRealtimePreview));
        bool retryConnection = !disposed && !IsAvailable
            && leases.Any(lease => lease.IsActive && !lease.IsDisposed
                && lease.Descriptor.RequiresNativePreview
                && (!lease.IsStatic || lease.NeedsNativeRender));
        bool shouldRun = realtime || retryConnection;
        timer.Interval = realtime
            ? TimeSpan.FromMilliseconds(1000.0 / 30.0)
            : TimeSpan.FromSeconds(1);
        if (shouldRun && !timer.IsEnabled)
            timer.Start();
        else if (!shouldRun && timer.IsEnabled)
            timer.Stop();
    }

    private void onConnectionStateChanged(object? sender, EventArgs args)
    {
        if (disposed)
            return;
        if (!Dispatcher.UIThread.CheckAccess())
        {
            Dispatcher.UIThread.Post(() => onConnectionStateChanged(sender, args));
            return;
        }
        if (!IsAvailable)
        {
            nextConnectionAttempt = DateTime.MinValue;
            TimeSpan elapsed = clock.Elapsed;
            foreach (ActorPreviewLease lease in leases.Where(lease => lease.IsActive && !lease.IsDisposed
                && lease.Descriptor.RequiresNativePreview))
            {
                lease.markNativeRenderDirty();
                publishUnavailableFallback(lease, elapsed);
            }
        }
        else
        {
            bool refreshStatic = false;
            foreach (ActorPreviewLease lease in leases.Where(lease => lease.IsActive && !lease.IsDisposed
                && lease.Descriptor.RequiresNativePreview && (lease.IsStatic || !lease.Descriptor.RequiresRealtimePreview)))
            {
                lease.markNativeRenderDirty();
                refreshStatic = true;
            }
            if (refreshStatic)
                Refresh();
        }
        ensureTimerState();
        StatusChanged?.Invoke(this, EventArgs.Empty);
    }

    private static string createRequestId(ActorVisualDescriptor descriptor, PixelRect rect)
    {
        return string.Join("|",
            descriptor.TexturePath,
            rect.X.ToString(CultureInfo.InvariantCulture),
            rect.Y.ToString(CultureInfo.InvariantCulture),
            rect.Width.ToString(CultureInfo.InvariantCulture),
            rect.Height.ToString(CultureInfo.InvariantCulture),
            descriptor.SurfaceProperties.Hue.ToString(CultureInfo.InvariantCulture),
            descriptor.SurfaceProperties.Opacity.ToString(CultureInfo.InvariantCulture),
            descriptor.SurfaceProperties.LightBlock.ToString(CultureInfo.InvariantCulture),
            descriptor.SurfaceProperties.LightingWeight.ToString(CultureInfo.InvariantCulture),
            descriptor.Material,
            descriptor.MaterialParameters.ToJsonString(),
            descriptor.CanAnimateInstances ? FormattableString.Invariant($"{descriptor.FrameCount}:{descriptor.BaseTextureRect.X}") : "",
            descriptor.InstancedSprites?.Fingerprint);
    }
}
