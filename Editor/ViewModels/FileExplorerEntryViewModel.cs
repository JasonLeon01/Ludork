using Avalonia.Media;
using Avalonia.Media.Imaging;
using Avalonia.Threading;
using Ludork.Services;
using System;
using System.IO;
using System.Collections.Generic;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.ViewModels;

public sealed class FileExplorerEntryViewModel : ViewModelBase, IDisposable
{
    private readonly EditorThumbnailService thumbnails;
    private readonly ProjectAssetPaths assetPaths;
    private readonly BlueprintPreviewService previews;
    private readonly BlueprintPreviewSession blueprintPreview;
    private IImage placeholder;
    private bool image;
    private readonly Dictionary<object, (bool Visible, int Size)> presentations = [];
    private CancellationTokenSource? request;
    private EditorThumbnailLease? thumbnail;
    private IImage? icon;
    private long previewFrameRevision;
    private bool disposed;
    private bool isModified;
    private bool visible;
    private bool preload;
    private int presentationSize;
    private string? blueprintReference;
    private string? materialPath;
    private Bitmap? materialFrame;
    private string revision = string.Empty;
    private string relativePath;
    private int depth;
    private bool canExpand;
    private bool isExpanded;
    private double indentation;
    private Task<DataFileInfo?>? dataInfo;

    public FileExplorerEntryViewModel(string fullPath, bool isDirectory, IImage placeholder,
        EditorThumbnailService thumbnails, BlueprintPreviewService previews, ProjectAssetPaths assetPaths)
    {
        FullPath = fullPath;
        relativePath = Path.GetFileName(fullPath);
        IsDirectory = isDirectory;
        this.placeholder = placeholder;
        this.thumbnails = thumbnails;
        this.assetPaths = assetPaths;
        this.previews = previews;
        blueprintPreview = new BlueprintPreviewSession(previews);
        blueprintPreview.FrameChanged += onPreviewFrameChanged;
        icon = placeholder;
        image = Path.GetExtension(fullPath).ToLowerInvariant() is ".png" or ".jpg" or ".jpeg" or ".bmp" or ".gif" or ".webp";
    }

    public string FullPath { get; private set; }
    public string Name => Path.GetFileName(FullPath);
    public string RelativePath { get => relativePath; private set => SetProperty(ref relativePath, value); }
    public bool IsDirectory { get; }
    public int Depth { get => depth; private set => SetProperty(ref depth, value); }
    public bool CanExpand { get => canExpand; private set => SetProperty(ref canExpand, value); }
    public bool IsExpanded { get => isExpanded; private set => SetProperty(ref isExpanded, value); }
    public double Indentation { get => indentation; private set => SetProperty(ref indentation, value); }
    public IImage? Icon { get => icon; private set => SetProperty(ref icon, value); }
    public long PreviewFrameRevision { get => previewFrameRevision; private set => SetProperty(ref previewFrameRevision, value); }
    public bool IsModified { get => isModified; set => SetProperty(ref isModified, value); }

    public Task<DataFileInfo?> ReadInfoAsync(ProjectDataStore gameData) => dataInfo ??= gameData.TryLoadDataFileAsync(FullPath);

    public void UpdateHierarchy(int level, bool expandable, bool expanded, double zoom)
    {
        Depth = level;
        CanExpand = expandable;
        IsExpanded = expanded;
        UpdateIndentation(zoom);
    }

    public void UpdateIndentation(double zoom) => Indentation = Depth * 18 * zoom / 100;

    public void UpdatePath(string path, string? directory = null)
    {
        RelativePath = directory is null ? Path.GetFileName(path) : Path.GetRelativePath(directory, path).Replace('\\', '/');
        if (FullPath == path)
            return;
        FullPath = path;
        dataInfo = null;
        if (!IsDirectory)
        {
            image = Path.GetExtension(path).ToLowerInvariant() is ".png" or ".jpg" or ".jpeg" or ".bmp" or ".gif" or ".webp";
            placeholder = MediaFileThumbnail.GetPlaceholder(path);
        }
        OnPropertyChanged(nameof(FullPath));
        OnPropertyChanged(nameof(Name));
        releasePreview();
        materialPath = null;
        if (preload)
            startPreview();
    }

