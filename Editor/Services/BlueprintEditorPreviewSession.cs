using Avalonia;
using Avalonia.Media.Imaging;
using Avalonia.Threading;
using System.Linq;
using System.Text.Json.Nodes;
using Ludork.Models;
using System;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

internal sealed class BlueprintEditorPreviewSession : IDisposable
{
    private readonly BlueprintPreviewService previews;
    private ActorPreviewLease? lease;
    private MapPreviewLease? components;
    private long componentRevision;
    private bool componentSceneDirty;
    private bool componentRefreshPending;
    private EditorThumbnailLease? thumbnail;
    private CancellationTokenSource? request;
    private ActorVisualDescriptor? publishedDescriptor;
    private ResolvedBlueprintClass? lastResolved;
    private bool descriptorPublished;
    private bool visible;
    private bool readOnly;
    private bool disposed;

    public BlueprintEditorPreviewSession(BlueprintPreviewService previews)
    {
        this.previews = previews;
        previews.Runtime.ResourcesInvalidated += onResourcesInvalidated;
        previews.MapPreviews.Invalidated += onSceneInvalidated;
    }

    public event EventHandler? FrameChanged;
    public string? Error => components?.Error is { Length: > 0 } error ? error
        : lease?.Descriptor.InstancedSprites is null ? null : lease.MaterialError;
    public Bitmap? Frame => Error is null ? components?.Frame ?? lease?.Frame ?? thumbnail?.Bitmap : null;

    public bool IsVisible
    {
        get => visible;
        set
        {
            visible = value;
            updateActivity();
        }
    }

    public bool IsReadOnly
    {
        get => readOnly;
        set
        {
            readOnly = value;
            updateActivity();
        }
    }

    public async Task RefreshAsync(ResolvedBlueprintClass resolved, bool suppressInvalidation)
    {
        if (disposed)
            return;
        lastResolved = resolved;
        request?.Cancel();
        request?.Dispose();
        request = new CancellationTokenSource();
        CancellationToken cancellationToken = request.Token;
        try
        {
            (EditorThumbnailLease? next, ActorVisualDescriptor? descriptor) =
                await previews.LoadPreviewAsync(resolved, resolved.ClassReference, 480, cancellationToken);
            if (disposed || cancellationToken.IsCancellationRequested)
            {
                next?.Dispose();
                return;
            }
            if (!suppressInvalidation && descriptorPublished && !Equals(publishedDescriptor, descriptor))
                previews.InvalidateVisuals();
            publishedDescriptor = descriptor;
            descriptorPublished = true;
            if (readOnly)
            {
                next?.Dispose();
                updateActivity();
                return;
            }
            if (resolved.ComponentsOfType("Engine.EmitterComponent").Any(item => JsonScalar.String(item.Value?["resource"]) is { Length: > 0 })
                || resolved.ComponentsOfType(BlueprintClassResolver.ChildActorType).Any(item => JsonScalar.String(item.Value?["className"]) is { Length: > 0 }))
            {
                if (components is null)
                {
                    components = previews.MapPreviews.AcquireComponentPreview();
                    components.FrameChanged += onFrameChanged;
                }
                componentSceneDirty = true;
                if (visible)
                    refreshComponentScene();
            }
            else
                releaseComponents();
            if (components is not null || descriptor is not { RequiresPreviewService: true })
                releaseLease();
            else if (lease is null)
            {
                lease = previews.ActorPreviews.Acquire(descriptor, 480, visible);
                lease.FrameChanged += onFrameChanged;
            }
            else
                lease.UpdateDescriptor(descriptor);
            updateActivity();
            EditorThumbnailLease? previous = thumbnail;
            thumbnail = next;
            FrameChanged?.Invoke(this, EventArgs.Empty);
            previous?.Dispose();
        }
        catch (OperationCanceledException) when (cancellationToken.IsCancellationRequested)
        {
        }
    }

    public void Dispose()
    {
        if (disposed)
            return;
        disposed = true;
        previews.Runtime.ResourcesInvalidated -= onResourcesInvalidated;
        previews.MapPreviews.Invalidated -= onSceneInvalidated;
        request?.Cancel();
        request?.Dispose();
        request = null;
        releaseLease();
        releaseComponents();
        thumbnail?.Dispose();
        thumbnail = null;
    }

    private void updateActivity()
    {
        bool active = !disposed && visible && !readOnly;
        if (components is not null)
        {
            components.IsActive = active && !componentSceneDirty;
            if (active && componentSceneDirty && !componentRefreshPending)
            {
                componentRefreshPending = true;
                Dispatcher.UIThread.Post(() =>
                {
                    componentRefreshPending = false;
                    refreshComponentScene();
                }, DispatcherPriority.Background);
            }
        }
        if (lease is not null)
            lease.IsActive = active;
    }

    private void onSceneInvalidated(object? sender, EventArgs args)
    {
        if (components is null || disposed)
            return;
        componentSceneDirty = true;
        updateActivity();
    }

    private void refreshComponentScene()
    {
        if (!componentSceneDirty || disposed || readOnly || !visible || components is null || lastResolved is null)
            return;
        componentSceneDirty = false;
        (JsonObject scene, Rect view) = previews.MapScenes.BuildComponentPreview(lastResolved);
        bool realtime = scene["sprites"]!.AsArray().OfType<JsonObject>().Any(sprite =>
            sprite["emitters"] is JsonArray { Count: > 0 }
            || JsonScalar.Bool(sprite, "animated") && JsonScalar.Int64(sprite["frameCount"]) > 1
            || JsonScalar.String(sprite["material"]) is { Length: > 0 }
            || JsonScalar.String(sprite[InstancedSpriteFields.Name]?["material"]) is { Length: > 0 });
        components.Request(scene, ++componentRevision, view, new PixelSize(480, 480),
            new MapPreviewOptions(Lit: scene["lights"] is JsonArray { Count: > 0 }, Realtime: realtime, ShowFog: false, ShowPanorama: false),
            sceneIdentity: lastResolved.ClassReference);
    }

    private async void onResourcesInvalidated(object? sender, EventArgs args)
    {
        if (lastResolved is not null)
            await RefreshAsync(lastResolved, true);
    }

    private void onFrameChanged(object? sender, EventArgs args)
    {
        if (!disposed)
            FrameChanged?.Invoke(this, args);
    }

    private void releaseComponents()
    {
        if (components is null)
            return;
        components.FrameChanged -= onFrameChanged;
        components.Dispose();
        components = null;
    }

    private void releaseLease()
    {
        if (lease is null)
            return;
        lease.FrameChanged -= onFrameChanged;
        lease.Dispose();
        lease = null;
    }
}
