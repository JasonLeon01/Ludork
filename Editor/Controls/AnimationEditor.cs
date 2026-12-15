using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Media.Imaging;
using Avalonia.Threading;
using Avalonia.VisualTree;
using Ludork.Services;
using Ludork.Models;
using Ludork.Views;
using Ludork.Views.Utils;
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;
using EditorZoomInput = Ludork.Plugin.Avalonia.EditorZoomInput;
using InputKey = Avalonia.Input.Key;

namespace Ludork.Controls;

public sealed class AnimationEditor : UserControl
{
    private const double AssetMarqueeThreshold = 4;
    private readonly ProjectDataStore gameData;
    private readonly EditorDocument? resourceDocument;
    private readonly string initialKey;
    private string key => resourceDocument?.Key ?? initialKey;
    private readonly TextBox nameBox = EditorInputs.CreateEditableTextBox();
    private readonly ComboBox fpsBox = new();
    private readonly Grid assetGrid = new();
    private readonly Grid assetSelectionSurface = new();
    private readonly Border assetSelectionBox = new();
    private readonly HashSet<int> assetSelectionBeforeMarquee = [];
    private readonly HashSet<int> selectedAssetIndexes = [];
    private int assetSelectionAnchor = -1;
    private Point assetMarqueeStart;
    private bool assetMarqueePending;
    private bool assetMarqueeActive;
    private bool assetMarqueeAdditive;
    private bool assetMarqueeToggle;
    private readonly CheckBox flipX = new() { Content = "Flip X" };
    private readonly TextBox startTime = EditorInputs.CreateEditableTextBox();
    private readonly TextBox startX = EditorInputs.CreateEditableTextBox();
    private readonly TextBox startY = EditorInputs.CreateEditableTextBox();
    private readonly TextBox startRotation = EditorInputs.CreateEditableTextBox();
    private readonly TextBox startScaleX = EditorInputs.CreateEditableTextBox();
    private readonly TextBox startScaleY = EditorInputs.CreateEditableTextBox();
    private readonly TextBox endTime = EditorInputs.CreateEditableTextBox();
    private readonly TextBox endX = EditorInputs.CreateEditableTextBox();
    private readonly TextBox endY = EditorInputs.CreateEditableTextBox();
    private readonly TextBox endRotation = EditorInputs.CreateEditableTextBox();
    private readonly TextBox endScaleX = EditorInputs.CreateEditableTextBox();
    private readonly TextBox endScaleY = EditorInputs.CreateEditableTextBox();
    private readonly AnimationTimelineIndex timelineIndex = new();
    private readonly HashSet<(int Track, int Segment)> activeSounds = [];
    private readonly List<(int Track, int Segment)> completedSounds = [];
    private readonly AnimationPreview preview;
    private readonly AnimationTimeline timeline;
    private readonly Slider zoomSlider = new()
    {
        Minimum = 20,
        Maximum = 500,
        Value = 100,
        Width = 120,
    };
    private readonly DispatcherTimer playbackTimer = new();
    private readonly Stopwatch playbackClock = new();
    private readonly Dictionary<(int Track, int Segment), IAnimationAudioPlayback> soundPlayers = [];
    private Button? playbackButton;
    private JsonObject data;
    private int selectedTrack = -1;
    private int selectedSegment = -1;
    private bool loadingInspector;
    private bool isPlaying;
    private bool attached;
    private bool committing;
    private long documentRevision;
    private string[] displayedAssets = [];
    private CancellationTokenSource? assetRequest;
    private readonly List<EditorThumbnailLease> assetLeases = [];
    private bool updatingZoomSlider;
    private static (int Track, JsonObject Segment)? segmentClipboard;

    public AnimationEditor(ProjectDataStore gameData, string key, JsonObject data)
    {
        this.gameData = gameData;
        initialKey = key;
        resourceDocument = gameData.GetDocument("Animations", key);
        this.data = (JsonObject)data.DeepClone();
        documentRevision = resourceDocument?.Revision ?? 0;

        preview = new AnimationPreview(gameData, () => this.data, timelineIndex, resourceDocument);
        timeline = new AnimationTimeline(gameData, () => this.data, timelineIndex, resourceDocument);
        preview.SegmentSelected += selectSingleSegment;
        preview.SegmentChanged += onSegmentChanged;
        timeline.SegmentSelected += selectSegment;
        timeline.SegmentChanged += onSegmentChanged;
        timeline.TimeTagChanged += commit;
        timeline.TimeTagRenameRequested += index => _ = renameTimeTag(index);
        timeline.ZoomChanged += onTimelineZoomChanged;
        timeline.TimeChanged += time =>
        {
            preview.CurrentTime = time;
            preview.Refresh();
        };
        playbackTimer.Interval = TimeSpan.FromMilliseconds(1000.0 / 60.0);
        playbackTimer.Tick += (_, _) => advancePlayback();
        AddHandler(KeyDownEvent, onEditorKeyDown, RoutingStrategies.Tunnel);

        buildLayout();
        refreshEditor();
    }

    protected override void OnAttachedToVisualTree(VisualTreeAttachmentEventArgs args)
    {
        base.OnAttachedToVisualTree(args);
        attached = true;
        gameData.DataReloaded += onAssetsReloaded;
        gameData.Thumbnails.SourcesInvalidated += onSourcesInvalidated;
        if (resourceDocument is not null)
        {
            resourceDocument.Changed += onDocumentChanged;
            if (documentRevision != resourceDocument.Revision && resourceDocument.Data is JsonObject current)
            {
                data = current;
                documentRevision = resourceDocument.Revision;
                refreshEditor();
            }
        }
        refreshAssets();
    }

    protected override void OnDetachedFromVisualTree(VisualTreeAttachmentEventArgs args)
    {
        gameData.BreakHistoryGesture();
        attached = false;
        stopPlayback();
        releaseAssets();
        preview.Dispose();
        gameData.DataReloaded -= onAssetsReloaded;
        gameData.Thumbnails.SourcesInvalidated -= onSourcesInvalidated;
        if (resourceDocument is not null)
            resourceDocument.Changed -= onDocumentChanged;
        base.OnDetachedFromVisualTree(args);
    }

