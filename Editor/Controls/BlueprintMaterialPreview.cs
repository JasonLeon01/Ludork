using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Threading;
using Ludork.Services;
using System;
using System.Diagnostics;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Controls;

internal sealed class BlueprintMaterialPreview : Grid
{
    private static BlueprintMaterialPreview? playing;
    private readonly ProjectDataStore data;
    private readonly PreviewFrameSurface surface = new() { MinWidth = 0, MinHeight = 0 };
    private readonly TextBlock message = new()
    {
        HorizontalAlignment = HorizontalAlignment.Center,
        VerticalAlignment = VerticalAlignment.Center,
        TextWrapping = TextWrapping.Wrap,
        Foreground = EditorTheme.Brush("Error"),
    };
    private readonly bool thumbnail;
    private CancellationTokenSource? request;
    private BlueprintPreviewService? previews;
    private string path = string.Empty;
    private bool animate;

    public BlueprintMaterialPreview(ProjectDataStore data, bool thumbnail = false, bool square = false)
    {
        this.data = data;
        this.thumbnail = thumbnail;
        if (square && surface.Child is Image image)
            image.Stretch = Stretch.UniformToFill;
        Children.Add(surface);
        Children.Add(message);
        EffectiveViewportChanged += (_, _) =>
        {
            if (request is null && IsEffectivelyVisible)
                refresh();
        };
    }

    public void SetMaterial(string reference, bool animated = false)
    {
        if (reference == path && animate == animated)
            return;
        path = reference;
        animate = animated;
        refresh();
    }

    protected override void OnAttachedToVisualTree(VisualTreeAttachmentEventArgs args)
    {
        base.OnAttachedToVisualTree(args);
        previews = data.BlueprintPreviews;
        data.Documents.ContentChanged += onDocumentsChanged;
        if (previews is not null)
        {
            previews.Runtime.ResourcesInvalidated += onInvalidated;
            previews.Runtime.Changed += onInvalidated;
        }
        refresh();
    }

    protected override void OnDetachedFromVisualTree(VisualTreeAttachmentEventArgs args)
    {
        data.Documents.ContentChanged -= onDocumentsChanged;
        if (previews is not null)
        {
            previews.Runtime.ResourcesInvalidated -= onInvalidated;
            previews.Runtime.Changed -= onInvalidated;
        }
        previews = null;
        stop();
        base.OnDetachedFromVisualTree(args);
    }

    private void onDocumentsChanged(object? sender, EditorDocumentsChangedEventArgs args)
    {
        if (args.Reset || GameDataPath.TryGetMaterialKey(path, out string key)
            && args.Changes.Any(change => change.Section == "Materials" && (change.Key == key || change.PreviousKey == key)))
            onInvalidated(sender, args);
    }

    private void onInvalidated(object? sender, EventArgs args)
        => Dispatcher.UIThread.Post(refresh, DispatcherPriority.Background);

    private void stop()
    {
        request?.Cancel();
        request?.Dispose();
        request = null;
        if (ReferenceEquals(playing, this))
            playing = null;
        surface.Clear();
        message.Text = string.Empty;
    }

    private void refresh()
    {
        stop();
        if (path.Length == 0 || VisualRoot is null || !IsEffectivelyVisible || data.IsDisposed)
            return;
        if (previews is null)
        {
            showError(LocaleService.Get("UI_PREVIEW_UNAVAILABLE"));
            return;
        }
        if (animate)
        {
            playing?.stop();
            playing = this;
        }
        request = new CancellationTokenSource();
        _ = renderAsync(previews.MaterialPreviews, request.Token);
    }

    private async Task renderAsync(BlueprintMaterialPreviewService service, CancellationToken token)
    {
        Stopwatch clock = Stopwatch.StartNew();
        double time = 0;
        try
        {
            while (!token.IsCancellationRequested)
            {
                long start = clock.ElapsedMilliseconds;
                MaterialPreviewFrame frame = thumbnail ? await service.GetThumbnailAsync(path, token)
                    : await service.RenderAsync(path, time, token);
                token.ThrowIfCancellationRequested();
                surface.SetFrame(frame.Width, frame.Height, frame.Stride, frame.Pixels);
                if (!animate)
                    return;
                await Task.Delay((int)Math.Max(1, 100 - (clock.ElapsedMilliseconds - start)), token);
                time = clock.Elapsed.TotalSeconds;
            }
        }
        catch (OperationCanceledException)
        {
        }
        catch (Exception exception) when (PreviewHostConnection.IsProtocolException(exception)
            || exception is InvalidOperationException or ArgumentException or UnauthorizedAccessException)
        {
            if (!token.IsCancellationRequested)
                showError(exception.Message);
        }
    }

    private void showError(string error)
    {
        surface.Clear();
        message.Text = thumbnail ? "!" : error;
    }
}
