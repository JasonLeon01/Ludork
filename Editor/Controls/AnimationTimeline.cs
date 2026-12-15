using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Media;
using Avalonia.VisualTree;
using Ludork.Plugin.Avalonia;
using Ludork.Services;
using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Controls;

public sealed class AnimationTimeline : Panel
{
    internal const string AssetDragPrefix = "ludork-animation-assets:";
    private const double SegmentMarqueeThreshold = 4;
    private readonly ProjectAssetPaths assetPaths;
    private readonly ProjectDataStore gameData;
    private readonly EditorDocument? document;
    private long historyGesture;
    private readonly Func<JsonObject> getData;
    private readonly AnimationTimelineIndex index;
    private readonly TimelineDrawingLayer contentLayer;
    private readonly TimelineDrawingLayer selectionLayer;
    private readonly TimelinePlayhead playhead;
    private readonly List<AnimationTimelineSegment> visibleSegments = [];
    private readonly Dictionary<string, double?> dragAudioDurations = new(StringComparer.Ordinal);
    private readonly SolidColorBrush frameBrush = new(Color.Parse("#4f89b8"));
    private readonly SolidColorBrush soundBrush = new(Color.Parse("#76573b"));
    private readonly SolidColorBrush selectedBrush = new(Color.Parse("#8ab4f8"));
    private readonly Pen segmentPen = new(new SolidColorBrush(Color.Parse("#a9cce8")), 1);
    private readonly Pen selectedSegmentPen = new(Brushes.White, 2);
    private readonly Pen selectedTagLinePen = new(new SolidColorBrush(Color.Parse("#66ffd166")), 1);
    private readonly SolidColorBrush marqueeBrush = new(Color.Parse("#338ab4f8"));
    private readonly Pen marqueePen = new(new SolidColorBrush(Color.Parse("#8ab4f8")), 1);
    private Rect viewport;
    private string? dragAudioPayload;
    private double gestureLeft;
    private double gestureRight;
    private bool segmentMoved;
    private readonly HashSet<(int Track, int Segment)> segmentSelectionBeforeMarquee = [];
    private readonly HashSet<(int Track, int Segment)> selectedSegments = [];
    private Point dragStart;
    private Point segmentMarqueeStart;
    private Rect segmentMarqueeRect;
    private double originalStart;
    private double originalEnd;
    private bool segmentMarqueeActive;
    private bool segmentMarqueeAdditive;
    private bool segmentMarqueeToggle;
    private int dragMode;
    private const int ScrubDragMode = 4;
    private const int SegmentMarqueeDragMode = 6;
    private const double HeaderHeight = TimeTagTrack.TrackHeight;
    private const double TrackHeight = 38;
    private const double BasePixelsPerSecond = 300;
    private readonly EditorZoomInput zoomInput = new();
    private ScrollViewer? hostScrollViewer;
    private double zoom = 1.0;
    private TimelineZoomAnchor? pendingZoomAnchor;

    internal AnimationTimeline(ProjectDataStore gameData, Func<JsonObject> getData, AnimationTimelineIndex index,
        EditorDocument? document)
    {
        this.gameData = gameData;
        this.document = document;
        assetPaths = gameData.AssetPaths;
        this.getData = getData;
        this.index = index;
        contentLayer = new TimelineDrawingLayer(drawContent) { IsHitTestVisible = false };
        selectionLayer = new TimelineDrawingLayer(drawSelection) { IsHitTestVisible = false };
        playhead = new TimelinePlayhead(new SolidColorBrush(Color.Parse("#ff5c5c")), 1, true);
        playhead.SetPosition(0);
        TimeTags = new TimeTagTrack(gameData, document, getData, snap);
        TimeTags.SetScale(PixelsPerSecond);
        TimeTags.Seek += time =>
        {
            SetTime(time);
            selectionLayer.InvalidateVisual();
        };
        TimeTags.SelectionChanged += () =>
        {
            if (TimeTags.SelectedIndex >= 0)
            {
                selectedSegments.Clear();
                updatePrimarySegmentSelection();
                SegmentSelected?.Invoke(-1, -1);
            }
            selectionLayer.InvalidateVisual();
        };
        Children.Add(contentLayer);
        Children.Add(TimeTags);
        Children.Add(selectionLayer);
        Children.Add(playhead);
        Background = Brushes.Transparent;
        EffectiveViewportChanged += (_, args) =>
        {
            viewport = args.EffectiveViewport;
            invalidateContent();
        };
        SizeChanged += (_, _) => invalidateContent();
        Focusable = true;
        LostFocus += (_, _) => completePointerGesture(false, default);
        DragDrop.SetAllowDrop(this, true);
        AddHandler(DragDrop.DragOverEvent, onDragOver);
        AddHandler(DragDrop.DropEvent, onDrop);
        AddHandler(DragDrop.DragLeaveEvent, (_, _) => clearDragAudioDurations());
        AddHandler(
            PointerCaptureLostEvent,
            onPointerCaptureLost,
            RoutingStrategies.Tunnel
        );
        PointerTouchPadGestureMagnify += onPointerTouchPadGestureMagnify;
    }