    private void onDocumentChanged(object? sender, EventArgs args)
    {
        if (committing || resourceDocument is null || documentRevision == resourceDocument.Revision
            || resourceDocument.LastChange is not EditorDocumentLiveChange change || ReferenceEquals(change.Origin, this))
            return;
        documentRevision = resourceDocument.Revision;
        if (change.Edits is IReadOnlyList<JsonDataEdit> edits)
        {
            foreach (JsonDataEdit edit in edits)
                edit.Apply(data);
        }
        else if (resourceDocument.Data is JsonObject current)
            data = current;
        else
            return;
        refreshEditor();
    }

    public event EventHandler? Modified;

    public string Key => key;

    public void Reload(JsonObject nextData)
    {
        data = (JsonObject)nextData.DeepClone();
        selectedTrack = -1;
        selectedSegment = -1;
        timeline.SetSegmentSelection(-1, -1);
        timeline.ClearTimeTagSelection();
        preview.SelectedTrack = -1;
        preview.SelectedSegment = -1;
        selectedAssetIndexes.Clear();
        assetSelectionAnchor = -1;
        refreshEditor();
    }

    private void buildLayout()
    {
        Grid root = new()
        {
            ColumnDefinitions = new ColumnDefinitions("350,*"),
            ColumnSpacing = 8,
            Margin = new Thickness(8),
        };

        ScrollViewer leftScroll = new() { VerticalScrollBarVisibility = ScrollBarVisibility.Auto };
        StackPanel left = new() { Spacing = 6 };
        leftScroll.Content = left;
        root.Children.Add(leftScroll);

        left.Children.Add(new TextBlock { Text = LocaleService.Get("ANIMATION_NAME") });
        nameBox.PropertyChanged += (_, args) =>
        {
            if (args.Property != TextBox.TextProperty || loadingInspector)
                return;
            string value = nameBox.Text ?? string.Empty;
            if (string.Equals(data["name"]?.GetValue<string>() ?? key, value, StringComparison.Ordinal))
                return;
            data["name"] = value;
            commitFields(data, "name");
        };
        left.Children.Add(nameBox);

        left.Children.Add(new TextBlock { Text = LocaleService.Get("FRAME_RATE") });
        fpsBox.ItemsSource = new[] { "30", "60" };
        fpsBox.SelectionChanged += (_, _) =>
        {
            if (loadingInspector || fpsBox.SelectedItem is not string value || !int.TryParse(value, out int frameRate) || frameRate == this.frameRate())
                return;
            data["frameRate"] = frameRate;
            timeline.Refresh();
            commitFields(data, "frameRate");
        };
        left.Children.Add(fpsBox);

        left.Children.Add(new TextBlock { Text = LocaleService.Get("ASSETS") });

        assetGrid.HorizontalAlignment = HorizontalAlignment.Left;
        assetGrid.VerticalAlignment = VerticalAlignment.Top;
        assetGrid.ColumnSpacing = 5;
        assetGrid.RowSpacing = 5;
        assetGrid.Margin = new Thickness(9);
        for (int column = 0; column < 3; column += 1)
            assetGrid.ColumnDefinitions.Add(new ColumnDefinition(new GridLength(64)));
        ScrollViewer assetsScroll = new()
        {
            HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled,
            VerticalScrollBarVisibility = ScrollBarVisibility.Auto,
            Content = assetGrid,
        };
        assetSelectionBox.Background = EditorTheme.Brush("SelectionFill");
        assetSelectionBox.BorderBrush = EditorTheme.Brush("Accent");
        assetSelectionBox.BorderThickness = new Thickness(1);
        assetSelectionBox.CornerRadius = new CornerRadius(2);
        assetSelectionBox.IsHitTestVisible = false;
        assetSelectionBox.IsVisible = false;
        Canvas assetSelectionOverlay = new() { IsHitTestVisible = false };
        assetSelectionOverlay.Children.Add(assetSelectionBox);
        assetSelectionSurface.Height = 256;
        assetSelectionSurface.Background = Brushes.Transparent;
        assetSelectionSurface.ClipToBounds = true;
        assetSelectionSurface.Children.Add(assetsScroll);
        assetSelectionSurface.Children.Add(assetSelectionOverlay);
        assetSelectionSurface.PointerPressed += onAssetsPointerPressed;
        assetSelectionSurface.ContextRequested += onAssetsContextRequested;
        assetSelectionSurface.PointerMoved += onAssetsPointerMoved;
        assetSelectionSurface.PointerReleased += onAssetsPointerReleased;
        assetSelectionSurface.AddHandler(
            PointerCaptureLostEvent,
            onAssetsPointerCaptureLost,
            RoutingStrategies.Tunnel
        );
        left.Children.Add(assetSelectionSurface);

        left.Children.Add(new Separator());
        left.Children.Add(new TextBlock { Text = LocaleService.Get("SEGMENT_PROPERTIES"), FontWeight = FontWeight.Bold });
        left.Children.Add(flipX);
        flipX.IsEnabled = false;
        flipX.IsCheckedChanged += (_, _) =>
        {
            if (loadingInspector || getSelectedSegment() is not JsonObject segment
                || (segment["flipX"]?.GetValue<bool>() ?? false) == (flipX.IsChecked == true))
                return;
            segment["flipX"] = flipX.IsChecked == true;
            onSegmentChanged();
        };
        addFrameRows(left, LocaleService.Get("startFrame"), startTime, startX, startY, startRotation, startScaleX, startScaleY);
        addFrameRows(left, LocaleService.Get("endFrame"), endTime, endX, endY, endRotation, endScaleX, endScaleY);

        Grid right = new() { RowDefinitions = new RowDefinitions("*,260"), RowSpacing = 8 };
        Grid.SetColumn(right, 1);
        right.Children.Add(preview);
        Grid timelineArea = new() { RowDefinitions = new RowDefinitions("28,*"), RowSpacing = 0 };
        Border toolbar = new() { Background = EditorTheme.Brush("SurfaceElevated"), BorderBrush = EditorTheme.Brush("BorderSubtle"), BorderThickness = new Thickness(0, 0, 0, 1) };
        StackPanel transport = new() { Orientation = Orientation.Horizontal, Spacing = 8, Margin = new Thickness(8, 2) };
        playbackButton = new Button
        {
            Content = LocaleService.Get("PLAY_ANIMATION"),
            MinWidth = 92,
            Height = 24,
            Padding = new Thickness(12, 1),
        };
        playbackButton.Click += (_, _) => togglePlayback();
        transport.Children.Add(playbackButton);
        Button addTimeTag = new()
        {
            Content = LocaleService.Get("ADD_TIME_TAG"),
            Height = 24,
            Padding = new Thickness(12, 1),
        };
        addTimeTag.Click += async (_, _) => await addTimeTagAtPlayhead();
        transport.Children.Add(addTimeTag);
        transport.Children.Add(new TextBlock { Text = "Zoom", Foreground = Ludork.Services.EditorTheme.Brush("TextMuted"), VerticalAlignment = VerticalAlignment.Center, Margin = new Thickness(12, 0, 0, 0) });
        zoomSlider.PropertyChanged += (_, args) =>
        {
            if (args.Property == RangeBase.ValueProperty && !updatingZoomSlider)
                timeline.SetZoom(zoomSlider.Value / 100.0);
        };
        transport.Children.Add(zoomSlider);
        toolbar.Child = transport;
        timelineArea.Children.Add(toolbar);
        ScrollViewer timelineScroll = new()
        {
            HorizontalScrollBarVisibility = ScrollBarVisibility.Visible,
            VerticalScrollBarVisibility = ScrollBarVisibility.Visible,
            Content = timeline,
        };
        EditorZoomInput.BindReset(timelineScroll, timeline.ResetZoom);
        Grid.SetRow(timelineScroll, 1);
        timelineArea.Children.Add(timelineScroll);
        Grid.SetRow(timelineArea, 1);
        right.Children.Add(timelineArea);
        root.Children.Add(right);
        Content = root;
    }

