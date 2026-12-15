using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Media.Imaging;
using Avalonia.Threading;
using Ludork.Services;
using Ludork.Views;
using Ludork.Views.Utils;
using System;
using System.Collections.Generic;
using System.IO;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Controls;

internal sealed class ResourcePreview : Grid
{
    internal enum Kind { Asset, Material, Actor, Region }

    private readonly ResourcePreviewContext context;
    private readonly Kind kind;
    private readonly TextBox? summary;
    private readonly Border tile;
    private readonly Image image = new() { Stretch = Stretch.Uniform };
    private readonly Image enlarged = new() { Stretch = Stretch.Uniform };
    private readonly TextBlock status = new()
    {
        VerticalAlignment = VerticalAlignment.Center,
        HorizontalAlignment = HorizontalAlignment.Center,
    };
    private readonly TextBlock detail = new() { MaxWidth = 420, TextWrapping = TextWrapping.Wrap };
    private readonly StackPanel tip = new() { Spacing = 6 };
    private readonly Control checker = new BlueprintCheckerboard { IsVisible = false };
    private readonly Control largeImage;
    private readonly Button? play;
    private readonly BlueprintMaterialPreview? material;
    private readonly BlueprintMaterialPreview? largeMaterial;
    private ProjectDataStore data => context.Data;
    public string Reference { get; private set; } = string.Empty;
    private string description => kind == Kind.Region && crop is { } rect
        ? Reference + Environment.NewLine + $"(({rect.X}, {rect.Y}), ({rect.Width}, {rect.Height}))" : Reference;
    private string? file;
    private RectRangeSelection? crop;
    private Rect viewport;
    private Window? host;
    private CancellationTokenSource? request;
    private EditorThumbnailLease? lease;
    private ActorPreviewLease? actor;

    public ResourcePreview(ProjectDataStore data, Kind kind = Kind.Asset, bool compact = false, bool thumbnailOnly = false)
        : this(new ResourcePreviewContext(data, compact: compact), thumbnailOnly ? null : EditorInputs.CreateReadOnlyTextBox(), kind)
    {
    }

    public ResourcePreview(ResourcePreviewContext context, TextBox? summary, Kind kind)
    {
        this.context = context;
        this.summary = summary;
        this.kind = kind;
        int size = context.Compact ? 28 : 48;
        if (summary is not null)
        {
            ColumnDefinitions = new ColumnDefinitions("Auto,*,Auto");
            ColumnSpacing = 4;
        }
        Grid content = new() { Children = { checker, image } };
        if (kind == Kind.Material)
        {
            material = new BlueprintMaterialPreview(data, thumbnail: true);
            largeMaterial = new BlueprintMaterialPreview(data) { Width = 384, Height = 180 };
            content.Children.Add(material);
            tip.Children.Add(largeMaterial);
        }
        content.Children.Add(status);
        tile = new Border
        {
            Width = size, Height = size, ClipToBounds = true, Child = content,
            Background = EditorTheme.Brush("Canvas"), BorderBrush = EditorTheme.Brush("Border"),
            BorderThickness = new Thickness(1), CornerRadius = new CornerRadius(3),
        };
        tile.Tapped += async (_, args) =>
        {
            if (kind == Kind.Asset && file is not null && !MediaFileThumbnail.CanLoad(file))
            {
                args.Handled = true;
                await openAsync();
            }
        };
        Children.Add(tile);
        if (summary is not null)
        {
            summary.VerticalAlignment = VerticalAlignment.Center;
            SetColumn(summary, 1);
            Children.Add(summary);
            if (kind == Kind.Asset)
            {
                play = CreatePlayButton();
                play.IsVisible = false;
                play.Click += async (_, _) => await openAsync();
                SetColumn(play, 2);
                Children.Add(play);
            }
        }
        largeImage = new Grid
        {
            Width = 224, Height = 224, ClipToBounds = true, IsVisible = false,
            Children = { new BlueprintCheckerboard { CellSize = 10 }, enlarged },
        };
        tip.Children.Add(largeImage);
        tip.Children.Add(detail);
        ToolTip.SetShowOnDisabled(this, true);
        ToolTip.SetShowDelay(this, 350);
        EffectiveViewportChanged += (_, args) =>
        {
            viewport = args.EffectiveViewport;
            updateActivity();
        };
        PropertyChanged += (_, args) =>
        {
            if (args.Property == IsVisibleProperty)
                updateActivity();
        };
        SizeChanged += (_, _) => updateActivity();
    }

    internal static Button CreatePlayButton()
    {
        Button button = new()
        {
            Content = EditorIconView.CreateImage("EditorImage.Play", 14, 14),
            Width = 24, Height = EditorInputs.FieldMinHeight, Padding = new Thickness(0),
        };
        ToolTip.SetTip(button, LocaleService.Get("RUN_PLAY"));
        return button;
    }

