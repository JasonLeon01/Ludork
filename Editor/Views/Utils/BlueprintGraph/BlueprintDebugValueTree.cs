using Avalonia;
using Avalonia.Collections;
using Avalonia.Controls;
using Avalonia.Controls.Presenters;
using Avalonia.Controls.Primitives;
using Avalonia.Controls.Templates;
using Avalonia.Data;
using Avalonia.Input;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Styling;
using Avalonia.VisualTree;
using CommunityToolkit.Mvvm.ComponentModel;
using Ludork.Services;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading.Tasks;

namespace Ludork.Views.Utils.BlueprintGraph;

internal sealed class BlueprintDebugValueTree : TreeView
{
    private abstract class Entry : ObservableObject
    {
        public bool Expanded { get; set; }
    }

    private sealed class Row(string kind, string name, string text, BlueprintDebugWatch? watch,
        BlueprintDebugValue? value, bool bound) : Entry
    {
        private IBrush nameBrush = EditorTheme.Brush("Text");
        public string Kind => kind;
        public string Name => name;
        public string Text => text;
        public BlueprintDebugWatch? Watch => watch;
        public BlueprintDebugValue? Value => value;
        public bool Bound => bound;
        public AvaloniaList<Entry> Children { get; } = [];
        public IBrush NameBrush
        {
            get => nameBrush;
            set => SetProperty(ref nameBrush, value);
        }
    }

    private sealed class Page(AvaloniaList<Entry> target, BlueprintDebugFrame frame, long reference, long cursor) : Entry
    {
        private string label = LocaleService.Get("BP_DEBUG_LOAD_MORE");
        public AvaloniaList<Entry> Target => target;
        public BlueprintDebugFrame Frame => frame;
        public long Reference => reference;
        public long Cursor => cursor;
        public bool Loading { get; set; }
        public string Label
        {
            get => label;
            set => SetProperty(ref label, value);
        }
    }

    private readonly BlueprintDebugSession debug;
    private readonly bool pinned;
    private readonly AvaloniaList<Entry> roots = [];
    private int generation;

    protected override Type StyleKeyOverride => typeof(TreeView);

    public BlueprintDebugValueTree(BlueprintDebugSession debug, bool pinned)
    {
        this.debug = debug;
        this.pinned = pinned;
        Background = Brushes.Transparent;
        ItemsPanel = new FuncTemplate<Panel?>(() => new VirtualizingStackPanel());
        ScrollViewer.SetHorizontalScrollBarVisibility(this, ScrollBarVisibility.Disabled);
        Styles.Add(new Style(x => x.OfType<TreeViewItem>())
        {
            Setters = { new Setter(TreeViewItem.IsExpandedProperty, new Binding(nameof(Entry.Expanded)) { Mode = BindingMode.TwoWay }) },
        });
        Styles.Add(new Style(x => x.OfType<TreeViewItem>().Template().OfType<ContentPresenter>().Name("PART_HeaderPresenter"))
        {
            Setters = { new Setter(ContentPresenter.HorizontalContentAlignmentProperty, HorizontalAlignment.Stretch) },
        });
        ItemTemplate = new FuncTreeDataTemplate<Entry>(
            (item, _) => item is Page page ? pageButton(page) : rowView((Row)item),
            item => item is Row row ? row.Children : Array.Empty<Entry>());
        ItemsSource = roots;
        AddHandler(TreeViewItem.ExpandedEvent, (_, args) =>
        {
            if (args.Source is TreeViewItem { DataContext: Row { Children: [Page { Cursor: 0 } page] } })
                _ = loadPageAsync(page);
        });
        ContextRequested += (sender, args) =>
        {
            TreeViewItem? hit = itemAt(args.Source);
            Entry? entry = hit?.DataContext as Entry;
            if (!args.TryGetPosition(this, out _))
                entry ??= SelectedItem as Entry;
            if (entry is not Row { Watch: not null } row)
                return;
            args.Handled = true;
            SelectedItem = row;
            ContextMenu menu = new();
            if (row.Bound && row.Watch.Node >= 0)
            {
                MenuItem locate = new() { Header = LocaleService.Get("BP_DEBUG_GO_TO") };
                locate.Click += (_, _) => navigate(row);
                menu.Items.Add(locate);
            }
            BlueprintDebugWatch? watched = pinned ? row.Watch : debug.WatchAt(row.Watch);
            MenuItem toggle = new() { Header = LocaleService.Get(watched is null ? "BP_DEBUG_WATCH" : "BP_DEBUG_UNWATCH") };
            toggle.Click += (_, _) =>
            {
                if (roots.Contains(row) && (pinned ? containsWatch(row.Watch) : ReferenceEquals(watched, debug.WatchAt(row.Watch))))
                    debug.ToggleWatch(watched ?? row.Watch);
            };
            menu.Items.Add(toggle);
            menu.Open(hit ?? (Control)this);
        };
        DoubleTapped += (_, args) =>
        {
            if (itemAt(args.Source)?.DataContext is Row row)
                navigate(row);
        };
        KeyDown += (_, args) =>
        {
            if (args.KeyModifiers != KeyModifiers.None)
                return;
            if (args.Key == Key.Enter && SelectedItem is Page page)
                _ = loadPageAsync(page);
            else if (args.Key == Key.Enter && SelectedItem is Row row)
                navigate(row);
            else if (args.Key == Key.Delete && pinned && SelectedItem is Row { Watch: not null } selected && containsWatch(selected.Watch))
                debug.ToggleWatch(selected.Watch);
            else
                return;
            args.Handled = true;
        };
    }