    private void onTimelineZoomChanged(double value)
    {
        double sliderValue = value * 100.0;
        if (Math.Abs(zoomSlider.Value - sliderValue) < 0.0001)
            return;
        updatingZoomSlider = true;
        zoomSlider.Value = sliderValue;
        updatingZoomSlider = false;
    }

    private void addFrameRows(StackPanel target, string title, params TextBox[] fields)
    {
        target.Children.Add(new TextBlock { Text = title, FontWeight = FontWeight.SemiBold, Margin = new Thickness(0, 6, 0, 0) });
        string[] labels = ["Time", "X", "Y", "Rotation", "Scale X", "Scale Y"];
        for (int index = 0; index < fields.Length; index += 1)
        {
            TextBox field = fields[index];
            field.IsEnabled = false;
            field.PropertyChanged += (_, args) =>
            {
                if (args.Property == TextBox.TextProperty)
                    updateInspector(field);
            };
            Grid row = new() { ColumnDefinitions = new ColumnDefinitions("88,*"), ColumnSpacing = 6 };
            row.Children.Add(new TextBlock { Text = labels[index], VerticalAlignment = VerticalAlignment.Center });
            Grid.SetColumn(field, 1);
            row.Children.Add(field);
            target.Children.Add(row);
        }
    }

    private async System.Threading.Tasks.Task addAssets(bool audio)
    {
        if (TopLevel.GetTopLevel(this) is not Window owner)
            return;
        string root = Path.Combine(gameData.ProjectPath, "Assets", audio ? "Sounds" : "Animations");
        root = gameData.AssetPaths.ResolveLogicalPath(root);
        if (!gameData.AssetPaths.DirectoryExists(root))
            Directory.CreateDirectory(root);
        string[]? paths = await FileSelectorDialog.ShowMultipleAsync(owner, root,
            FileSelectorDialog.AllFilesFilter(star: true), LocaleService.Get(audio ? "ADD_AUDIO" : "ADD_ASSET"));
        if (paths is null)
            return;
        JsonArray assets = getAssets(true);
        foreach (string path in paths)
        {
            if (gameData.AssetPaths.TryFromProjectFile(path,
                    out string assetPath))
            {
                assets.Add(assetPath);
            }
        }
        refreshAssets();
        commit();
    }

    private async System.Threading.Tasks.Task addTimeTagAtPlayhead()
    {
        if (TopLevel.GetTopLevel(this) is not Window owner)
            return;
        string? tag = await SingleRowDialog.ShowAsync(
            owner,
            LocaleService.Get("ADD_TIME_TAG"),
            LocaleService.Get("TIME_TAG_NAME"),
            Array.Empty<string>()
        );
        if (tag is not null)
            timeline.AddTimeTag(tag);
    }

    private async System.Threading.Tasks.Task renameTimeTag(int index)
    {
        if (TopLevel.GetTopLevel(this) is not Window owner || timeline.GetTimeTag(index) is not JsonObject timeTag)
            return;
        string current = timeTag["tag"]?.GetValue<string>() ?? string.Empty;
        string? tag = await SingleRowDialog.ShowAsync(
            owner,
            LocaleService.Get("RENAME_TIME_TAG"),
            LocaleService.Get("TIME_TAG_NAME"),
            Array.Empty<string>(),
            current
        );
        if (tag is not null)
            timeline.RenameTimeTag(index, tag);
    }

    private void onAssetsPointerPressed(object? sender, PointerPressedEventArgs args)
    {
        if (isAssetScrollBarSource(args.Source))
            return;
        PointerPoint point = args.GetCurrentPoint(assetSelectionSurface);
        Point position = args.GetPosition(assetSelectionSurface);
        int assetIndex = getAssetIndexFromSource(args.Source);
        if (assetIndex < 0)
            assetIndex = getAssetIndexAtPosition(position);
        if (args.Pointer.Type != PointerType.Mouse
            || !point.Properties.IsLeftButtonPressed
            || point.Properties.IsRightButtonPressed
            || assetIndex >= 0)
        {
            return;
        }
        assetMarqueeStart = position;
        assetMarqueePending = true;
        assetMarqueeActive = false;
        assetMarqueeAdditive = args.KeyModifiers.HasFlag(KeyModifiers.Shift);
        assetMarqueeToggle = !assetMarqueeAdditive
            && EditorShortcuts.HasPrimaryModifier(args.KeyModifiers);
        assetSelectionBeforeMarquee.Clear();
        assetSelectionBeforeMarquee.UnionWith(selectedAssetIndexes);
        assetSelectionBox.IsVisible = false;
        args.Pointer.Capture(assetSelectionSurface);
        args.Handled = true;
    }