    protected override Size MeasureOverride(Size availableSize)
    {
        double width = Math.Min(availableSize.Width, context.Compact ? 252 : 400);
        return base.MeasureOverride(new Size(width, availableSize.Height));
    }

    public void SetRegion(string reference, JsonNode? rectangle, bool zeroIsFull = false)
    {
        RectRangeSelection? region = rectangle is JsonArray { Count: >= 4 } values
            ? new RectRangeSelection(JsonScalar.IntegerFromText(values[0]), JsonScalar.IntegerFromText(values[1]),
                JsonScalar.IntegerFromText(values[2]), JsonScalar.IntegerFromText(values[3]))
            : null;
        bool visible = reference.Length != 0 && region.HasValue
            && !(zeroIsFull && region is { Width: 0, Height: 0 });
        SetReference(visible ? reference : string.Empty, region);
        IsVisible = visible;
    }

    public void SetReference(string value, RectRangeSelection? region = null)
    {
        if (value.Length > 0 && value == Reference && crop == region)
            return;
        release();
        Reference = value;
        crop = region;
        bool media = kind == Kind.Asset && MediaFileThumbnail.CanLoad(value);
        bool supported = value.Length == 0 || kind != Kind.Asset || media || FileSelectorDialog.IsImage(value);
        tile.IsVisible = supported;
        if (play is not null)
        {
            play.IsVisible = media;
            play.IsEnabled = false;
        }
        if (material is not null)
            material.IsVisible = value.Length != 0;
        if (summary is not null && kind != Kind.Region)
        {
            summary.Text = kind == Kind.Actor ? value[(value.LastIndexOf('.') + 1)..]
                : supported ? Path.GetFileName(value) : value;
            summary.PlaceholderText = supported ? LocaleService.Get("REFERENCE_NONE") : null;
        }
        detail.Text = description;
        ToolTip.SetTip(this, value.Length != 0 && supported ? tip : null);
        status.Text = "–";
        updateActivity();
    }

    protected override void OnAttachedToVisualTree(VisualTreeAttachmentEventArgs args)
    {
        base.OnAttachedToVisualTree(args);
        context.ActivityChanged += onActivityChanged;
        host = TopLevel.GetTopLevel(this) as Window;
        if (host is not null)
            host.PropertyChanged += onWindowChanged;
        updateActivity();
    }

    protected override void OnDetachedFromVisualTree(VisualTreeAttachmentEventArgs args)
    {
        context.ActivityChanged -= onActivityChanged;
        if (host is not null)
            host.PropertyChanged -= onWindowChanged;
        host = null;
        viewport = default;
        release();
        base.OnDetachedFromVisualTree(args);
    }

    private void onWindowChanged(object? sender, AvaloniaPropertyChangedEventArgs args)
    {
        if (args.Property == Window.WindowStateProperty || args.Property == IsVisibleProperty)
            updateActivity();
    }

    private void onActivityChanged(object? sender, EventArgs args) => updateActivity();

    private void updateActivity()
    {
        bool active = context.Active && tile.IsVisible && Reference.Length != 0 && VisualRoot is not null
            && !data.IsDisposed && MapPreviewService.IsVisible(this)
            && (context.IsNode || viewport.Intersects(new Rect(Bounds.Size)));
        if (!active)
        {
            release();
            return;
        }
        if (request is not null)
            return;
        request = new CancellationTokenSource();
        status.Text = string.Empty;
        detail.Text = description;
        if (material is not null)
        {
            material.SetMaterial(Reference);
            largeMaterial!.SetMaterial(Reference, animated: true);
            return;
        }
        if (kind == Kind.Actor && data.BlueprintPreviews is BlueprintPreviewService previews)
            previews.VisualsInvalidated += onInvalidated;
        else
        {
            data.Thumbnails.SourcesInvalidated += onSourcesInvalidated;
            data.AssetPaths.Changed += onInvalidated;
        }
        _ = loadAsync(request.Token);
    }

    private void onSourcesInvalidated(object? sender, IReadOnlySet<string> paths)
    {
        if (file is null || paths.Contains(file))
            onInvalidated(sender, EventArgs.Empty);
    }

    private void onInvalidated(object? sender, EventArgs args)
    {
        CancellationTokenSource? current = request;
        Dispatcher.UIThread.Post(() =>
        {
            if (current is null || current != request)
                return;
            release();
            updateActivity();
        }, DispatcherPriority.Background);
    }