    public event Action<int, int>? SegmentSelected;
    public event Action? SegmentChanged;
    public event Action<double>? TimeChanged;
    public event Action<double>? ZoomChanged;
    public double CurrentTime { get; private set; }
    public int SelectedTrack { get; set; } = -1;
    public int SelectedSegment { get; set; } = -1;
    internal TimeTagTrack TimeTags { get; }

    public double PixelsPerSecond => BasePixelsPerSecond * zoom;

    public void Refresh(bool resetTags = false)
    {
        if (resetTags)
            TimeTags.Refresh();
        selectedSegments.IntersectWith(validSelectedSegments());
        updatePrimarySegmentSelection();
        updateCanvasSize();
        invalidateContent();
    }

    public void RefreshSelection() => invalidateContent();

    public void SetZoom(double value)
    {
        setZoom(value, null);
    }

    public void AdjustZoom(double delta) => SetZoom(zoom + delta);

    internal void ResetZoom(Point content, Point center)
    {
        setZoom(1, createZoomAnchor(content, center));
    }

    public void SetSegmentSelection(int track, int segment)
    {
        selectedSegments.Clear();
        if (segmentAt(track, segment) is not null)
            selectedSegments.Add((track, segment));
        updatePrimarySegmentSelection();
        invalidateContent();
    }

    public int FindAvailableTrack(double start, double end)
    {
        JsonArray tracks = lines();
        for (int track = 0; track < tracks.Count; track += 1)
        {
            if (!overlaps(track, start, end, -1))
                return track;
        }
        return tracks.Count;
    }

    public (int Track, JsonObject Segment)? GetSelectedSegmentData()
    {
        return selectedSegments.Count == 1
            && segmentAt(SelectedTrack, SelectedSegment) is JsonObject segment
            ? (SelectedTrack, (JsonObject)segment.DeepClone())
            : null;
    }

    public bool DeleteSelectedSegment()
    {
        HashSet<(int Track, int Segment)> selection = validSelectedSegments();
        if (selection.Count == 0)
            return false;
        JsonArray tracks = lines();
        foreach (IGrouping<int, (int Track, int Segment)> group in selection
            .GroupBy(item => item.Track)
            .OrderByDescending(group => group.Key))
        {
            if (tracks[group.Key] is not JsonObject line
                || line["timeSegments"] is not JsonArray segments)
            {
                continue;
            }
            foreach ((int Track, int Segment) item in group.OrderByDescending(item => item.Segment))
                segments.RemoveAt(item.Segment);
            index.RefreshTrack(getData(), group.Key);
        }
        selectedSegments.Clear();
        updatePrimarySegmentSelection();
        SegmentSelected?.Invoke(-1, -1);
        SegmentChanged?.Invoke();
        Refresh();
        return true;
    }

    public bool InsertSegmentAt(int track, JsonObject segment, double startTime)
    {
        JsonArray tracks = lines(true);
        while (tracks.Count <= track)
            tracks.Add(new JsonObject { ["timeSegments"] = new JsonArray() });
        JsonArray segments = ((JsonObject)tracks[track]!)["timeSegments"]!.AsArray();
        JsonObject startFrame = segment["startFrame"] as JsonObject ?? new JsonObject();
        JsonObject endFrame = segment["endFrame"] as JsonObject ?? new JsonObject();
        double duration = Math.Max(minimumDuration(segment), JsonScalar.Number(endFrame["time"]) - JsonScalar.Number(startFrame["time"]));
        double start = clampInsertStart(track, -1, Math.Max(0, snap(startTime)), duration);
        if (overlaps(track, start, start + duration, -1))
            return false;
        startFrame["time"] = start;
        endFrame["time"] = start + duration;
        segment["startFrame"] = startFrame;
        segment["endFrame"] = endFrame;
        segments.Add(segment);
        index.RefreshTrack(getData(), track);
        SetSegmentSelection(track, segments.Count - 1);
        SegmentSelected?.Invoke(SelectedTrack, SelectedSegment);
        SegmentChanged?.Invoke();
        Refresh();
        return true;
    }

    public bool DuplicateSelectedSegment()
    {
        if (selectedSegments.Count != 1
            || segmentAt(SelectedTrack, SelectedSegment) is not JsonObject source)
            return false;
        double end = JsonScalar.Number((source["endFrame"] as JsonObject)?["time"]);
        return InsertSegmentAt(SelectedTrack, (JsonObject)source.DeepClone(), end);
    }