    private void onAssetsContextRequested(object? sender, ContextRequestedEventArgs args)
    {
        if (isAssetScrollBarSource(args.Source))
            return;
        completeAssetMarquee(false);
        int assetIndex = getAssetIndexFromSource(args.Source);
        if (assetIndex < 0 && args.TryGetPosition(assetSelectionSurface, out Point position))
            assetIndex = getAssetIndexAtPosition(position);
        showAssetsContextMenu(assetIndex);
        args.Handled = true;
    }

    private void onAssetsPointerMoved(object? sender, PointerEventArgs args)
    {
        if (!assetMarqueePending)
            return;
        PointerPoint point = args.GetCurrentPoint(assetSelectionSurface);
        if (args.Pointer.Type != PointerType.Mouse
            || !point.Properties.IsLeftButtonPressed
            || point.Properties.IsRightButtonPressed)
        {
            completeAssetMarquee(true);
            args.Pointer.Capture(null);
            return;
        }
        Point position = args.GetPosition(assetSelectionSurface);
        if (!assetMarqueeActive
            && Math.Abs(position.X - assetMarqueeStart.X) < AssetMarqueeThreshold
            && Math.Abs(position.Y - assetMarqueeStart.Y) < AssetMarqueeThreshold)
        {
            return;
        }
        assetMarqueeActive = true;
        updateAssetMarquee(position);
        args.Handled = true;
    }

    private void onAssetsPointerReleased(object? sender, PointerReleasedEventArgs args)
    {
        if (!assetMarqueePending)
            return;
        if (assetMarqueeActive)
            updateAssetMarquee(args.GetPosition(assetSelectionSurface));
        completeAssetMarquee(true);
        args.Pointer.Capture(null);
        args.Handled = true;
    }

    private void onAssetsPointerCaptureLost(object? sender, PointerCaptureLostEventArgs args)
    {
        completeAssetMarquee(false);
    }

    private void updateAssetMarquee(Point position)
    {
        Rect rectangle = MarqueeSelection.CreateRect(
            assetMarqueeStart,
            position,
            new Rect(assetSelectionSurface.Bounds.Size)
        );
        Canvas.SetLeft(assetSelectionBox, rectangle.X);
        Canvas.SetTop(assetSelectionBox, rectangle.Y);
        assetSelectionBox.Width = rectangle.Width;
        assetSelectionBox.Height = rectangle.Height;
        assetSelectionBox.IsVisible = true;

        List<int> hitIndexes = [];
        foreach (Control child in assetGrid.Children)
        {
            if (child is not Border item || item.Tag is not int index)
                continue;
            Point? origin = item.TranslatePoint(new Point(), assetSelectionSurface);
            if (origin is null)
                continue;
            Rect itemBounds = new(origin.Value, item.Bounds.Size);
            if (MarqueeSelection.Overlaps(rectangle, itemBounds))
                hitIndexes.Add(index);
        }
        HashSet<int> nextSelection = MarqueeSelection.Build(
            assetSelectionBeforeMarquee,
            hitIndexes,
            assetMarqueeAdditive,
            assetMarqueeToggle
        );
        selectedAssetIndexes.Clear();
        selectedAssetIndexes.UnionWith(nextSelection);
        refreshAssetSelection();
    }

    private void completeAssetMarquee(bool clearOnBlank)
    {
        if (!assetMarqueePending)
            return;
        if (!assetMarqueeActive)
        {
            if (clearOnBlank && !assetMarqueeAdditive && !assetMarqueeToggle)
            {
                selectedAssetIndexes.Clear();
                assetSelectionAnchor = -1;
                refreshAssetSelection();
            }
        }
        else if ((!assetMarqueeAdditive && !assetMarqueeToggle)
            || assetSelectionAnchor < 0)
        {
            assetSelectionAnchor = selectedAssetIndexes.Count == 0
                ? -1
                : selectedAssetIndexes.Min();
        }
        assetMarqueePending = false;
        assetMarqueeActive = false;
        assetMarqueeAdditive = false;
        assetMarqueeToggle = false;
        assetSelectionBeforeMarquee.Clear();
        assetSelectionBox.IsVisible = false;
    }

    private int getAssetIndexAtPosition(Point position)
    {
        foreach (Control child in assetGrid.Children)
        {
            if (child is not Border item || item.Tag is not int index)
                continue;
            Point? origin = item.TranslatePoint(new Point(), assetSelectionSurface);
            if (origin is not null
                && new Rect(origin.Value, item.Bounds.Size).Contains(position))
            {
                return index;
            }
        }
        return -1;
    }

    private static int getAssetIndexFromSource(object? source)
    {
        if (source is Border sourceBorder && sourceBorder.Tag is int sourceIndex)
            return sourceIndex;
        Border? item = (source as Visual)?.GetVisualAncestors()
            .OfType<Border>()
            .FirstOrDefault(border => border.Tag is int);
        return item?.Tag is int index ? index : -1;
    }

    private static bool isAssetScrollBarSource(object? source)
    {
        if (source is ScrollBar)
            return true;
        return (source as Visual)?.GetVisualAncestors()
            .OfType<ScrollBar>()
            .Any() == true;
    }

    private void showAssetsContextMenu(int assetIndex)
    {
        MenuItem addImage = new() { Header = LocaleService.Get("ADD_ASSET") };
        addImage.Click += async (_, _) => await addAssets(false);
        MenuItem addAudio = new() { Header = LocaleService.Get("ADD_AUDIO") };
        addAudio.Click += async (_, _) => await addAssets(true);
        List<object> items = [addImage, addAudio];
        if (assetIndex >= 0)
        {
            MenuItem delete = new() { Header = LocaleService.Get("DELETE") };
            delete.Click += (_, _) =>
            {
                selectedAssetIndexes.Clear();
                selectedAssetIndexes.Add(assetIndex);
                assetSelectionAnchor = assetIndex;
                removeSelectedAsset();
            };
            items.Add(delete);
        }
        ContextMenu menu = new() { ItemsSource = items };
        assetSelectionSurface.ContextMenu = menu;
        menu.Open(assetSelectionSurface);
    }