    private static TreeViewItem? itemAt(object? source) =>
        (source as Visual)?.GetSelfAndVisualAncestors().OfType<TreeViewItem>().FirstOrDefault();

    private bool containsWatch(BlueprintDebugWatch watch) => debug.Watches.Any(item => ReferenceEquals(item, watch));

    private void navigate(Row row)
    {
        if (row.Bound && row.Watch is { Node: >= 0 } watch)
            debug.Navigate(new BlueprintDebugPosition(watch.Graph, watch.Event, watch.Node));
    }

    private Button pageButton(Page page)
    {
        Button button = new() { Padding = new Thickness(8, 1) };
        button.Bind(ContentControl.ContentProperty, new Binding(nameof(Page.Label)) { Source = page });
        button.Click += async (_, _) => await loadPageAsync(page);
        return button;
    }

    private async Task loadPageAsync(Page page)
    {
        if (page.Loading || !debug.Stack.Any(frame => ReferenceEquals(frame, page.Frame)))
            return;
        int version = generation;
        page.Loading = true;
        page.Label = LocaleService.Get("LOADING");
        BlueprintDebugPage? result = await debug.ExpandAsync(page.Frame.Id, page.Reference, page.Cursor);
        if (version != generation)
            return;
        page.Loading = false;
        if (result is null)
        {
            page.Label = LocaleService.Get("BP_DEBUG_LOAD_FAILED");
            return;
        }
        List<Entry> rows = valueRows(page.Target, page.Frame, result.Values).ToList();
        if (result.Next != 0)
            rows.Add(new Page(page.Target, page.Frame, page.Reference, result.Next));
        if (rows.Count == 0 && page.Target.Count == 1)
            rows.Add(new Row("", LocaleService.Get("BP_DEBUG_EMPTY"), "", null, null, true));
        page.Target.AddRange(rows);
        page.Target.Remove(page);
    }

    private static Control rowView(Row row)
    {
        Grid grid = new() { ColumnDefinitions = new ColumnDefinitions("100,2*,3*"), ColumnSpacing = 8 };
        if (row.Kind.Length > 0)
            grid.Children.Add(BlueprintDebugInspector.Label(row.Kind, "TextMuted"));
        TextBlock name = BlueprintDebugInspector.Label(row.Name, "Text");
        name.Bind(TextBlock.ForegroundProperty, new Binding(nameof(Row.NameBrush)) { Source = row });
        Grid.SetColumn(name, row.Kind.Length > 0 ? 1 : 0);
        Grid.SetColumnSpan(name, row.Kind.Length > 0 ? 1 : 2);
        grid.Children.Add(name);
        TextBlock value = BlueprintDebugInspector.Label(row.Text,
            !row.Bound ? "Warning" : row.Value is null or { Unevaluated: true } ? "TextMuted" : "Text");
        value.FontFamily = EditorTheme.MonoFontFamily;
        Grid.SetColumn(value, 2);
        grid.Children.Add(value);
        return grid;
    }