    public bool NudgeSelectedSegment(int frameDelta)
    {
        if (selectedSegments.Count != 1
            || segmentAt(SelectedTrack, SelectedSegment) is not JsonObject segment)
            return false;
        JsonObject startFrame = segment["startFrame"] as JsonObject ?? new JsonObject();
        JsonObject endFrame = segment["endFrame"] as JsonObject ?? new JsonObject();
        double start = JsonScalar.Number(startFrame["time"]);
        double end = JsonScalar.Number(endFrame["time"]);
        double duration = end - start;
        double savedStart = originalStart;
        double savedEnd = originalEnd;
        originalStart = start;
        originalEnd = end;
        (double left, double right) = findBounds(SelectedTrack, SelectedSegment);
        originalStart = savedStart;
        originalEnd = savedEnd;
        double next = Math.Max(Math.Max(0, left), Math.Min(snap(start + frameDelta / (double)frameRate()), right - duration));
        if (Math.Abs(next - start) < 0.0001)
            return false;
        startFrame["time"] = next;
        endFrame["time"] = next + duration;
        index.Update(SelectedTrack, SelectedSegment);
        SegmentChanged?.Invoke();
        Refresh();
        return true;
    }

    private void drawContent(DrawingContext context)
    {
        Rect bounds = new(Bounds.Size);
        Rect visible = bounds.Intersect(viewport);
        if (visible.Width <= 0 || visible.Height <= 0)
            return;
        using IDisposable clip = context.PushClip(visible);
        context.FillRectangle(EditorTheme.Brush("Background"), visible);
        Rect header = new Rect(0, 0, bounds.Width, HeaderHeight).Intersect(visible);
        if (header.Height > 0)
            context.FillRectangle(EditorTheme.Brush("Surface"), header);
        Pen gridPen = new(EditorTheme.Brush("Border"), 1);
        double firstSecond = Math.Max(0, Math.Floor(visible.Left / PixelsPerSecond));
        for (double second = firstSecond; second * PixelsPerSecond < visible.Right; second++)
            context.DrawLine(gridPen, new Point(second * PixelsPerSecond, visible.Top), new Point(second * PixelsPerSecond, visible.Bottom));
        int firstTrack = Math.Max(0, (int)Math.Floor((visible.Top - HeaderHeight) / TrackHeight));
        int lastTrack = Math.Min(Math.Max(5, index.TrackCount) - 1, (int)Math.Floor((visible.Bottom - HeaderHeight) / TrackHeight));
        for (int track = firstTrack; track <= lastTrack; track++)
        {
            double y = HeaderHeight + track * TrackHeight;
            context.FillRectangle(EditorTheme.Brush(track % 2 == 0 ? "Surface" : "Background"), new Rect(visible.Left, y, visible.Width, TrackHeight));
            index.QueryTrack(track, (visible.Left - 4) / PixelsPerSecond, (visible.Right + 1) / PixelsPerSecond, visibleSegments);
            foreach (AnimationTimelineSegment segment in visibleSegments)
            {
                Rect rect = segmentRect(track, segment.Data);
                bool selected = selectedSegments.Contains((track, segment.Index));
                context.FillRectangle(selected ? selectedBrush : segment.IsSound ? soundBrush : frameBrush, rect, 4);
                context.DrawRectangle(selected ? selectedSegmentPen : segmentPen, rect, 4);
            }
        }
    }

    private void drawSelection(DrawingContext context)
    {
        Rect visible = new Rect(Bounds.Size).Intersect(viewport);
        if (visible.Width <= 0 || visible.Height <= 0)
            return;
        using IDisposable clip = context.PushClip(visible);
        if (segmentMarqueeActive)
        {
            context.FillRectangle(marqueeBrush, segmentMarqueeRect);
            context.DrawRectangle(marqueePen, segmentMarqueeRect);
        }
        if (TimeTags.Selected is JsonObject selectedTimeTag)
        {
            double x = JsonScalar.Number(selectedTimeTag["time"]) * PixelsPerSecond;
            context.DrawLine(selectedTagLinePen, new Point(x, HeaderHeight), new Point(x, Bounds.Height));
        }
    }

    private void invalidateContent()
    {
        contentLayer.InvalidateVisual();
        selectionLayer.InvalidateVisual();
    }