    private void addSelectedAssetSegment()
    {
        if (selectedAssetIndexes.Count == 0)
            return;
        int assetIndex = selectedAssetIndexes.Min();
        string assetName = getAssets()[assetIndex]?.GetValue<string>() ?? string.Empty;
        bool audio = isAudioAsset(assetName);
        double start = timeline.CurrentTime;
        double duration = audio ? 1.0 : 0.05;
        JsonObject segment = new()
        {
            ["type"] = audio ? "sound" : "frame",
            ["asset"] = assetIndex,
            ["flipX"] = false,
            ["startFrame"] = AnimationFrameData.Create(start),
            ["endFrame"] = AnimationFrameData.Create(start + duration),
        };
        if (audio)
            segment["originalDuration"] = duration;
        int track = timeline.FindAvailableTrack(start, start + duration);
        JsonArray lines = getTimeLines(true);
        while (lines.Count <= track)
            lines.Add(new JsonObject { ["timeSegments"] = new JsonArray() });
        ((JsonObject)lines[track]!)["timeSegments"]!.AsArray().Add(segment);
        timelineIndex.RefreshTrack(data, track);
        selectSingleSegment(track, ((JsonObject)lines[track]!)["timeSegments"]!.AsArray().Count - 1);
        commit();
    }

    private void removeSelectedAsset()
    {
        if (selectedAssetIndexes.Count == 0)
            return;
        int assetIndex = selectedAssetIndexes.Min();
        JsonArray assets = getAssets();
        if (assetIndex < 0 || assetIndex >= assets.Count)
            return;
        assets.RemoveAt(assetIndex);
        JsonArray timeLines = getTimeLines();
        for (int track = 0; track < timeLines.Count; track++)
        {
            if (timeLines[track] is not JsonObject line || line["timeSegments"] is not JsonArray segments)
                continue;
            bool removed = false;
            for (int index = segments.Count - 1; index >= 0; index -= 1)
            {
                if (segments[index] is not JsonObject segment)
                    continue;
                int segmentAsset = (int)JsonScalar.Number(segment["asset"], -1);
                if (segmentAsset == assetIndex)
                {
                    segments.RemoveAt(index);
                    removed = true;
                }
                else if (segmentAsset > assetIndex)
                    segment["asset"] = segmentAsset - 1;
            }
            if (removed)
                timelineIndex.RefreshTrack(data, track);
        }
        selectedAssetIndexes.Clear();
        assetSelectionAnchor = -1;
        refreshAssets();
        clearSelection();
        commit();
    }

    private void deleteSelectedSegment()
    {
        JsonArray lines = getTimeLines();
        if (selectedTrack < 0 || selectedTrack >= lines.Count || lines[selectedTrack] is not JsonObject line || line["timeSegments"] is not JsonArray segments
            || selectedSegment < 0 || selectedSegment >= segments.Count)
            return;
        segments.RemoveAt(selectedSegment);
        timelineIndex.RefreshTrack(data, selectedTrack);
        clearSelection();
        commit();
    }

    private void selectSegment(int track, int segment)
    {
        if (track >= 0 && segment >= 0)
            timeline.ClearTimeTagSelection();
        selectedTrack = track;
        selectedSegment = segment;
        timeline.SelectedTrack = track;
        timeline.SelectedSegment = segment;
        preview.SelectedTrack = track;
        preview.SelectedSegment = segment;
        timeline.RefreshSelection();
        preview.Refresh();
        loadInspector();
    }

    private void selectSingleSegment(int track, int segment)
    {
        timeline.SetSegmentSelection(track, segment);
        selectSegment(track, segment);
    }

    private void clearSelection()
    {
        selectedTrack = -1;
        selectedSegment = -1;
        timeline.SetSegmentSelection(-1, -1);
        timeline.ClearTimeTagSelection();
        preview.SelectedTrack = -1;
        preview.SelectedSegment = -1;
        timeline.RefreshSelection();
        preview.Refresh();
        loadInspector();
    }

    private void loadInspector()
    {
        loadingInspector = true;
        JsonObject? segment = getSelectedSegment();
        bool valid = segment is not null;
        foreach (TextBox box in inspectorFields())
            box.IsEnabled = valid;
        flipX.IsEnabled = valid && segment?["type"]?.GetValue<string>() == "frame";
        if (!valid)
        {
            foreach (TextBox box in inspectorFields())
                box.Text = string.Empty;
            flipX.IsChecked = false;
            loadingInspector = false;
            return;
        }
        JsonObject start = segment!["startFrame"] as JsonObject ?? new JsonObject();
        JsonObject end = segment!["endFrame"] as JsonObject ?? new JsonObject();
        setFrameFields(start, startTime, startX, startY, startRotation, startScaleX, startScaleY);
        setFrameFields(end, endTime, endX, endY, endRotation, endScaleX, endScaleY);
        flipX.IsChecked = segment!["flipX"]?.GetValue<bool>() ?? false;
        loadingInspector = false;
    }

    private void updateInspector(TextBox editor)
    {
        if (loadingInspector || getSelectedSegment() is not JsonObject segment
            || !tryNumber(editor.Text, out double value))
            return;
        TextBox[] startEditors = [startTime, startX, startY, startRotation, startScaleX, startScaleY];
        TextBox[] endEditors = [endTime, endX, endY, endRotation, endScaleX, endScaleY];
        int index = Array.IndexOf(startEditors, editor);
        string frameName = "startFrame";
        if (index < 0)
        {
            index = Array.IndexOf(endEditors, editor);
            frameName = "endFrame";
        }
        if (index < 0)
            return;
        JsonObject frame = segment[frameName] is JsonObject current
            ? (JsonObject)current.DeepClone()
            : new JsonObject();
        if (index is 0 or 3)
        {
            string property = index == 0 ? "time" : "rotation";
            if (index == 0)
            {
                value = Math.Max(0, value);
                double first = frameName == "startFrame" ? value : JsonScalar.Number((segment["startFrame"] as JsonObject)?["time"]);
                double last = frameName == "endFrame" ? value : JsonScalar.Number((segment["endFrame"] as JsonObject)?["time"]);
                double minimumDuration = segment["type"]?.GetValue<string>() == "sound" ? 1.0 / frameRate() : 0.05;
                if (last < first + minimumDuration)
                    return;
            }
            if (JsonScalar.Number(frame[property]) == value)
                return;
            frame[property] = value;
        }
        else
        {
            string property = index < 3 ? "position" : "scale";
            int component = index < 3 ? index - 1 : index - 4;
            double fallback = property == "scale" ? 1 : 0;
            JsonArray values = frame[property] as JsonArray ?? new JsonArray();
            if (JsonScalar.Number(values.ElementAtOrDefault(component), fallback) == value)
                return;
            while (values.Count < 2)
                values.Add(fallback);
            values[component] = value;
            frame[property] = values;
        }
        segment[frameName] = frame;
        timelineIndex.Update(selectedTrack, selectedSegment);
        loadInspector();
        commitFields(segment, frameName);
    }

