using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Input;
using Avalonia.Layout;
using Avalonia.Media;
using Ludork.Services;
using System;
using System.Collections.Generic;
using System.Globalization;

namespace Ludork.Views;

internal sealed partial class PerformanceMonitorCanvas : Decorator
{
    private const double HistorySeconds = 30.0;
    private const double VisibleSeconds = 5.0;
    private const double GraphLeft = 42.0;
    private const double GraphRight = 12.0;
    private const double GraphTop = 43.0;
    private static readonly Typeface typeface = new("Arial");
    private static readonly IBrush backgroundBrush = Ludork.Services.EditorTheme.Brush("Background");
    private static readonly IBrush panelBrush = EditorTheme.Brush("Surface");
    private static readonly IBrush waitingBrush = new SolidColorBrush(Color.Parse("#b4b4b4"));
    private static readonly IBrush labelBrush = new SolidColorBrush(Color.Parse("#c8c8c8"));
    private static readonly IBrush mutedBrush = new SolidColorBrush(Color.Parse("#9e9e9e"));
    private static readonly IBrush whiteBrush = Brushes.White;
    private static readonly IBrush liveBrush = new SolidColorBrush(Color.Parse("#2e7d32"));
    private static readonly IBrush inactiveActionBrush = new SolidColorBrush(Color.Parse("#3a3a3a"));
    private static readonly Pen panelPen = new(new SolidColorBrush(Color.Parse("#484848")), 1);
    private static readonly Pen dividerPen = new(EditorTheme.Brush("Border"), 1);
    private static readonly Pen gridPen = new(
        new SolidColorBrush(Color.Parse("#5b5b5b")),
        1,
        DashStyle.Dash);
    private static readonly Pen curvePen = new(new SolidColorBrush(Color.Parse("#00e676")), 1.5);
    private static readonly Pen targetPen = new(
        new SolidColorBrush(Color.Parse("#64b5f6")),
        1,
        DashStyle.Dash);
    private static readonly Pen liveSelectionPen = new(new SolidColorBrush(Color.Parse("#69f0ae")), 1);
    private static readonly Pen lockedSelectionPen = new(new SolidColorBrush(Color.Parse("#ffb74d")), 1.5);
    private static readonly Pen previewSelectionPen = new(
        new SolidColorBrush(Color.Parse("#ffff00")),
        1,
        DashStyle.Dash);
    private readonly List<FrameEntry> mainFrames = [];
    private readonly List<LogicTickTiming> logicTicks = [];
    private readonly ScrollBar history = new()
    {
        Orientation = Orientation.Horizontal,
        AllowAutoHide = false,
        Visibility = ScrollBarVisibility.Visible,
        ViewportSize = VisibleSeconds,
        SmallChange = 0.5,
        LargeChange = VisibleSeconds,
        IsVisible = false,
    };
    private double? lockedFrameTime;
    private (double Minimum, double Maximum)? frozenRange;
    private double? hoveredFrameTime;
    private Rect graphBounds;
    private Rect liveActionBounds;

    public PerformanceMonitorCanvas()
    {
        ClipToBounds = true;
        Focusable = true;
        Child = history;
        history.Scroll += (_, args) => scrollTo(args.NewValue);
        PointerExited += (_, _) =>
        {
            hoveredFrameTime = null;
            Cursor = Cursor.Default;
            InvalidateVisual();
        };
    }

    public void ClearData()
    {
        mainFrames.Clear();
        logicTicks.Clear();
        followLive();
    }