    protected override void OnPointerPressed(PointerPressedEventArgs e)
    {
        Point position = e.GetPosition(this);
        PointerPointProperties properties = e.GetCurrentPoint(this).Properties;
        if (!properties.IsLeftButtonPressed || properties.IsRightButtonPressed)
            return;
        completePointerGesture(false, default);
        Focus();
        TimeTags.ClearSelection();
        (int track, int segment, int mode) = hitTest(position);
        if (segment >= 0)
        {
            selectSegmentFromPointer(track, segment, e.KeyModifiers);
            if (selectedSegments.Count == 1 && selectedSegments.Contains((track, segment)))
            {
                dragMode = mode;
                dragStart = position;
                JsonObject current = segmentAt(track, segment)!;
                originalStart = JsonScalar.Number((current["startFrame"] as JsonObject)?["time"]);
                originalEnd = JsonScalar.Number((current["endFrame"] as JsonObject)?["time"]);
                (gestureLeft, gestureRight) = findBounds(SelectedTrack, SelectedSegment);
                segmentMoved = false;
            }
            else
                dragMode = 0;
        }
        else if (position.Y < HeaderHeight)
        {
            selectedSegments.Clear();
            updatePrimarySegmentSelection();
            SegmentSelected?.Invoke(-1, -1);
            dragMode = ScrubDragMode;
            dragStart = position;
            SetTime(position.X / PixelsPerSecond);
        }
        else
        {
            beginSegmentMarquee(position, e.KeyModifiers);
        }
        e.Pointer.Capture(this);
        invalidateContent();
    }

    protected override void OnPointerMoved(PointerEventArgs e)
    {
        if (e.GetCurrentPoint(this).Properties.IsLeftButtonPressed is false)
        {
            if (dragMode == SegmentMarqueeDragMode)
            {
                completeSegmentMarquee(false);
                e.Pointer.Capture(null);
            }
            return;
        }
        if (dragMode == 0)
            return;
        if (dragMode == SegmentMarqueeDragMode)
        {
            Point position = e.GetPosition(this);
            if (!segmentMarqueeActive
                && Math.Abs(position.X - segmentMarqueeStart.X) < SegmentMarqueeThreshold
                && Math.Abs(position.Y - segmentMarqueeStart.Y) < SegmentMarqueeThreshold)
            {
                return;
            }
            segmentMarqueeActive = true;
            updateSegmentMarquee(position);
            return;
        }
        if (dragMode == ScrubDragMode)
        {
            SetTime(e.GetPosition(this).X / PixelsPerSecond);
            return;
        }
        if (segmentAt(SelectedTrack, SelectedSegment) is not JsonObject segment)
            return;
        double delta = (e.GetPosition(this).X - dragStart.X) / PixelsPerSecond;
        double start = originalStart;
        double end = originalEnd;
        double minimum = segment["type"]?.GetValue<string>() == "sound" ? 1.0 / frameRate() : 0.05;
        double maximum = segment["type"]?.GetValue<string>() == "sound"
            ? JsonScalar.Number(segment["originalDuration"], double.PositiveInfinity)
            : double.PositiveInfinity;
        if (dragMode == 1)
        {
            double duration = originalEnd - originalStart;
            double potentialStart = Math.Max(0, snap(originalStart + delta));
            start = Math.Max(Math.Max(0, gestureLeft), Math.Min(potentialStart, gestureRight - duration));
            end = start + duration;
        }
        else if (dragMode == 2)
        {
            start = Math.Max(Math.Max(gestureLeft, end - maximum), Math.Min(snap(originalStart + delta), end - minimum));
        }
        else
        {
            end = Math.Min(Math.Min(gestureRight, start + maximum), Math.Max(start + minimum, snap(originalEnd + delta)));
        }
        if (JsonScalar.Number((segment["startFrame"] as JsonObject)?["time"]) == start
            && JsonScalar.Number((segment["endFrame"] as JsonObject)?["time"]) == end)
            return;
        ensureHistoryGesture();
        (segment["startFrame"] as JsonObject)!["time"] = start;
        (segment["endFrame"] as JsonObject)!["time"] = end;
        index.Update(SelectedTrack, SelectedSegment);
        segmentMoved = true;
        if (document is not null)
            gameData.MarkHistoryGestureChanged(historyGesture, document);
        invalidateContent();
    }

    protected override void OnPointerReleased(PointerReleasedEventArgs e)
    {
        completePointerGesture(true, e.GetPosition(this));
        e.Pointer.Capture(null);
    }

    private void completePointerGesture(bool completeMarquee, Point position)
    {
        if (dragMode == SegmentMarqueeDragMode)
        {
            if (completeMarquee && segmentMarqueeActive)
                updateSegmentMarquee(position);
            completeSegmentMarquee(completeMarquee);
        }
        else
            flushPointerEdits();
        gameData.EndHistoryGesture(historyGesture);
        historyGesture = 0;
        segmentMoved = false;
        dragMode = 0;
    }

    private void ensureHistoryGesture()
    {
        if (!gameData.IsHistoryGestureActive(historyGesture))
            historyGesture = gameData.BeginHistoryGesture(flushPointerEdits);
    }

    private void flushPointerEdits()
    {
        if (dragMode != 0 && dragMode != ScrubDragMode && segmentMoved)
        {
            segmentMoved = false;
            SegmentChanged?.Invoke();
        }
    }