    private static string scopeName(string scope) => LocaleService.Get(scope switch
    {
        "input" => "BP_DEBUG_INPUT",
        "output" => "BP_DEBUG_OUTPUT",
        "parameter" => "BP_DEBUG_PARAMETER",
        "local" => "BP_DEBUG_LOCAL",
        "attribute" => "BP_DEBUG_ATTRIBUTE",
        "game" => "GAME_VARIABLES",
        _ => scope,
    });

    private static string label(BlueprintDebugWatch watch) =>
        watch.Node < 0 ? watch.Name : $"#{watch.Node + 1}  {watch.Name}";

    private Row valueRow(BlueprintDebugFrame? frame, BlueprintDebugValue? value, BlueprintDebugWatch? watch)
    {
        bool bound = !pinned || watch is null || debug.IsWatchBound(watch);
        string text = !bound ? LocaleService.Get("BP_DEBUG_UNBOUND")
            : !debug.IsPaused ? "—"
            : value?.Value ?? LocaleService.Get(frame is not null && watch?.Scope is "input" or "output"
                ? "BP_DEBUG_NOT_EVALUATED" : "BP_DEBUG_UNAVAILABLE");
        string name = watch is null ? value!.Name : pinned ? $"{label(watch)}  ·  {watch.Graph} / {watch.Event}" : label(watch);
        Row row = new(watch is null ? "" : scopeName(watch.Scope), name, text, watch, value, bound);
        if (watch is not null && (pinned || debug.IsWatched(watch)))
            row.NameBrush = EditorTheme.Brush("Warning");
        if (bound && frame is not null && value is { Reference: > 0 })
            row.Children.Add(new Page(row.Children, frame, value.Reference, 0));
        return row;
    }

    private IEnumerable<Entry> valueRows(AvaloniaList<Entry> target, BlueprintDebugFrame frame,
        IReadOnlyList<BlueprintDebugValue> values)
    {
        BlueprintDebugPosition position = frame.Position;
        foreach (BlueprintDebugValue value in values)
        {
            if (value.Scope == "more")
            {
                yield return new Page(target, frame, value.Reference, 0);
                continue;
            }
            if (value.Node >= 0 && value.Node != position.Node)
                continue;
            BlueprintDebugWatch? watch = value.Scope == "item" ? null
                : new BlueprintDebugWatch(position.Graph, position.Event, value.Scope, value.Name, value.Node, value.Pin);
            yield return valueRow(frame, value, watch);
        }
    }

    public void Refresh(BlueprintDebugFrame? frame, bool frameChanged)
    {
        if (!pinned && !frameChanged)
        {
            foreach (Row row in roots.OfType<Row>())
                if (row.Watch is not null)
                    row.NameBrush = EditorTheme.Brush(debug.IsWatched(row.Watch) ? "Warning" : "Text");
            return;
        }
        if (frameChanged)
        {
            ++generation;
            roots.Clear();
        }
        if (!pinned && frame is not null)
            roots.AddRange(valueRows(roots, frame, frame.Values));
        else if (pinned)
            refreshWatches();
    }

    private void refreshWatches()
    {
        HashSet<BlueprintDebugWatch> current = new(debug.Watches, ReferenceEqualityComparer.Instance);
        for (int i = roots.Count - 1; i >= 0; i--)
            if (roots[i] is Row { Watch: not null } row && !current.Contains(row.Watch))
                roots.RemoveAt(i);
        for (int i = 0; i < debug.Watches.Count; ++i)
        {
            BlueprintDebugWatch watch = debug.Watches[i];
            BlueprintDebugValue? value = debug.ValueFor(watch);
            if (i >= roots.Count)
                roots.Add(valueRow(debug.FrameFor(watch), value, watch));
            else if (roots[i] is not Row previous || !ReferenceEquals(previous.Watch, watch)
                || previous.Bound != debug.IsWatchBound(watch) || previous.Value != value)
                roots[i] = valueRow(debug.FrameFor(watch), value, watch);
        }
    }
}