    public void AddSample(PerformanceSample sample, bool gap)
    {
        if (sample.ProtocolVersion != PerformanceSample.CurrentProtocolVersion)
            return;
        double memory = double.IsFinite(sample.MemoryMegabytes)
            ? Math.Max(0.0, sample.MemoryMegabytes)
            : 0.0;
        double? targetFps = sample.TargetFps is double currentTarget
            && double.IsFinite(currentTarget)
            && currentTarget > 0
            ? currentTarget
            : null;
        if (sample.MainFrames.Count != 0 && mainFrames.Count != 0
            && sample.MainFrames[0].Time <= mainFrames[^1].Frame.Time)
            ClearData();
        foreach (MainFrameTiming frame in sample.MainFrames)
        {
            if (!double.IsFinite(frame.Time)
                || frame.Time < 0
                || !double.IsFinite(frame.Interval)
                || frame.Interval < 0
                || !double.IsFinite(frame.Active)
                || frame.Active < 0
                || mainFrames.Count != 0 && frame.Time <= mainFrames[^1].Frame.Time)
            {
                gap = true;
                continue;
            }
            if (!gap && mainFrames.Count != 0 && frame.Interval > 0)
            {
                FrameEntry previous = mainFrames[^1];
                double elapsed = (frame.Time - previous.Frame.Time) * 1000.0;
                if (Math.Abs(elapsed - frame.Interval) <= Math.Max(0.01, frame.Time * 0.000001))
                    previous.Interval = frame.Interval;
            }
            gap = false;
            mainFrames.Add(new FrameEntry(
                frame,
                memory,
                targetFps,
                Math.Max(0L, sample.DroppedLogicTicks)));
        }
        foreach (LogicTickTiming tick in sample.LogicTicks)
        {
            if (double.IsFinite(tick.Time) && tick.Time >= 0)
                logicTicks.Add(tick);
        }
        logicTicks.Sort((left, right) => left.Time.CompareTo(right.Time));
        trimHistory();
        updateHistory();
    }

    private void followLive()
    {
        frozenRange = null;
        lockedFrameTime = null;
        hoveredFrameTime = null;
        updateHistory();
    }

    private void updateHistory()
    {
        if (mainFrames.Count == 0)
        {
            frozenRange = null;
            lockedFrameTime = null;
            hoveredFrameTime = null;
            history.IsVisible = false;
            InvalidateVisual();
            return;
        }
        double oldest = mainFrames[0].Frame.Time;
        double latest = mainFrames[^1].Frame.Time;
        if (lockedFrameTime < oldest)
            lockedFrameTime = null;
        if (frozenRange is { } range && range.Minimum < oldest)
        {
            if (latest - oldest > VisibleSeconds)
                frozenRange = (oldest, oldest + VisibleSeconds);
            else if (lockedFrameTime is null)
                frozenRange = null;
        }
        (double minimum, double maximum) = getGraphTimeRange();
        if (hoveredFrameTime < minimum || hoveredFrameTime > maximum)
            hoveredFrameTime = null;
        history.Maximum = Math.Max(0, latest - oldest - VisibleSeconds);
        history.Value = frozenRange is null ? history.Maximum : minimum - oldest;
        history.IsVisible = history.Maximum > 0;
        InvalidateVisual();
    }

    private void scrollTo(double offset)
    {
        if (mainFrames.Count == 0 || offset >= history.Maximum)
        {
            followLive();
            return;
        }
        double start = mainFrames[0].Frame.Time + Math.Max(0, offset);
        frozenRange = (start, start + VisibleSeconds);
        lockedFrameTime = null;
        hoveredFrameTime = null;
        updateHistory();
    }

    protected override void OnPointerWheelChanged(PointerWheelEventArgs args)
    {
        base.OnPointerWheelChanged(args);
        if (!history.IsVisible || !graphBounds.Contains(args.GetPosition(this)))
            return;
        double delta = args.Delta.Y != 0 ? args.Delta.Y : args.Delta.X;
        scrollTo(history.Value - delta * history.SmallChange);
        args.Handled = true;
    }

    protected override Size ArrangeOverride(Size finalSize)
    {
        double dividerY = getDividerY(new Rect(finalSize));
        double height = history.DesiredSize.Height;
        history.Arrange(new Rect(GraphLeft, dividerY - height, Math.Max(1, finalSize.Width - GraphLeft - GraphRight), height));
        return finalSize;
    }

