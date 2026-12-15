using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Layout;
using Avalonia.Media;
using Ludork.Services;
using Ludork.Views.Utils;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;
using System.Threading.Tasks;

namespace Ludork.Controls;

internal sealed class TimeTagTrack : Control
{
    internal const double TrackHeight = 28;
    private readonly ProjectDataStore gameData;
    private readonly EditorDocument? document;
    private readonly Func<JsonObject> getData;
    private readonly Func<double, double> snap;
    private readonly AnimationTimeTagCache tagCache = new();
    private readonly List<AnimationTimeTagLayout> visibleTags = [];
    private readonly SolidColorBrush tagBrush = new(Color.Parse("#5ad1c4"));
    private readonly SolidColorBrush selectedTagBrush = new(Color.Parse("#ffd166"));
    private readonly Pen selectedTagPen = new(Brushes.White, 1);
    private readonly StreamGeometry tagGeometry = createTagGeometry();
    private readonly Pen tagConnectorPen = new(new SolidColorBrush(Color.Parse("#5ad1c4")), 1);
    private readonly Pen selectedTagConnectorPen = new(new SolidColorBrush(Color.Parse("#ffd166")), 1);
    private Rect viewport;
    private double pixelsPerSecond = 1;
    private double inset;
    private JsonObject? dragged;
    private double pointerStart;
    private double initialTime;
    private long historyGesture;
    private bool moved;

    public TimeTagTrack(ProjectDataStore gameData, EditorDocument? document, Func<JsonObject> getData, Func<double, double> snap)
    {
        this.gameData = gameData;
        this.document = document;
        this.getData = getData;
        this.snap = snap;
        Height = TrackHeight;
        VerticalAlignment = VerticalAlignment.Top;
        Focusable = true;
        ClipToBounds = true;
        EffectiveViewportChanged += (_, args) =>
        {
            viewport = args.EffectiveViewport;
            InvalidateVisual();
        };
        ContextRequested += onContextRequested;
        LostFocus += (_, _) => endDrag();
        PointerCaptureLost += (_, _) => endDrag();
        ActualThemeVariantChanged += onTextStyleChanged;
    }

    public event Action? Changed;
    public event Action? SelectionChanged;
    public event Action<double>? Seek;
    public double MaximumTime => tagCache.MaximumTime;
    public int SelectedIndex { get; private set; } = -1;
    public JsonObject? Selected => SelectedIndex >= 0 && getData()["timeTags"] is JsonArray tags && SelectedIndex < tags.Count
        ? tags[SelectedIndex] as JsonObject : null;

    public void ClearSelection()
    {
        if (SelectedIndex >= 0)
            select(-1);
    }

    private void select(int index)
    {
        SelectedIndex = index;
        SelectionChanged?.Invoke();
        InvalidateVisual();
    }

    public void SetScale(double scale, double inset = 0)
    {
        if (scale <= 0 || (pixelsPerSecond == scale && this.inset == inset))
            return;
        this.inset = inset;
        pixelsPerSecond = scale;
        tagCache.SetScale(scale, inset > 0 ? Bounds.Width - 2 * inset : double.PositiveInfinity);
        InvalidateVisual();
    }

    public void Refresh() => refresh(Selected);

    private void refresh(JsonObject? selected)
    {
        JsonArray tags = timeTags();
        int index = sortTimeTags(tags, selected);
        tagCache.Reset(tags);
        select(index);
    }

    private void commit(JsonObject? selected)
    {
        refresh(selected);
        Changed?.Invoke();
    }

    public async Task AddAsync(double time)
    {
        if (TopLevel.GetTopLevel(this) is not Window owner)
            return;
        string? tag = await SingleRowDialog.ShowAsync(owner, LocaleService.Get("ADD_TIME_TAG"),
            LocaleService.Get("TIME_TAG_NAME"), Array.Empty<string>());
        if (tag is null)
            return;
        JsonObject item = new() { ["tag"] = tag, ["time"] = time };
        timeTags(true).Add(item);
        commit(item);
        Focus();
    }