    private void beginSegmentMarquee(Point position, KeyModifiers modifiers)
    {
        segmentMarqueeStart = position;
        segmentMarqueeRect = new Rect(position, new Size());
        segmentMarqueeActive = false;
        segmentMarqueeAdditive = modifiers.HasFlag(KeyModifiers.Shift);
        segmentMarqueeToggle = !segmentMarqueeAdditive
            && EditorShortcuts.HasPrimaryModifier(modifiers);
        segmentSelectionBeforeMarquee.Clear();
        segmentSelectionBeforeMarquee.UnionWith(selectedSegments);
        TimeTags.ClearSelection();
        dragMode = SegmentMarqueeDragMode;
    }

    private void updateSegmentMarquee(Point position)
    {
        Rect trackBounds = new(
            0,
            HeaderHeight,
            Bounds.Width,
            Math.Max(0, Bounds.Height - HeaderHeight)
        );
        segmentMarqueeRect = MarqueeSelection.CreateRect(
            segmentMarqueeStart,
            position,
            trackBounds
        );
        List<(int Track, int Segment)> hits = [];
        int firstTrack = Math.Max(0, trackAt(segmentMarqueeRect.Top));
        int lastTrack = Math.Min(index.TrackCount - 1, trackAt(segmentMarqueeRect.Bottom));
        for (int track = firstTrack; track <= lastTrack; track++)
        {
            index.QueryTrack(track, (segmentMarqueeRect.Left - 3) / PixelsPerSecond,
                segmentMarqueeRect.Right / PixelsPerSecond, visibleSegments);
            foreach (AnimationTimelineSegment segment in visibleSegments)
            {
                if (MarqueeSelection.Overlaps(segmentMarqueeRect, segmentRect(track, segment.Data)))
                    hits.Add((track, segment.Index));
            }
        }
        HashSet<(int Track, int Segment)> selection = MarqueeSelection.Build(
            segmentSelectionBeforeMarquee,
            hits,
            segmentMarqueeAdditive,
            segmentMarqueeToggle
        );
        selectedSegments.Clear();
        selectedSegments.UnionWith(selection);
        updatePrimarySegmentSelection();
        invalidateContent();
    }

    private void completeSegmentMarquee(bool clearOnBlank)
    {
        if (dragMode != SegmentMarqueeDragMode)
            return;
        if (!segmentMarqueeActive
            && clearOnBlank
            && !segmentMarqueeAdditive
            && !segmentMarqueeToggle)
        {
            selectedSegments.Clear();
        }
        segmentMarqueeActive = false;
        segmentMarqueeAdditive = false;
        segmentMarqueeToggle = false;
        segmentSelectionBeforeMarquee.Clear();
        segmentMarqueeRect = default;
        updatePrimarySegmentSelection();
        SegmentSelected?.Invoke(SelectedTrack, SelectedSegment);
        dragMode = 0;
        invalidateContent();
    }

    private void selectSegmentFromPointer(
        int track,
        int segment,
        KeyModifiers modifiers
    )
    {
        bool additive = modifiers.HasFlag(KeyModifiers.Shift);
        bool toggle = !additive && EditorShortcuts.HasPrimaryModifier(modifiers);
        (int Track, int Segment) selection = (track, segment);
        if (toggle)
        {
            if (!selectedSegments.Add(selection))
                selectedSegments.Remove(selection);
        }
        else if (additive)
            selectedSegments.Add(selection);
        else
        {
            selectedSegments.Clear();
            selectedSegments.Add(selection);
        }
        updatePrimarySegmentSelection();
        SegmentSelected?.Invoke(SelectedTrack, SelectedSegment);
    }

    private void updatePrimarySegmentSelection()
    {
        if (selectedSegments.Count == 1)
        {
            (int Track, int Segment) selection = selectedSegments.Single();
            SelectedTrack = selection.Track;
            SelectedSegment = selection.Segment;
            return;
        }
        SelectedTrack = -1;
        SelectedSegment = -1;
    }

    private HashSet<(int Track, int Segment)> validSelectedSegments()
    {
        HashSet<(int Track, int Segment)> selection = [];
        foreach ((int Track, int Segment) item in selectedSegments)
        {
            if (segmentAt(item.Track, item.Segment) is not null)
                selection.Add(item);
        }
        return selection;
    }

    private Rect segmentRect(int track, JsonObject segment)
    {
        double start = JsonScalar.Number(
            (segment["startFrame"] as JsonObject)?["time"]
        );
        double end = JsonScalar.Number(
            (segment["endFrame"] as JsonObject)?["time"]
        );
        return new Rect(
            start * PixelsPerSecond,
            HeaderHeight + track * TrackHeight + 5,
            Math.Max(3, (end - start) * PixelsPerSecond),
            TrackHeight - 10
        );
    }

    private void onPointerCaptureLost(object? sender, PointerCaptureLostEventArgs args)
    {
        completePointerGesture(false, default);
    }