    public override void Render(DrawingContext context)
    {
        base.Render(context);
        Rect bounds = new(Bounds.Size);
        context.FillRectangle(backgroundBrush, bounds);
        double dividerY = getDividerY(bounds);
        graphBounds = new Rect(
            GraphLeft,
            GraphTop,
            Math.Max(1.0, bounds.Width - GraphLeft - GraphRight),
            Math.Max(1.0, dividerY - GraphTop - 14.0 - history.DesiredSize.Height));
        liveActionBounds = new Rect(Math.Max(8.0, bounds.Right - 104.0), 8.0, 92.0, 24.0);
        drawLiveAction(context);
        if (mainFrames.Count == 0)
        {
            drawMessage(context, bounds, "PERFORMANCE_MONITOR_WAITING");
            return;
        }

        (double minimumTime, double maximumTime) = getGraphTimeRange();
        FpsStatistics statistics = getFpsStatistics(minimumTime, maximumTime);
        FrameEntry? selectedFrame = statistics.IntervalCount > 0 ? getSelectedFrame() : null;
        drawHeader(context, statistics, selectedFrame);
        drawFpsGrid(context, statistics.AxisMaximum);
        drawTimeLabels(context, minimumTime, maximumTime);
        context.DrawLine(dividerPen, new Point(0, dividerY), new Point(bounds.Right, dividerY));
        if (selectedFrame is null)
        {
            drawMessage(context, graphBounds, "PERFORMANCE_MONITOR_NO_INTERVALS");
            return;
        }

        SelectionMode selectionMode = getSelectionMode();
        drawTargetFps(context, selectedFrame, statistics.AxisMaximum);
        drawFpsCurve(context, minimumTime, maximumTime, statistics.AxisMaximum);
        drawSelection(context, selectedFrame, selectionMode, minimumTime, maximumTime, statistics.AxisMaximum);
        drawFrameDetails(context, bounds, dividerY, selectedFrame, selectionMode);
    }

    protected override void OnPointerMoved(PointerEventArgs args)
    {
        base.OnPointerMoved(args);
        Point position = args.GetPosition(this);
        bool interactive = graphBounds.Contains(position) || liveActionBounds.Contains(position);
        Cursor = interactive ? new Cursor(StandardCursorType.Hand) : Cursor.Default;
        if (lockedFrameTime is not null || !graphBounds.Contains(position) || mainFrames.Count == 0)
        {
            if (hoveredFrameTime is not null)
            {
                hoveredFrameTime = null;
                InvalidateVisual();
            }
            return;
        }
        double? time = findNearestFrame(position.X)?.Frame.Time;
        if (hoveredFrameTime == time)
            return;
        hoveredFrameTime = time;
        InvalidateVisual();
    }

    protected override void OnPointerPressed(PointerPressedEventArgs args)
    {
        base.OnPointerPressed(args);
        PointerPoint point = args.GetCurrentPoint(this);
        if (!point.Properties.IsLeftButtonPressed)
            return;
        if (liveActionBounds.Contains(point.Position))
        {
            followLive();
            Focus();
            args.Handled = true;
            return;
        }
        if (!graphBounds.Contains(point.Position) || mainFrames.Count == 0
            || findNearestFrame(point.Position.X) is not FrameEntry frame)
            return;
        if (lockedFrameTime == frame.Frame.Time)
            followLive();
        else
        {
            frozenRange = getGraphTimeRange();
            lockedFrameTime = frame.Frame.Time;
        }
        hoveredFrameTime = null;
        Focus();
        args.Handled = true;
        InvalidateVisual();
    }

    private void trimHistory()
    {
        double latestTime = double.MinValue;
        if (mainFrames.Count != 0)
            latestTime = Math.Max(latestTime, mainFrames[^1].Frame.Time);
        if (logicTicks.Count != 0)
            latestTime = Math.Max(latestTime, logicTicks[^1].Time);
        if (!double.IsFinite(latestTime))
            return;
        double minimumTime = latestTime - HistorySeconds;
        mainFrames.RemoveAll(value => value.Frame.Time < minimumTime);
        logicTicks.RemoveAll(value => value.Time < minimumTime);
    }

    private FrameEntry? getSelectedFrame()
    {
        if (lockedFrameTime is double lockedTime && findFrame(lockedTime) is FrameEntry locked)
            return locked;
        if (hoveredFrameTime is double hoverTime && findFrame(hoverTime) is FrameEntry hovered)
            return hovered;
        return frozenRange is null ? mainFrames.FindLast(entry => entry.Interval > 0) : findNearestFrame(graphBounds.Right);
    }