    private async Task loadAsync(CancellationToken token)
    {
        try
        {
            if (kind == Kind.Actor)
            {
                if (data.BlueprintPreviews is not BlueprintPreviewService previews)
                {
                    showError();
                    return;
                }
                (EditorThumbnailLease? loaded, ActorVisualDescriptor? descriptor) =
                    await previews.LoadPreviewAsync(Reference, 224, token);
                if (token.IsCancellationRequested)
                {
                    loaded?.Dispose();
                    return;
                }
                lease = loaded;
                if (descriptor is null)
                {
                    showError();
                    return;
                }
                if (descriptor.RequiresPreviewService)
                {
                    actor = previews.ActorPreviews.AcquireStatic(descriptor, TimeSpan.Zero);
                    actor.FrameChanged += onActorFrame;
                }
                onActorFrame(null, EventArgs.Empty);
                return;
            }
            string path = Reference;
            string? resolved = await data.Thumbnails.ReadAsync(() => data.AssetPaths.TryResolveAsset(path, out string result)
                ? result : null, token);
            token.ThrowIfCancellationRequested();
            if (resolved is null)
            {
                showError();
                return;
            }
            file = resolved;
            bool media = MediaFileThumbnail.CanLoad(resolved);
            if (play is not null)
                play.IsEnabled = media;
            if (MediaFileTypes.IsAudio(resolved))
            {
                display(MediaFileThumbnail.GetPlaceholder(resolved), false);
                return;
            }
            EditorThumbnailLease? thumbnail = media
                ? await MediaFileThumbnail.AcquireAsync(data.Thumbnails, resolved, 224, token)
                : await data.Thumbnails.AcquireAsync(resolved, crop is null ? 224 : 0, token);
            if (token.IsCancellationRequested)
            {
                thumbnail?.Dispose();
                return;
            }
            lease = thumbnail;
            if (thumbnail is null)
            {
                if (media)
                    display(MediaFileThumbnail.GetPlaceholder(resolved), false);
                else
                    showError();
                return;
            }
            Bitmap bitmap = thumbnail.Bitmap;
            if (crop is RectRangeSelection rect)
            {
                if (rect.X < 0 || rect.Y < 0 || rect.Width < 1 || rect.Height < 1
                    || rect.X > bitmap.PixelSize.Width - rect.Width || rect.Y > bitmap.PixelSize.Height - rect.Height)
                {
                    showError();
                    return;
                }
                display(new CroppedBitmap { Source = bitmap, SourceRect = new PixelRect(rect.X, rect.Y, rect.Width, rect.Height) });
            }
            else
                display(bitmap);
        }
        catch (OperationCanceledException) when (token.IsCancellationRequested)
        {
        }
        catch (Exception exception) when (PreviewHostConnection.IsProtocolException(exception)
            || exception is ArgumentException or InvalidOperationException or UnauthorizedAccessException or NotSupportedException)
        {
            if (!token.IsCancellationRequested)
                showError(exception.Message);
        }
    }

    private void onActorFrame(object? sender, EventArgs args)
    {
        if (actor?.MaterialError is string error)
            showError(error);
        else if ((actor?.Frame ?? lease?.Bitmap) is Bitmap bitmap)
            display(bitmap);
    }

    private void display(IImage? source, bool enlarge = true)
    {
        image.Source = source;
        checker.IsVisible = source is not null && enlarge;
        largeImage.IsVisible = checker.IsVisible;
        enlarged.Source = largeImage.IsVisible ? source : null;
        if (source is not null)
        {
            status.Text = string.Empty;
            detail.Text = description;
        }
    }

    private void showError(string? message = null)
    {
        display(null);
        status.Text = "!";
        detail.Text = description + Environment.NewLine + (message ?? LocaleService.Get("RESOURCE_PREVIEW_FAILED"));
    }

    private async Task openAsync()
    {
        if (file is null || TopLevel.GetTopLevel(this) is not Window owner)
            return;
        using IDisposable? interaction = BlueprintVariableForm.BeginInteraction(this);
        await new FilePreviewDialog(file, data.Thumbnails).ShowDialog(owner);
    }

    private void release()
    {
        if (request is null)
            return;
        ToolTip.SetIsOpen(this, false);
        request.Cancel();
        request.Dispose();
        request = null;
        material?.SetMaterial(string.Empty);
        largeMaterial?.SetMaterial(string.Empty);
        if (data.BlueprintPreviews is BlueprintPreviewService previews)
            previews.VisualsInvalidated -= onInvalidated;
        data.Thumbnails.SourcesInvalidated -= onSourcesInvalidated;
        data.AssetPaths.Changed -= onInvalidated;
        display(null);
        if (actor is not null)
        {
            actor.FrameChanged -= onActorFrame;
            actor.Dispose();
            actor = null;
        }
        lease?.Dispose();
        lease = null;
        file = null;
        if (play is not null)
            play.IsEnabled = false;
    }
}