    private void onSegmentChanged()
    {
        timelineIndex.Update(selectedTrack, selectedSegment);
        loadInspector();
        commit();
    }

    private void commit()
    {
        committing = true;
        try
        {
            gameData.Assets.UpdateAnimation(key, data);
            documentRevision = resourceDocument?.Revision ?? 0;
        }
        finally
        {
            committing = false;
        }
        preview.Refresh();
        timeline.Refresh();
        Modified?.Invoke(this, EventArgs.Empty);
    }

    private void commitFields(JsonObject owner, params string[] properties)
    {
        committing = true;
        try
        {
            gameData.ApplyDocumentEdits("Animations", key, EditorJsonEdits.Properties(data, owner, properties), origin: this);
            documentRevision = resourceDocument?.Revision ?? 0;
        }
        finally { committing = false; }
        preview.Refresh();
        timeline.Refresh();
        Modified?.Invoke(this, EventArgs.Empty);
    }

    private void togglePlayback()
    {
        if (isPlaying)
        {
            stopPlayback();
            return;
        }
        double duration = maxTime();
        if (duration <= 0)
        {
            timeline.SetTime(0);
            return;
        }
        isPlaying = true;
        timeline.SetTime(0, false);
        playbackClock.Restart();
        playbackTimer.Start();
        playbackButton!.Content = LocaleService.Get("STOP_ANIMATION");
    }

    private void advancePlayback()
    {
        double time = playbackClock.Elapsed.TotalSeconds;
        double duration = maxTime();
        if (time >= duration)
        {
            timeline.SetTime(duration, false);
            stopPlayback();
            return;
        }
        timeline.SetTime(time, false);
        syncPlaybackSounds(time);
    }

    private void stopPlayback()
    {
        isPlaying = false;
        playbackTimer.Stop();
        playbackClock.Reset();
        foreach (IAnimationAudioPlayback player in soundPlayers.Values)
            player.Dispose();
        soundPlayers.Clear();
        if (playbackButton is not null)
            playbackButton.Content = LocaleService.Get("PLAY_ANIMATION");
    }

    private void syncPlaybackSounds(double time)
    {
        activeSounds.Clear();
        JsonArray assets = getAssets();
        foreach (AnimationTimelineSegment segment in timelineIndex.ActiveAt(time))
        {
            if (!segment.IsSound || time >= segment.End)
                continue;
            (int Track, int Segment) playerKey = (segment.Track, segment.Index);
            activeSounds.Add(playerKey);
            if (soundPlayers.ContainsKey(playerKey))
                continue;
            int assetIndex = (int)JsonScalar.Number(segment.Data["asset"], -1);
            if (assetIndex < 0 || assetIndex >= assets.Count || assets[assetIndex] is not JsonValue asset
                || !asset.TryGetValue<string>(out string? assetName) || string.IsNullOrWhiteSpace(assetName))
                continue;
            if (!gameData.AssetPaths.TryResolveAsset(assetName, out string path))
                continue;
            IAnimationAudioPlayback? player = AnimationAudioPlayback.Create(path, time - segment.Start);
            if (player is not null)
                soundPlayers[playerKey] = player;
        }
        completedSounds.Clear();
        foreach ((int Track, int Segment) playerKey in soundPlayers.Keys)
        {
            if (!activeSounds.Contains(playerKey))
                completedSounds.Add(playerKey);
        }
        foreach ((int Track, int Segment) playerKey in completedSounds)
        {
            soundPlayers[playerKey].Dispose();
            soundPlayers.Remove(playerKey);
        }
    }

    private void onEditorKeyDown(object? sender, KeyEventArgs args)
    {
        if (isTextInputFocused())
            return;
        bool control = EditorShortcuts.HasPrimaryModifier(args.KeyModifiers);
        bool alt = args.KeyModifiers.HasFlag(KeyModifiers.Alt);
        if (args.Key == InputKey.F2)
        {
            if (timeline.SelectedTimeTag >= 0)
                _ = renameTimeTag(timeline.SelectedTimeTag);
            else
            {
                nameBox.Focus();
                nameBox.SelectAll();
            }
            args.Handled = true;
        }
        else if (control && args.Key == InputKey.C)
        {
            segmentClipboard = timeline.GetSelectedSegmentData();
            args.Handled = true;
        }
        else if (control && args.Key == InputKey.X)
        {
            segmentClipboard = timeline.GetSelectedSegmentData();
            if (segmentClipboard is not null)
                timeline.DeleteSelectedSegment();
            args.Handled = true;
        }
        else if (control && args.Key == InputKey.V && segmentClipboard is { } clipboard)
        {
            timeline.InsertSegmentAt(clipboard.Track, (JsonObject)clipboard.Segment.DeepClone(), timeline.CurrentTime);
            args.Handled = true;
        }
        else if (control && args.Key == InputKey.D)
        {
            timeline.DuplicateSelectedSegment();
            args.Handled = true;
        }
        else if (args.Key == InputKey.Space)
        {
            togglePlayback();
            args.Handled = true;
        }
        else if (args.Key == InputKey.Home)
        {
            stopPlayback();
            timeline.SetTime(0);
            args.Handled = true;
        }
        else if (args.Key == InputKey.End)
        {
            stopPlayback();
            timeline.SetTime(maxTime());
            args.Handled = true;
        }
        else if (alt && args.Key is InputKey.Left or InputKey.Right)
        {
            timeline.NudgeSelectedSegment(args.Key == InputKey.Left ? -1 : 1);
            args.Handled = true;
        }
        else if (args.Key is InputKey.Left or InputKey.Right or InputKey.OemComma or InputKey.OemPeriod)
        {
            stopPlayback();
            int direction = args.Key is InputKey.Left or InputKey.OemComma ? -1 : 1;
            timeline.SetTime(Math.Clamp(timeline.CurrentTime + direction / (double)frameRate(), 0, maxTime()));
            args.Handled = true;
        }
        else if (args.Key is InputKey.Add or InputKey.OemPlus or InputKey.OemMinus or InputKey.Subtract)
        {
            timeline.AdjustZoom(args.Key is InputKey.Add or InputKey.OemPlus ? 0.1 : -0.1);
            args.Handled = true;
        }
    }