    public async Task RenameSelectedAsync()
    {
        if (TopLevel.GetTopLevel(this) is not Window owner || Selected is not JsonObject item)
            return;
        string? tag = await SingleRowDialog.ShowAsync(owner, LocaleService.Get("RENAME_TIME_TAG"),
            LocaleService.Get("TIME_TAG_NAME"), Array.Empty<string>(), JsonScalar.String(item["tag"]) ?? string.Empty);
        if (tag is not null && ReferenceEquals(item, Selected))
        {
            item["tag"] = tag;
            commit(item);
        }
        Focus();
    }

    public void DeleteSelected()
    {
        if (Selected is null)
            return;
        timeTags().RemoveAt(SelectedIndex);
        commit(null);
    }

    protected override void OnAttachedToVisualTree(VisualTreeAttachmentEventArgs args)
    {
        base.OnAttachedToVisualTree(args);
        LocaleService.LanguageChanged += onTextStyleChanged;
    }

    protected override void OnDetachedFromVisualTree(VisualTreeAttachmentEventArgs args)
    {
        endDrag();
        LocaleService.LanguageChanged -= onTextStyleChanged;
        base.OnDetachedFromVisualTree(args);
    }

    private void onTextStyleChanged(object? sender, EventArgs args)
    {
        tagCache.RefreshText();
        InvalidateVisual();
    }

    public override void Render(DrawingContext context)
    {
        Rect visible = new Rect(Bounds.Size).Intersect(viewport);
        if (visible.Width <= 0 || visible.Height <= 0)
            return;
        context.FillRectangle(Brushes.Transparent, visible);
        using IDisposable offset = context.PushTransform(Matrix.CreateTranslation(inset, 0));
        tagCache.Query(visible.Left - inset - 1, visible.Right - inset + 1, visibleTags);
        foreach (AnimationTimeTagLayout tag in visibleTags)
        {
            bool selected = tag.Index == SelectedIndex;
            IBrush brush = selected ? selectedTagBrush : tagBrush;
            if (Math.Abs(tag.MarkerX - tag.ActualX) > 0.01)
                context.DrawLine(selected ? selectedTagConnectorPen : tagConnectorPen, new Point(tag.ActualX, TrackHeight - 1), new Point(tag.MarkerX, TrackHeight - 1));
            using (context.PushTransform(Matrix.CreateTranslation(tag.MarkerX, 0)))
                context.DrawGeometry(brush, selected ? selectedTagPen : null, tagGeometry);
            double labelX = tag.Right + inset <= Bounds.Width ? tag.MarkerX + 7 : tag.MarkerX - 7 - tag.Label.Width;
            context.DrawText(selected ? tag.SelectedLabel : tag.Label, new Point(labelX, 2));
        }
    }

    private static StreamGeometry createTagGeometry()
    {
        StreamGeometry geometry = new();
        using StreamGeometryContext path = geometry.Open();
        path.BeginFigure(new Point(0, TrackHeight), true);
        path.LineTo(new Point(-6, TrackHeight - 9));
        path.LineTo(new Point(6, TrackHeight - 9));
        path.EndFigure(true);
        return geometry;
    }

    private int hitTimeTag(Point position)
    {
        if (position.Y < 0 || position.Y >= TrackHeight)
            return -1;
        int result = -1;
        double distance = 8;
        double x = position.X - inset;
        tagCache.Query(x - distance, x + distance, visibleTags);
        foreach (AnimationTimeTagLayout tag in visibleTags)
        {
            double currentDistance = Math.Abs(x - tag.MarkerX);
            if (currentDistance <= distance)
            {
                result = tag.Index;
                distance = currentDistance;
            }
        }
        return result;
    }