    public void UpdateSource(string version, string? reference, string? material = null)
    {
        if (revision == version && blueprintReference == reference && materialPath == material)
            return;
        releasePreview();
        revision = version;
        dataInfo = null;
        blueprintReference = reference;
        materialPath = material;
        if (preload)
            startPreview();
    }

    public void SetPresentation(object consumer, bool isVisible, bool shouldPreload, int pixelSize)
    {
        if (disposed)
            return;
        if (shouldPreload)
            presentations[consumer] = (isVisible, pixelSize);
        else
            presentations.Remove(consumer);
        visible = presentations.Values.Any(value => value.Visible);
        preload = presentations.Count > 0;
        pixelSize = presentations.Values.Select(value => value.Size).DefaultIfEmpty(pixelSize).Max();
        if (materialPath is null ? !preload || presentationSize != pixelSize : !visible)
            releasePreview();
        presentationSize = pixelSize;
        if (preload && request is null)
            startPreview();
        blueprintPreview.IsActive = visible;
    }

    public void Dispose()
    {
        if (disposed)
            return;
        disposed = true;
        presentations.Clear();
        releasePreview();
        blueprintPreview.FrameChanged -= onPreviewFrameChanged;
        blueprintPreview.Dispose();
    }

    private void startPreview()
    {
        if (IsDirectory || request is not null)
            return;
        if (materialPath is not null)
        {
            if (!visible)
                return;
            previews.Runtime.Changed += onRuntimeChanged;
            previews.Runtime.ResourcesInvalidated += onRuntimeChanged;
        }
        else if (!image && !MediaFileThumbnail.CanLoad(FullPath) && blueprintReference is null)
            return;
        request = new CancellationTokenSource();
        _ = loadPreviewAsync(request.Token);
    }

    private void onRuntimeChanged(object? sender, EventArgs args)
    {
        CancellationTokenSource? current = request;
        Dispatcher.UIThread.Post(() =>
        {
            if (current is null || current != request)
                return;
            releasePreview();
            startPreview();
        }, DispatcherPriority.Background);
    }

    private async Task loadPreviewAsync(CancellationToken token)
    {
        EditorThumbnailLease? loaded = null;
        try
        {
            if (materialPath is not null)
            {
                MaterialPreviewFrame frame = await previews.MaterialPreviews.GetThumbnailAsync(materialPath, token);
                token.ThrowIfCancellationRequested();
                materialFrame = Controls.PreviewFrameSurface.CreateBitmap(frame.Width, frame.Height, frame.Stride, frame.Pixels);
            }
            else if (image)
                loaded = await thumbnails.AcquireAsync(assetPaths.ResolveReadPath(FullPath), presentationSize, token);
            else if (MediaFileThumbnail.CanLoad(FullPath))
                loaded = await MediaFileThumbnail.AcquireAsync(thumbnails, assetPaths.ResolveReadPath(FullPath), presentationSize, token);
            else if (blueprintReference is not null)
            {
                blueprintPreview.IsActive = visible;
                await blueprintPreview.LoadAsync(blueprintReference, presentationSize, token);
            }
            token.ThrowIfCancellationRequested();
            thumbnail = loaded;
            loaded = null;
            updateFrame();
        }
        catch (OperationCanceledException)
        {
        }
        catch (Exception exception) when (PreviewHostConnection.IsProtocolException(exception)
            || exception is InvalidOperationException or ArgumentException or UnauthorizedAccessException)
        {
        }
        finally
        {
            loaded?.Dispose();
        }
    }

    private void releasePreview()
    {
        if (materialPath is not null && request is not null)
        {
            previews.Runtime.Changed -= onRuntimeChanged;
            previews.Runtime.ResourcesInvalidated -= onRuntimeChanged;
        }
        request?.Cancel();
        request?.Dispose();
        request = null;
        Icon = placeholder;
        materialFrame?.Dispose();
        materialFrame = null;
        thumbnail?.Dispose();
        thumbnail = null;
        blueprintPreview.Clear();
    }

    private void onPreviewFrameChanged(object? sender, EventArgs args)
    {
        updateFrame();
    }

    private void updateFrame()
    {
        if (disposed)
            return;
        Icon = materialFrame ?? blueprintPreview.Frame ?? thumbnail?.Bitmap ?? placeholder;
        PreviewFrameRevision++;
    }
}