    private bool isTextInputFocused()
    {
        return TopLevel.GetTopLevel(this)?.FocusManager?.GetFocusedElement() is TextBox or ComboBox;
    }

    private double maxTime() => timelineIndex.Duration;

    private void refreshEditor()
    {
        timelineIndex.Reset(data);
        loadingInspector = true;
        nameBox.Text = data["name"]?.GetValue<string>() ?? key;
        fpsBox.SelectedItem = frameRate().ToString(CultureInfo.InvariantCulture);
        loadingInspector = false;
        refreshAssets();
        timeline.Refresh(true);
        preview.Refresh();
        loadInspector();
    }

    private void onAssetsReloaded(object? sender, EventArgs args) => refreshAssets(true);

    private void onSourcesInvalidated(object? sender, IReadOnlySet<string> paths)
    {
        if (displayedAssets.Any(asset => GameAssetPath.TryToProjectFile(gameData.ProjectPath, asset, out string path)
            && paths.Contains(path)))
            refreshAssets(true);
    }

    private void refreshAssets(bool force = false)
    {
        string[] assets = getAssets().Select(asset => asset?.GetValue<string>() ?? string.Empty).ToArray();
        if (!attached || !force && assetRequest is not null && assets.SequenceEqual(displayedAssets, StringComparer.Ordinal))
            return;
        releaseAssets();
        displayedAssets = assets;
        assetRequest = new CancellationTokenSource();
        preview.PrepareAssets(assets, force);
        buildAssets(assets, assetRequest.Token);
    }

    private async void buildAssets(string[] assets, CancellationToken cancellationToken)
    {
        int assetCount = assets.Length;
        selectedAssetIndexes.RemoveWhere(index => index < 0 || index >= assetCount);
        if (assetSelectionAnchor >= assetCount)
            assetSelectionAnchor = -1;
        assetGrid.Children.Clear();
        assetGrid.RowDefinitions.Clear();
        int rowCount = (assets.Length + 2) / 3;
        for (int row = 0; row < rowCount; row += 1)
            assetGrid.RowDefinitions.Add(new RowDefinition(new GridLength(64)));
        EditorUiBatch batch = new();
        try
        {
            for (int index = 0; index < assets.Length; index += 1)
            {
                cancellationToken.ThrowIfCancellationRequested();
                Border item = createAssetItem(index, assets[index], cancellationToken);
                Grid.SetRow(item, index / 3);
                Grid.SetColumn(item, index % 3);
                assetGrid.Children.Add(item);
                await batch.YieldIfNeededAsync(cancellationToken);
            }
        }
        catch (OperationCanceledException) when (cancellationToken.IsCancellationRequested)
        {
        }
    }

    private Border createAssetItem(int index, string assetName, CancellationToken cancellationToken)
    {
        Border item = new()
        {
            Width = 64,
            Height = 64,
            BorderThickness = new Thickness(selectedAssetIndexes.Contains(index) ? 3 : 1),
            BorderBrush = EditorTheme.Brush(selectedAssetIndexes.Contains(index) ? "Accent" : "Border"),
            Background = EditorTheme.Brush("Surface"),
            Margin = new Thickness(0),
            Tag = index,
        };
        ToolTip.SetTip(item, assetName);
        PointerPressedEventArgs? assetDragPress = null;
        Point? assetDragStart = null;
        bool collapseSelectionOnRelease = false;
        item.PointerPressed += (_, args) =>
        {
            if (args.Source is Button || args.Source is Visual visual && visual.FindAncestorOfType<Button>() is not null)
                return;
            PointerPointProperties properties = args.GetCurrentPoint(item).Properties;
            if (properties.IsLeftButtonPressed && !properties.IsRightButtonPressed)
            {
                bool primary = EditorShortcuts.HasPrimaryModifier(args.KeyModifiers);
                bool shift = args.KeyModifiers.HasFlag(KeyModifiers.Shift);
                collapseSelectionOnRelease = false;
                if (shift)
                {
                    int anchor = assetSelectionAnchor >= 0 ? assetSelectionAnchor : index;
                    if (assetSelectionAnchor < 0)
                        assetSelectionAnchor = anchor;
                    if (!primary)
                        selectedAssetIndexes.Clear();
                    for (int selectedIndex = Math.Min(anchor, index); selectedIndex <= Math.Max(anchor, index); selectedIndex += 1)
                        selectedAssetIndexes.Add(selectedIndex);
                }
                else if (primary)
                {
                    if (!selectedAssetIndexes.Add(index))
                        selectedAssetIndexes.Remove(index);
                    assetSelectionAnchor = index;
                }
                else if (selectedAssetIndexes.Contains(index) && selectedAssetIndexes.Count > 1)
                    collapseSelectionOnRelease = true;
                else
                {
                    selectedAssetIndexes.Clear();
                    selectedAssetIndexes.Add(index);
                    assetSelectionAnchor = index;
                }
                refreshAssetSelection();
                assetDragPress = args;
                assetDragStart = args.GetPosition(item);
            }
        };
        item.PointerMoved += async (_, args) =>
        {
            if (assetDragPress is null || assetDragStart is not Point start)
                return;
            PointerPointProperties properties = args.GetCurrentPoint(item).Properties;
            if (!properties.IsLeftButtonPressed || properties.IsRightButtonPressed)
            {
                assetDragPress = null;
                assetDragStart = null;
                return;
            }
            Point current = args.GetPosition(item);
            if (Math.Abs(current.X - start.X) + Math.Abs(current.Y - start.Y) < 8)
                return;
            if (!selectedAssetIndexes.Contains(index))
            {
                assetDragPress = null;
                assetDragStart = null;
                return;
            }
            PointerPressedEventArgs press = assetDragPress;
            assetDragPress = null;
            assetDragStart = null;
            collapseSelectionOnRelease = false;
            JsonArray indexes = new();
            foreach (int selectedIndex in selectedAssetIndexes.Order())
                indexes.Add(selectedIndex);
            DataTransfer dragData = new();
            dragData.Add(DataTransferItem.CreateText(AnimationTimeline.AssetDragPrefix + indexes.ToJsonString()));
            await DragDrop.DoDragDropAsync(press, dragData, DragDropEffects.Copy);
        };
        item.PointerReleased += (_, _) =>
        {
            if (collapseSelectionOnRelease && assetDragPress is not null)
            {
                selectedAssetIndexes.Clear();
                selectedAssetIndexes.Add(index);
                assetSelectionAnchor = index;
                refreshAssetSelection();
            }
            collapseSelectionOnRelease = false;
            assetDragPress = null;
            assetDragStart = null;
        };
        item.PointerCaptureLost += (_, _) =>
        {
            collapseSelectionOnRelease = false;
            assetDragPress = null;
            assetDragStart = null;
        };
        item.Child = createAssetText("…");
        loadAssetImage(item, assetName, cancellationToken);
        return item;
    }