    protected override void OnPointerWheelChanged(PointerWheelEventArgs e)
    {
        if (zoomInput.ShouldSuppressWheel())
        {
            e.Handled = true;
            return;
        }
        if (EditorZoomInput.ShouldZoomWheel(e.KeyModifiers, true)
            && e.Delta.Y != 0)
        {
            double nextZoom = zoom + (e.Delta.Y > 0 ? 0.1 : -0.1);
            setZoom(nextZoom, createZoomAnchor(e));
            e.Handled = true;
            return;
        }
        base.OnPointerWheelChanged(e);
    }

    protected override void OnAttachedToVisualTree(
        VisualTreeAttachmentEventArgs args)
    {
        base.OnAttachedToVisualTree(args);
        LayoutUpdated += onLayoutUpdated;
        hostScrollViewer = this.FindAncestorOfType<ScrollViewer>();
    }

    protected override void OnDetachedFromVisualTree(
        VisualTreeAttachmentEventArgs args)
    {
        completePointerGesture(false, default);
        LayoutUpdated -= onLayoutUpdated;
        pendingZoomAnchor = null;
        hostScrollViewer = null;
        clearDragAudioDurations();
        base.OnDetachedFromVisualTree(args);
    }

    private void onPointerTouchPadGestureMagnify(
        object? sender,
        PointerDeltaEventArgs args)
    {
        if (!EditorZoomInput.IsMacOS)
            return;
        zoomInput.MarkMagnify();
        double nextZoom = EditorZoomInput.ScaleByFactor(
            zoom,
            EditorZoomInput.GetMagnifyFactor(args.Delta.Y),
            0.2,
            5.0);
        setZoom(nextZoom, createZoomAnchor(args));
        args.Handled = true;
    }

    private TimelineZoomAnchor createZoomAnchor(PointerEventArgs args)
    {
        Point contentPoint = args.GetPosition(this);
        Point viewportPoint = hostScrollViewer is null
            ? contentPoint
            : args.GetPosition(hostScrollViewer);
        return createZoomAnchor(contentPoint, viewportPoint);
    }

    private TimelineZoomAnchor createZoomAnchor(Point contentPoint, Point viewportPoint)
    {
        return new TimelineZoomAnchor(
            contentPoint.X / PixelsPerSecond,
            contentPoint.Y,
            viewportPoint);
    }

    private void setZoom(
        double value,
        TimelineZoomAnchor? anchor)
    {
        double nextZoom = Math.Clamp(value, 0.2, 5.0);
        if (Math.Abs(nextZoom - zoom) < 0.000001)
            return;
        zoom = nextZoom;
        pendingZoomAnchor = anchor;
        TimeTags.SetScale(PixelsPerSecond);
        updateCanvasSize();
        playhead.SetPosition(CurrentTime * PixelsPerSecond);
        invalidateContent();
        ZoomChanged?.Invoke(zoom);
    }

    private void onLayoutUpdated(object? sender, EventArgs args)
    {
        if (pendingZoomAnchor is null)
            return;
        applyZoomAnchor();
    }

    private void applyZoomAnchor()
    {
        if (pendingZoomAnchor is not TimelineZoomAnchor anchor
            || hostScrollViewer is null)
        {
            pendingZoomAnchor = null;
            return;
        }
        pendingZoomAnchor = null;
        Point contentAnchor = new(
            anchor.Time * PixelsPerSecond,
            anchor.ContentY);
        hostScrollViewer.Offset = EditorZoomInput.GetAnchoredOffset(
            contentAnchor,
            anchor.ViewportPoint,
            hostScrollViewer.Extent,
            hostScrollViewer.Viewport);
    }

    protected override void OnKeyDown(KeyEventArgs e)
    {
        if (e.Key is Key.Delete or Key.Back)
        {
            if (TimeTags.Selected is not null)
                TimeTags.DeleteSelected();
            else
                DeleteSelectedSegment();
            e.Handled = true;
            return;
        }
        base.OnKeyDown(e);
    }

    private void onDragOver(object? sender, DragEventArgs e)
    {
        string? payload = e.DataTransfer.TryGetText();
        if (!string.Equals(payload, dragAudioPayload, StringComparison.Ordinal))
        {
            clearDragAudioDurations();
            dragAudioPayload = payload;
        }
        Point position = e.GetPosition(this);
        int track = trackAt(position.Y);
        e.DragEffects = payload is not null && tryBuildAssetSegments(payload, track, position.X / PixelsPerSecond, out _)
            ? DragDropEffects.Copy : DragDropEffects.None;
        e.Handled = true;
    }