    private SelectionMode getSelectionMode()
    {
        if (lockedFrameTime is not null)
            return SelectionMode.Locked;
        if (hoveredFrameTime is not null)
            return SelectionMode.Preview;
        return frozenRange is null ? SelectionMode.Live : SelectionMode.History;
    }

    private FrameEntry? findFrame(double time)
    {
        foreach (FrameEntry frame in mainFrames)
        {
            if (frame.Frame.Time == time)
                return frame;
        }
        return null;
    }

    private FrameEntry? findNearestFrame(double x)
    {
        (double minimumTime, double maximumTime) = getGraphTimeRange();
        double targetTime = minimumTime
            + Math.Clamp((x - graphBounds.Left) / graphBounds.Width, 0.0, 1.0)
            * (maximumTime - minimumTime);
        FrameEntry? closest = null;
        double closestDistance = double.MaxValue;
        for (int index = 0; index < mainFrames.Count; index += 1)
        {
            FrameEntry candidate = mainFrames[index];
            if (candidate.Interval <= 0 || candidate.Frame.Time < minimumTime || candidate.Frame.Time > maximumTime)
                continue;
            double distance = Math.Abs(candidate.Frame.Time - targetTime);
            if (distance >= closestDistance)
                continue;
            closest = candidate;
            closestDistance = distance;
        }
        return closest;
    }

    private (double Minimum, double Maximum) getGraphTimeRange() => frozenRange ?? liveRange();

    private (double Minimum, double Maximum) liveRange()
    {
        double maximum = mainFrames[^1].Frame.Time;
        double minimum = Math.Max(mainFrames[0].Frame.Time, maximum - VisibleSeconds);
        if (maximum - minimum < 0.001)
        {
            minimum = Math.Max(0.0, maximum - 1.0);
            if (maximum - minimum < 0.001)
                maximum = minimum + 1.0;
        }
        return (minimum, maximum);
    }

    private FpsStatistics getFpsStatistics(double minimumTime, double maximumTime)
    {
        double minimum = double.MaxValue;
        double maximum = 0.0;
        double totalInterval = 0.0;
        int frames = 0;
        int count = 0;
        foreach (FrameEntry entry in mainFrames)
        {
            if (entry.Frame.Time < minimumTime || entry.Frame.Time > maximumTime)
                continue;
            frames++;
            double fps = entry.Fps;
            if (fps <= 0)
                continue;
            minimum = Math.Min(minimum, fps);
            maximum = Math.Max(maximum, fps);
            totalInterval += entry.Interval;
            count += 1;
        }
        if (count == 0)
            return new FpsStatistics(0.0, 0.0, 0.0, 65.0, frames, 0);
        return new FpsStatistics(
            count * 1000.0 / totalInterval,
            minimum,
            maximum,
            Math.Max(65.0, maximum * 1.1),
            frames,
            count);
    }

    private void drawHeader(
        DrawingContext context,
        FpsStatistics statistics,
        FrameEntry? selectedFrame)
    {
        string formatFps(double fps) => statistics.IntervalCount == 0 ? "—" : fps.ToString("F1", CultureInfo.CurrentCulture);
        string text = LocaleService.Get("PERFORMANCE_MONITOR_FRAME_STATS")
            .Replace("{avg:.1f}", formatFps(statistics.Average), StringComparison.Ordinal)
            .Replace("{max:.1f}", formatFps(statistics.Maximum), StringComparison.Ordinal)
            .Replace("{min:.1f}", formatFps(statistics.Minimum), StringComparison.Ordinal)
            .Replace("{memory:.1f}", formatMemory(selectedFrame?.MemoryMegabytes ?? 0, "F1"), StringComparison.Ordinal)
            .Replace("{count}", statistics.FrameCount.ToString(CultureInfo.CurrentCulture), StringComparison.Ordinal)
            .Replace("{intervals}", statistics.IntervalCount.ToString(CultureInfo.CurrentCulture), StringComparison.Ordinal);
        using (context.PushClip(new Rect(
            0.0,
            0.0,
            Math.Max(1.0, liveActionBounds.Left - 8.0),
            GraphTop)))
        {
            context.DrawText(createText(text, 9, whiteBrush), new Point(10, 7));
            context.DrawText(
                createText(LocaleService.Get("PERFORMANCE_MONITOR_INTERACTION_HINT"), 8, mutedBrush),
                new Point(10, 24));
        }
    }