    private async void loadAssetImage(Border item, string assetName, CancellationToken cancellationToken)
    {
        try
        {
            string? path = await Task.Run(() =>
                gameData.AssetPaths.TryResolveAsset(assetName, out string resolved) ? resolved : null,
                cancellationToken);
            cancellationToken.ThrowIfCancellationRequested();
            if (path is null)
            {
                item.Child = createAssetText("Missing");
                return;
            }
            if (isAudioAsset(assetName))
            {
                Button play = ResourcePreview.CreatePlayButton();
                play.HorizontalAlignment = HorizontalAlignment.Right;
                play.VerticalAlignment = VerticalAlignment.Bottom;
                play.Click += async (_, _) =>
                {
                    if (cancellationToken.IsCancellationRequested || TopLevel.GetTopLevel(item) is not Window owner)
                        return;
                    stopPlayback();
                    await new FilePreviewDialog(path, gameData.Thumbnails).ShowDialog(owner);
                };
                item.Child = new Grid
                {
                    Children =
                    {
                        new Image { Source = MediaFileThumbnail.GetPlaceholder(path), Width = 32, Height = 32, Margin = new Thickness(0, 0, 12, 12) },
                        play,
                    },
                };
                return;
            }
            EditorThumbnailLease? lease = await gameData.Thumbnails.AcquireAsync(path, 64, cancellationToken);
            if (cancellationToken.IsCancellationRequested)
            {
                lease?.Dispose();
                return;
            }
            if (lease is null)
            {
                item.Child = createAssetText("Missing");
                return;
            }
            assetLeases.Add(lease);
            item.Child = new Image { Source = lease.Bitmap, Stretch = Stretch.Uniform };
        }
        catch (OperationCanceledException) when (cancellationToken.IsCancellationRequested)
        {
        }
    }

    private void releaseAssets()
    {
        assetRequest?.Cancel();
        assetRequest?.Dispose();
        assetRequest = null;
        assetGrid.Children.Clear();
        foreach (EditorThumbnailLease lease in assetLeases)
            lease.Dispose();
        assetLeases.Clear();
    }

    private void refreshAssetSelection()
    {
        foreach (Control child in assetGrid.Children)
        {
            if (child is not Border item || item.Tag is not int index)
                continue;
            bool selected = selectedAssetIndexes.Contains(index);
            item.BorderThickness = new Thickness(selected ? 3 : 1);
            item.BorderBrush = EditorTheme.Brush(selected ? "Accent" : "Border");
        }
    }

    private static TextBlock createAssetText(string text) => new()
    {
        Text = text,
        HorizontalAlignment = HorizontalAlignment.Center,
        VerticalAlignment = VerticalAlignment.Center,
    };

    private IEnumerable<TextBox> inspectorFields()
    {
        return [startTime, startX, startY, startRotation, startScaleX, startScaleY, endTime, endX, endY, endRotation, endScaleX, endScaleY];
    }

    private JsonArray getAssets(bool create = false)
    {
        if (data["assets"] is not JsonArray assets)
        {
            assets = new JsonArray();
            if (create)
                data["assets"] = assets;
        }
        return assets;
    }

    private JsonArray getTimeLines(bool create = false)
    {
        if (data["timeLines"] is not JsonArray lines)
        {
            lines = new JsonArray();
            if (create)
                data["timeLines"] = lines;
        }
        return lines;
    }

    private JsonObject? getSelectedSegment()
    {
        JsonArray lines = getTimeLines();
        if (selectedTrack < 0 || selectedTrack >= lines.Count || lines[selectedTrack] is not JsonObject line || line["timeSegments"] is not JsonArray segments
            || selectedSegment < 0 || selectedSegment >= segments.Count)
            return null;
        return segments[selectedSegment] as JsonObject;
    }

    private int frameRate() => Math.Max(1, (int)JsonScalar.Number(data["frameRate"], 30));

    private static void setFrameFields(JsonObject frame, TextBox time, TextBox x, TextBox y, TextBox rotation, TextBox scaleX, TextBox scaleY)
    {
        JsonArray position = frame["position"] as JsonArray ?? new JsonArray(0.0, 0.0);
        JsonArray scale = frame["scale"] as JsonArray ?? new JsonArray(1.0, 1.0);
        time.Text = JsonScalar.Number(frame["time"]).ToString(CultureInfo.InvariantCulture);
        x.Text = JsonScalar.Number(position.ElementAtOrDefault(0)).ToString(CultureInfo.InvariantCulture);
        y.Text = JsonScalar.Number(position.ElementAtOrDefault(1)).ToString(CultureInfo.InvariantCulture);
        rotation.Text = JsonScalar.Number(frame["rotation"]).ToString(CultureInfo.InvariantCulture);
        scaleX.Text = JsonScalar.Number(scale.ElementAtOrDefault(0), 1).ToString(CultureInfo.InvariantCulture);
        scaleY.Text = JsonScalar.Number(scale.ElementAtOrDefault(1), 1).ToString(CultureInfo.InvariantCulture);
    }

    private static bool tryNumber(string? value, out double result) => double.TryParse(value, NumberStyles.Float, CultureInfo.InvariantCulture, out result) && double.IsFinite(result);
    internal static bool isAudioAsset(string name) => new[] { ".wav", ".ogg", ".mp3" }.Contains(Path.GetExtension(name), StringComparer.OrdinalIgnoreCase);
}