    private void onDrop(object? sender, DragEventArgs e)
    {
        if (e.DataTransfer.TryGetText() is not string payload)
        {
            clearDragAudioDurations();
            return;
        }
        clearDragAudioDurations();
        Point position = e.GetPosition(this);
        int track = trackAt(position.Y);
        if (tryBuildAssetSegments(payload, track, position.X / PixelsPerSecond, out List<JsonObject> segments))
            insertAssetSegments(track, segments);
        clearDragAudioDurations();
        e.Handled = true;
    }

    public void SetTime(double time, bool snapToFrame = true)
    {
        CurrentTime = Math.Max(0, snapToFrame ? snap(time) : time);
        playhead.SetPosition(CurrentTime * PixelsPerSecond);
        TimeChanged?.Invoke(CurrentTime);
    }

    private (int track, int segment, int mode) hitTest(Point position)
    {
        int track = trackAt(position.Y);
        double time = position.X / PixelsPerSecond;
        double handleWidth = 5.0 / PixelsPerSecond;
        index.QueryTrack(track, time - handleWidth, time + handleWidth, visibleSegments);
        foreach (AnimationTimelineSegment segment in visibleSegments)
        {
            double start = segment.Start;
            double end = segment.End;
            if (time < start - handleWidth || time > end + handleWidth)
                continue;
            int mode = Math.Abs(time - start) <= handleWidth ? 2 : Math.Abs(time - end) <= handleWidth ? 3 : 1;
            return (track, segment.Index, mode);
        }
        return (-1, -1, 0);
    }

    private bool overlaps(int track, double start, double end, int ignored)
    {
        index.QueryTrack(track, start, end, visibleSegments);
        foreach (AnimationTimelineSegment segment in visibleSegments)
        {
            if (segment.Index != ignored && start < segment.End && end > segment.Start)
                return true;
        }
        return false;
    }

    private (double Left, double Right) findBounds(int track, int ignored)
    {
        double left = 0;
        double right = double.PositiveInfinity;
        if (track < 0 || track >= lines().Count || lines()[track] is not JsonObject line || line["timeSegments"] is not JsonArray segments)
            return (left, right);
        foreach ((JsonNode? node, int index) in segments.Select((node, index) => (node, index)))
        {
            if (index == ignored || node is not JsonObject segment)
                continue;
            double start = JsonScalar.Number((segment["startFrame"] as JsonObject)?["time"]);
            double end = JsonScalar.Number((segment["endFrame"] as JsonObject)?["time"]);
            if (end <= originalStart + 0.0001)
                left = Math.Max(left, end);
            if (start >= originalEnd - 0.0001)
                right = Math.Min(right, start);
        }
        return (left, right);
    }

    private double clampInsertStart(int track, int ignored, double start, double duration)
    {
        double oldStart = originalStart;
        double oldEnd = originalEnd;
        originalStart = start;
        originalEnd = start + duration;
        (double left, double right) = findBounds(track, ignored);
        originalStart = oldStart;
        originalEnd = oldEnd;
        return Math.Max(left, Math.Min(start, right - duration));
    }

    private int trackAt(double y) => y < HeaderHeight ? -1 : (int)((y - HeaderHeight) / TrackHeight);

    private double minimumDuration(JsonObject segment) => segment["type"]?.GetValue<string>() == "sound" ? 1.0 / frameRate() : 0.05;
    private double defaultDuration(string asset)
    {
        if (!AnimationEditor.isAudioAsset(asset))
            return 0.05;
        double duration = audioDuration(asset) ?? 0.1;
        return duration > 0 ? duration : 0.1;
    }

    private bool tryGetExactAudioDuration(string asset, out double duration)
    {
        duration = audioDuration(asset) ?? 0;
        return duration > 0;
    }

    private double? audioDuration(string asset)
    {
        if (!assetPaths.TryResolveAsset(asset, out string path))
            return null;
        if (!dragAudioDurations.TryGetValue(path, out double? duration))
        {
            duration = AnimationAudioPlayback.GetDuration(path);
            dragAudioDurations[path] = duration;
        }
        return duration;
    }

    private void clearDragAudioDurations()
    {
        dragAudioDurations.Clear();
        dragAudioPayload = null;
    }