    private void drawLiveAction(DrawingContext context)
    {
        IBrush brush = frozenRange is null ? liveBrush : inactiveActionBrush;
        context.DrawRectangle(brush, panelPen, liveActionBounds, 4, 4);
        FormattedText text = createText(LocaleService.Get("PERFORMANCE_MONITOR_LIVE_ACTION"), 9, whiteBrush);
        context.DrawText(text, new Point(
            liveActionBounds.Left + Math.Max(0.0, (liveActionBounds.Width - text.Width) / 2.0),
            liveActionBounds.Top + Math.Max(0.0, (liveActionBounds.Height - text.Height) / 2.0)));
    }

    private void drawFpsGrid(DrawingContext context, double maximum)
    {
        context.DrawRectangle(null, panelPen, graphBounds);
        int lines = Math.Clamp((int)(graphBounds.Height / 18.0), 2, 8);
        double step = 30.0 * Math.Ceiling(maximum / lines / 30.0);
        for (int index = 1; index <= lines; index++)
        {
            double mark = index * step;
            if (mark > maximum || !double.IsFinite(mark))
                break;
            double y = graphBounds.Bottom - mark / maximum * graphBounds.Height;
            context.DrawLine(gridPen, new Point(graphBounds.Left, y), new Point(graphBounds.Right, y));
            FormattedText label = createText(mark.ToString(CultureInfo.InvariantCulture), 8, labelBrush);
            context.DrawText(label, new Point(5, y - label.Height / 2.0));
        }
    }

    private void drawTargetFps(DrawingContext context, FrameEntry selectedFrame, double maximum)
    {
        if (selectedFrame.TargetFps is not double target || target <= 0)
            return;
        double y = graphBounds.Bottom - target / maximum * graphBounds.Height;
        if (y < graphBounds.Top || y > graphBounds.Bottom)
            return;
        context.DrawLine(targetPen, new Point(graphBounds.Left, y), new Point(graphBounds.Right, y));
    }

    private void drawFpsCurve(
        DrawingContext context,
        double minimumTime,
        double maximumTime,
        double maximumFps)
    {
        Point? previous = null;
        foreach (FrameEntry entry in mainFrames)
        {
            if (entry.Frame.Time < minimumTime || entry.Frame.Time > maximumTime)
            {
                previous = null;
                continue;
            }
            double fps = entry.Fps;
            if (fps <= 0)
            {
                previous = null;
                continue;
            }
            Point current = new(
                timeToX(entry.Frame.Time, minimumTime, maximumTime),
                graphBounds.Bottom - Math.Clamp(fps / maximumFps, 0.0, 1.0) * graphBounds.Height);
            if (previous is Point start)
                context.DrawLine(curvePen, start, current);
            else
                context.DrawEllipse(curvePen.Brush, null, current, 1.5, 1.5);
            previous = current;
        }
    }

    private void drawTimeLabels(DrawingContext context, double minimumTime, double maximumTime)
    {
        FormattedText left = createText(minimumTime.ToString("F1", CultureInfo.CurrentCulture) + "s", 7, mutedBrush);
        FormattedText right = createText(maximumTime.ToString("F1", CultureInfo.CurrentCulture) + "s", 7, mutedBrush);
        context.DrawText(left, new Point(graphBounds.Left, graphBounds.Bottom + 1.0));
        context.DrawText(right, new Point(graphBounds.Right - right.Width, graphBounds.Bottom + 1.0));
    }

