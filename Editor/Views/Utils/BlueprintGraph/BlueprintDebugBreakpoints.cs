using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Templates;
using Avalonia.Data;
using Avalonia.Input;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.VisualTree;
using CommunityToolkit.Mvvm.ComponentModel;
using Ludork.Services;
using System;
using System.Linq;

namespace Ludork.Views.Utils.BlueprintGraph;

internal sealed class BlueprintDebugBreakpoints : Grid
{
    private sealed class Row(BlueprintBreakpoint point) : ObservableObject
    {
        private long hits = -1;
        public BlueprintBreakpoint Point => point;
        public string Hits => string.Format(LocaleService.Get("BP_DEBUG_HITS"), hits);

        public void Update(long count)
        {
            if (count == hits)
                return;
            hits = count;
            OnPropertyChanged(nameof(Hits));
        }
    }

    private readonly BlueprintDebugSession debug;
    private readonly ListBox list;
    private readonly Button enableAll;
    private readonly Button disableAll;
    private readonly StackPanel actions;
    private readonly TextBlock notice;
    private Row[] rows = [];
    private BlueprintBreakpoint[] lastPoints = [];
    private bool muted;

    public BlueprintDebugBreakpoints(BlueprintDebugSession debug)
    {
        this.debug = debug;
        RowDefinitions = new RowDefinitions("Auto,*");
        enableAll = action("BP_DEBUG_ENABLE_ALL");
        enableAll.Click += (_, _) => debug.SetAllBreakpoints(true);
        disableAll = action("BP_DEBUG_DISABLE_ALL");
        disableAll.Click += (_, _) => debug.SetAllBreakpoints(false);
        Button clear = action("BP_DEBUG_CLEAR_ALL");
        clear.Click += async (_, _) =>
        {
            if (TopLevel.GetTopLevel(this) is Window owner && await ConfirmationDialog.ShowAsync(owner,
                LocaleService.Get("BP_DEBUG_BREAKPOINTS"), LocaleService.Get("BP_DEBUG_CLEAR_CONFIRM")))
                debug.SetAllBreakpoints(null);
        };
        actions = new StackPanel
        {
            Orientation = Orientation.Horizontal,
            Margin = new Thickness(6, 2),
            Spacing = 6,
            Children = { enableAll, disableAll, clear },
        };
        list = new ListBox
        {
            Background = Brushes.Transparent,
            ItemTemplate = new FuncDataTemplate<Row>((row, _) => row is null ? null : rowView(row)),
        };
        list.ContextRequested += (sender, args) =>
        {
            ListBoxItem? hit = itemAt(args.Source);
            Row? row = hit?.DataContext as Row;
            if (!args.TryGetPosition(list, out _))
                row ??= list.SelectedItem as Row;
            if (row is null)
                return;
            args.Handled = true;
            list.SelectedItem = row;
            showMenu(row.Point, hit ?? (Control)list);
        };
        list.DoubleTapped += (_, args) =>
        {
            if (itemAt(args.Source)?.DataContext is Row { Point.Bound: true } row)
                debug.Navigate(row.Point.Position);
        };
        list.KeyDown += (_, args) =>
        {
            if (list.SelectedItem is not Row row || args.KeyModifiers != KeyModifiers.None)
                return;
            if (args.Key == Key.Enter && row.Point.Bound)
                debug.Navigate(row.Point.Position);
            else if (args.Key == Key.Delete)
                debug.RemoveBreakpoint(row.Point);
            else
                return;
            args.Handled = true;
        };
        notice = BlueprintDebugInspector.Notice("BP_DEBUG_NO_BREAKPOINT");
        SetRow(list, 1);
        SetRow(notice, 1);
        Children.Add(actions);
        Children.Add(list);
        Children.Add(notice);
    }

    private static ListBoxItem? itemAt(object? source) =>
        (source as Visual)?.GetSelfAndVisualAncestors().OfType<ListBoxItem>().FirstOrDefault();

    private static Button action(string key) => new()
    {
        Content = LocaleService.Get(key),
        Padding = new Thickness(8, 2),
    };