    private bool tryBuildAssetSegments(string payload, int track, double dropTime, out List<JsonObject> segments)
    {
        segments = [];
        if (track < 0 || !tryResolveAssetIndexes(payload, out List<int> assetIndexes))
            return false;
        JsonArray assets = getData()["assets"] as JsonArray ?? new JsonArray();
        JsonArray existingTracks = getData()["timeLines"] as JsonArray ?? new JsonArray();
        bool batch = assetIndexes.Count > 1;
        double start = Math.Max(0, batch ? Math.Round(dropTime * 10.0) / 10.0 : snap(dropTime));
        double nextStart = start;
        foreach (int assetIndex in assetIndexes)
        {
            if (assetIndex < 0 || assetIndex >= assets.Count || assets[assetIndex] is not JsonValue assetValue
                || !assetValue.TryGetValue<string>(out string? asset) || string.IsNullOrWhiteSpace(asset))
            {
                segments.Clear();
                return false;
            }
            bool sound = AnimationEditor.isAudioAsset(asset);
            double duration;
            if (sound && batch)
            {
                if (!tryGetExactAudioDuration(asset, out duration))
                {
                    segments.Clear();
                    return false;
                }
            }
            else
                duration = sound ? defaultDuration(asset) : 0.05;
            double originalAudioDuration = duration;
            if (sound && !batch && track < existingTracks.Count && existingTracks[track] is JsonObject trackData
                && trackData["timeSegments"] is JsonArray existing)
            {
                foreach (JsonNode? node in existing)
                {
                    if (node is not JsonObject other)
                        continue;
                    double otherStart = JsonScalar.Number((other["startFrame"] as JsonObject)?["time"]);
                    if (otherStart > nextStart)
                        duration = Math.Min(duration, otherStart - nextStart);
                }
                originalAudioDuration = duration;
            }
            JsonObject segment = new()
            {
                ["type"] = sound ? "sound" : "frame",
                ["asset"] = assetIndex,
                ["startFrame"] = AnimationFrameData.Create(nextStart),
                ["endFrame"] = AnimationFrameData.Create(nextStart + duration),
            };
            if (sound)
                segment["originalDuration"] = originalAudioDuration;
            else
                segment["flipX"] = false;
            segments.Add(segment);
            nextStart += duration;
        }
        if (segments.Count == 0 || overlaps(track, start, nextStart, -1))
        {
            segments.Clear();
            return false;
        }
        return true;
    }

    private bool tryResolveAssetIndexes(string payload, out List<int> assetIndexes)
    {
        assetIndexes = [];
        JsonArray assets = getData()["assets"] as JsonArray ?? new JsonArray();
        if (!payload.StartsWith(AssetDragPrefix, StringComparison.Ordinal))
        {
            for (int index = 0; index < assets.Count; index += 1)
            {
                if (string.Equals(assets[index]?.GetValue<string>(), payload, StringComparison.Ordinal))
                {
                    assetIndexes.Add(index);
                    return true;
                }
            }
            return false;
        }
        string json = payload[AssetDragPrefix.Length..].Trim();
        if (json.Length < 2 || json[0] != '[' || json[^1] != ']')
            return false;
        string values = json[1..^1].Trim();
        if (values.Length == 0)
            return false;
        HashSet<int> unique = [];
        foreach (string value in values.Split(','))
        {
            if (!int.TryParse(value.Trim(), NumberStyles.Integer, CultureInfo.InvariantCulture, out int index)
                || index < 0 || index >= assets.Count)
            {
                assetIndexes.Clear();
                return false;
            }
            unique.Add(index);
        }
        assetIndexes.AddRange(unique.Order());
        return assetIndexes.Count > 0;
    }

    private void insertAssetSegments(int track, List<JsonObject> segments)
    {
        JsonArray tracks = lines(true);
        while (tracks.Count <= track)
            tracks.Add(new JsonObject { ["timeSegments"] = new JsonArray() });
        JsonObject trackData = (JsonObject)tracks[track]!;
        if (trackData["timeSegments"] is not JsonArray target)
        {
            target = new JsonArray();
            trackData["timeSegments"] = target;
        }
        foreach (JsonObject segment in segments)
            target.Add(segment);
        index.RefreshTrack(getData(), track);
        SetSegmentSelection(track, target.Count - 1);
        TimeTags.ClearSelection();
        SegmentSelected?.Invoke(SelectedTrack, SelectedSegment);
        SegmentChanged?.Invoke();
        Refresh();
    }

    private void updateCanvasSize()
    {
        double contentEnd = Math.Max(5.0, Math.Max(index.Duration, TimeTags.MaximumTime));
        Width = (contentEnd + 1) * PixelsPerSecond;
        Height = HeaderHeight + (Math.Max(5, index.TrackCount) + 1) * TrackHeight;
    }

    private JsonObject? segmentAt(int track, int segment)
    {
        return track >= 0 && track < lines().Count && lines()[track] is JsonObject line && line["timeSegments"] is JsonArray segments
            && segment >= 0 && segment < segments.Count ? segments[segment] as JsonObject : null;
    }

    private JsonArray lines(bool create = false)
    {
        JsonObject data = getData();
        if (data["timeLines"] is JsonArray lines)
            return lines;
        lines = new JsonArray();
        if (create)
            data["timeLines"] = lines;
        return lines;
    }

    private int frameRate() => Math.Max(1, (int)JsonScalar.Number(getData()["frameRate"], 30));
    private double snap(double time) => Math.Round(time * frameRate()) / frameRate();
    private readonly record struct TimelineZoomAnchor(
        double Time,
        double ContentY,
        Point ViewportPoint);
}