    private void drawSelection(
        DrawingContext context,
        FrameEntry frame,
        SelectionMode mode,
        double minimumTime,
        double maximumTime,
        double maximumFps)
    {
        double fps = frame.Fps;
        double x = timeToX(frame.Frame.Time, minimumTime, maximumTime);
        double y = graphBounds.Bottom - Math.Clamp(fps / maximumFps, 0.0, 1.0) * graphBounds.Height;
        Pen pen = mode switch
        {
            SelectionMode.Preview => previewSelectionPen,
            SelectionMode.Locked => lockedSelectionPen,
            _ => liveSelectionPen,
        };
        context.DrawLine(pen, new Point(x, graphBounds.Top), new Point(x, graphBounds.Bottom));
        context.DrawEllipse(pen.Brush, null, new Point(x, y), 3.0, 3.0);
        string text = frame.Frame.Time.ToString("F3", CultureInfo.CurrentCulture)
            + "s  "
            + fps.ToString("F1", CultureInfo.CurrentCulture)
            + " FPS";
        FormattedText formatted = createText(text, 8, whiteBrush);
        double left = x + 7.0;
        if (left + formatted.Width + 8.0 > graphBounds.Right)
            left = x - formatted.Width - 15.0;
        double top = Math.Clamp(y - formatted.Height - 8.0, graphBounds.Top + 3.0, graphBounds.Bottom - formatted.Height - 7.0);
        Rect tooltip = new(left, top, formatted.Width + 8.0, formatted.Height + 5.0);
        context.DrawRectangle(new SolidColorBrush(Color.Parse("#d0000000")), null, tooltip, 3, 3);
        context.DrawText(formatted, new Point(left + 4.0, top + 2.0));
    }

    private static string getSelectionModeText(SelectionMode mode)
    {
        return mode switch
        {
            SelectionMode.Preview => LocaleService.Get("PERFORMANCE_MONITOR_PREVIEW"),
            SelectionMode.History => LocaleService.Get("PERFORMANCE_MONITOR_HISTORY"),
            SelectionMode.Locked => LocaleService.Get("PERFORMANCE_MONITOR_LOCKED"),
            _ => LocaleService.Get("PERFORMANCE_MONITOR_LIVE"),
        };
    }

    internal object? LatestSummary()
    {
        FrameEntry? latest = mainFrames.FindLast(entry => entry.Interval > 0);
        if (latest is null)
            return null;
        (double minimum, double maximum) = liveRange();
        FpsStatistics stats = getFpsStatistics(minimum, maximum);
        if (stats.IntervalCount == 0)
            return null;
        return new
        {
            timeSeconds = latest.Frame.Time,
            fps = latest.Fps,
            averageFps = stats.Average,
            minimumFps = stats.Minimum,
            maximumFps = stats.Maximum,
            stats.FrameCount,
            stats.IntervalCount,
            intervalMs = latest.Interval,
            activeMs = latest.Frame.Active,
            memoryMiB = latest.MemoryMegabytes > 0 ? latest.MemoryMegabytes : (double?)null,
            latest.TargetFps
        };
    }

    private static string formatMemory(double memory, string format) =>
        memory > 0 ? memory.ToString(format, CultureInfo.CurrentCulture) : "—";

    private static double duration(double value)
    {
        return double.IsFinite(value) ? Math.Max(0.0, value) : 0.0;
    }

    private double timeToX(double time, double minimumTime, double maximumTime)
    {
        double range = Math.Max(0.001, maximumTime - minimumTime);
        return graphBounds.Left + (time - minimumTime) / range * graphBounds.Width;
    }

    private static void drawMessage(DrawingContext context, Rect bounds, string key)
    {
        FormattedText text = createText(LocaleService.Get(key), 12, waitingBrush);
        Point origin = new(
            bounds.Left + Math.Max(0.0, (bounds.Width - text.Width) / 2.0),
            bounds.Top + Math.Max(0.0, (bounds.Height - text.Height) / 2.0));
        context.FillRectangle(backgroundBrush, new Rect(origin, new Size(text.Width, text.Height)).Inflate(5));
        context.DrawText(text, origin);
    }

    private static FormattedText createText(string text, double size, IBrush brush)
    {
        return new FormattedText(
            text,
            CultureInfo.CurrentCulture,
            FlowDirection.LeftToRight,
            typeface,
            size,
            brush);
    }

    private enum SelectionMode
    {
        Live,
        History,
        Preview,
        Locked,
    }

    private sealed record FrameEntry(
        MainFrameTiming Frame,
        double MemoryMegabytes,
        double? TargetFps,
        long DroppedLogicTicks)
    {
        public double Interval { get; set; }
        public double Fps => Interval > 0 ? 1000.0 / Interval : 0;
    }

    private sealed record FpsStatistics(
        double Average,
        double Minimum,
        double Maximum,
        double AxisMaximum,
        int FrameCount,
        int IntervalCount);
}