    protected override void OnPointerPressed(PointerPressedEventArgs e)
    {
        Point position = e.GetPosition(this);
        PointerPointProperties properties = e.GetCurrentPoint(this).Properties;
        if (!properties.IsLeftButtonPressed || properties.IsRightButtonPressed)
        {
            base.OnPointerPressed(e);
            return;
        }
        endDrag();
        int index = hitTimeTag(position);
        if (index < 0)
        {
            ClearSelection();
            return;
        }
        e.Handled = true;
        Focus();
        select(index);
        if (e.ClickCount == 2)
        {
            _ = RenameSelectedAsync();
            return;
        }
        dragged = Selected;
        initialTime = JsonScalar.Number(dragged?["time"]);
        pointerStart = position.X;
        Seek?.Invoke(initialTime);
        e.Pointer.Capture(this);
    }

    protected override void OnPointerMoved(PointerEventArgs e)
    {
        if (dragged is null || !e.GetCurrentPoint(this).Properties.IsLeftButtonPressed)
            return;
        e.Handled = true;
        double delta = e.GetPosition(this).X - pointerStart;
        if (!moved && Math.Abs(delta) < 1)
            return;
        double next = Math.Max(0, snap(initialTime + delta / pixelsPerSecond));
        if (Math.Abs(next - JsonScalar.Number(dragged["time"])) <= 0.000001)
            return;
        if (!gameData.IsHistoryGestureActive(historyGesture))
            historyGesture = gameData.BeginHistoryGesture(flushDrag);
        dragged["time"] = next;
        moved = true;
        if (document is not null)
            gameData.MarkHistoryGestureChanged(historyGesture, document);
        tagCache.UpdateTime(SelectedIndex);
        InvalidateVisual();
        Seek?.Invoke(next);
    }

    protected override void OnPointerReleased(PointerReleasedEventArgs e)
    {
        if (dragged is null)
        {
            base.OnPointerReleased(e);
            return;
        }
        endDrag();
        e.Pointer.Capture(null);
        e.Handled = true;
    }

    private void endDrag()
    {
        flushDrag();
        gameData.EndHistoryGesture(historyGesture);
        historyGesture = 0;
        dragged = null;
    }

    private void flushDrag()
    {
        if (!moved || dragged is null)
            return;
        moved = false;
        commit(dragged);
    }

    private void onContextRequested(object? sender, ContextRequestedEventArgs args)
    {
        int index = args.TryGetPosition(this, out Point position) ? hitTimeTag(position) : SelectedIndex;
        if (index < 0)
            return;
        Focus();
        select(index);
        MenuItem rename = new() { Header = LocaleService.Get("RENAME_TIME_TAG") };
        rename.Click += async (_, _) => await RenameSelectedAsync();
        MenuItem delete = new() { Header = LocaleService.Get("DELETE") };
        delete.Click += (_, _) => DeleteSelected();
        ContextMenu menu = new() { ItemsSource = new object[] { rename, delete } };
        menu.Open(this);
        args.Handled = true;
    }

    protected override void OnKeyDown(KeyEventArgs e)
    {
        if (Selected is not null && e.Key == Key.F2)
        {
            _ = RenameSelectedAsync();
            e.Handled = true;
        }
        else if (Selected is not null && e.Key is Key.Delete or Key.Back)
        {
            DeleteSelected();
            e.Handled = true;
        }
        else
            base.OnKeyDown(e);
    }

    private JsonArray timeTags(bool create = false)
    {
        JsonObject data = getData();
        if (data["timeTags"] is JsonArray tags)
            return tags;
        tags = new JsonArray();
        if (create)
            data["timeTags"] = tags;
        return tags;
    }

    private static int sortTimeTags(JsonArray tags, JsonObject? selected)
    {
        List<JsonNode?> ordered = tags
            .OrderBy(node => node is JsonObject timeTag ? JsonScalar.Number(timeTag["time"]) : double.PositiveInfinity)
            .ToList();
        tags.Clear();
        int selectedIndex = -1;
        for (int index = 0; index < ordered.Count; index += 1)
        {
            JsonNode? node = ordered[index];
            tags.Add(node);
            if (ReferenceEquals(node, selected))
                selectedIndex = index;
        }
        return selectedIndex;
    }
}