    private Control rowView(Row row)
    {
        BlueprintBreakpoint point = row.Point;
        string state = LocaleService.Get(!point.Bound ? "BP_DEBUG_UNBOUND" : !point.Enabled ? "BP_DEBUG_DISABLED"
            : muted ? "BP_DEBUG_MUTED" : "BP_DEBUG_ENABLED");
        string rule = point.HitMode switch
        {
            "nth" => string.Format(LocaleService.Get("BP_DEBUG_RULE_NTH"), point.HitEvery),
            "every" when point.HitEvery > 1 => string.Format(LocaleService.Get("BP_DEBUG_RULE_EVERY"), point.HitEvery),
            _ => LocaleService.Get("BP_DEBUG_HIT_ALWAYS"),
        };
        BlueprintDebugPosition target = point.Position;
        Grid grid = new() { ColumnDefinitions = new ColumnDefinitions("68,4*,5*,5*,Auto"), ColumnSpacing = 8 };
        grid.Children.Add(BlueprintDebugInspector.Label(state, !point.Bound ? "Warning" : point.Enabled && !muted ? "Error" : "TextMuted"));
        TextBlock node = BlueprintDebugInspector.Label(target.Node < 0 ? target.Event : $"{target.Event}   #{target.Node + 1}", "Text");
        TextBlock graph = BlueprintDebugInspector.Label(target.Graph, "TextMuted");
        TextBlock condition = BlueprintDebugInspector.Label(rule, "Text");
        TextBlock hits = new()
        {
            Foreground = EditorTheme.Brush("TextMuted"),
            VerticalAlignment = VerticalAlignment.Center,
            MaxWidth = 150,
            TextTrimming = TextTrimming.CharacterEllipsis,
        };
        hits.Bind(TextBlock.TextProperty, new Binding(nameof(Row.Hits)) { Source = row });
        hits.Bind(ToolTip.TipProperty, new Binding(nameof(Row.Hits)) { Source = row });
        SetColumn(node, 1);
        SetColumn(graph, 2);
        SetColumn(condition, 3);
        SetColumn(hits, 4);
        grid.Children.Add(node);
        grid.Children.Add(graph);
        grid.Children.Add(condition);
        grid.Children.Add(hits);
        return grid;
    }

    private void showMenu(BlueprintBreakpoint point, Control anchor)
    {
        ContextMenu menu = new();
        void add(string key, Action action)
        {
            MenuItem item = new() { Header = LocaleService.Get(key) };
            item.Click += (_, _) => action();
            menu.Items.Add(item);
        }
        if (point.Bound)
            add("BP_DEBUG_GO_TO", () => debug.Navigate(point.Position));
        add("BP_DEBUG_HIT_RULE", () => _ = BlueprintHitRuleDialog.EditAsync(this, debug, point));
        add(point.Enabled ? "BP_DEBUG_DISABLE" : "BP_DEBUG_ENABLE", () => debug.SetEnabled(point, !point.Enabled));
        add("BP_DEBUG_REMOVE", () => debug.RemoveBreakpoint(point));
        menu.Open(anchor);
    }

    public void Refresh()
    {
        if (muted != debug.Muted || !lastPoints.SequenceEqual(debug.Breakpoints))
        {
            muted = debug.Muted;
            lastPoints = debug.Breakpoints.ToArray();
            rows = lastPoints.Select(item => new Row(item)).ToArray();
            BlueprintBreakpoint? selected = (list.SelectedItem as Row)?.Point;
            list.ItemsSource = rows;
            if (selected is not null)
                list.SelectedItem = rows.FirstOrDefault(row => row.Point.Id == selected.Id)
                    ?? rows.FirstOrDefault(row => row.Point.Bound && selected.Bound && row.Point.Position == selected.Position);
            enableAll.IsEnabled = lastPoints.Any(item => !item.Enabled);
            disableAll.IsEnabled = lastPoints.Any(item => item.Enabled);
        }
        actions.IsVisible = rows.Length > 0;
        notice.IsVisible = rows.Length == 0;
        foreach (Row row in rows)
            row.Update(debug.HitCount(row.Point));
    }
}
