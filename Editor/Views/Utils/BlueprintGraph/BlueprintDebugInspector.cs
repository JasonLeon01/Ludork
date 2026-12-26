using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Templates;
using Avalonia.Layout;
using Avalonia.Media;
using Ludork.Services;
using System;
using System.Linq;

namespace Ludork.Views.Utils.BlueprintGraph;

internal sealed class BlueprintDebugInspector : Grid
{
    private readonly BlueprintDebugSession debug;
    private readonly ScrollViewer errorPanel;
    private readonly SelectableTextBlock error;
    private readonly ListBox stack;
    private readonly Border stackPanel;
    private readonly TabControl tabs;
    private readonly BlueprintDebugValueTree variables;
    private readonly TextBlock variableNotice = Notice("BP_DEBUG_PAUSE_TO_INSPECT");
    private readonly BlueprintDebugValueTree watches;
    private readonly BlueprintDebugBreakpoints breakpoints;
    private readonly TabItem watchTab;
    private readonly TabItem breakpointTab;
    private (BlueprintDebugWatch Watch, bool Bound)[] lastWatches = [];
    private BlueprintDebugFrame? lastFrame;
    private long revision;
    private int pointCount = -1;
    private bool initialized;
    private bool updating;

    public BlueprintDebugInspector(BlueprintDebugSession debug)
    {
        this.debug = debug;
        Background = EditorTheme.Brush("Surface");
        ColumnDefinitions = new ColumnDefinitions("*,2*");
        RowDefinitions = new RowDefinitions("Auto,*");
        error = new SelectableTextBlock
        {
            Foreground = EditorTheme.Brush("Error"), TextWrapping = TextWrapping.Wrap, Margin = new Thickness(10, 4),
        };
        errorPanel = new ScrollViewer { MaxHeight = 54, Content = error, IsVisible = false };
        SetColumnSpan(errorPanel, 2);
        Children.Add(errorPanel);
        stack = new ListBox
        {
            Background = Brushes.Transparent,
            ItemTemplate = new FuncDataTemplate<BlueprintDebugFrame>((frame, _) => frame is null ? null : frameView(frame)),
        };
        stack.SelectionChanged += (_, _) =>
        {
            if (!updating && stack.SelectedItem is BlueprintDebugFrame frame)
                debug.SelectFrame(frame.Id);
        };
        Grid stackGrid = new() { RowDefinitions = new RowDefinitions("Auto,*") };
        stackGrid.Children.Add(new TextBlock
        {
            Text = LocaleService.Get("BP_DEBUG_STACK"), FontWeight = FontWeight.SemiBold, Margin = new Thickness(10, 9),
        });
        SetRow(stack, 1);
        stackGrid.Children.Add(stack);
        stackPanel = new Border
        {
            BorderBrush = EditorTheme.Brush("Border"), BorderThickness = new Thickness(0, 0, 1, 0), Child = stackGrid,
        };
        SetRow(stackPanel, 1);
        Children.Add(stackPanel);

        variables = new BlueprintDebugValueTree(debug, false);
        watches = new BlueprintDebugValueTree(debug, true);
        breakpoints = new BlueprintDebugBreakpoints(debug);
        tabs = new TabControl();
        tabs.Items.Add(tab("BP_DEBUG_VARIABLES", variables, variableNotice));
        watchTab = tab("BP_DEBUG_WATCHES", watches, Notice("BP_DEBUG_NO_WATCH"));
        breakpointTab = new TabItem { Content = breakpoints };
        tabs.Items.Add(watchTab);
        tabs.Items.Add(breakpointTab);
        SetRow(tabs, 1);
        Children.Add(tabs);
    }

    internal static TextBlock Notice(string key) => new()
    {
        Text = LocaleService.Get(key), Foreground = EditorTheme.Brush("TextMuted"),
        VerticalAlignment = VerticalAlignment.Center, HorizontalAlignment = HorizontalAlignment.Center,
        TextWrapping = TextWrapping.Wrap, Margin = new Thickness(12, 4), IsHitTestVisible = false,
    };

    private static TabItem tab(string title, ItemsControl list, TextBlock notice)
    {
        list.PropertyChanged += (_, args) =>
        {
            if (args.Property == ItemsControl.ItemCountProperty)
                notice.IsVisible = list.ItemCount == 0;
        };
        return new TabItem { Header = LocaleService.Get(title), Content = new Grid { Children = { list, notice } } };
    }

    internal static TextBlock Label(string value, string brush)
    {
        TextBlock label = new()
        {
            Text = value, TextTrimming = TextTrimming.CharacterEllipsis, Foreground = EditorTheme.Brush(brush),
            VerticalAlignment = VerticalAlignment.Center,
        };
        ToolTip.SetTip(label, new TextBlock { Text = value, MaxWidth = 540, TextWrapping = TextWrapping.Wrap });
        return label;
    }

    private Control frameView(BlueprintDebugFrame frame)
    {
        bool current = frame.Id == debug.CurrentFrame?.Id;
        BlueprintDebugPosition position = frame.Position;
        string location = position.Node < 0 ? position.Event : $"{position.Event}   #{position.Node + 1}";
        if (frame.InstanceId.Length > 0)
            location += $"   ·   {LocaleService.Get("BP_DEBUG_INSTANCE")} #{frame.InstanceId}";
        return new StackPanel
        {
            Children =
            {
                Label((current ? "▶  " : string.Empty) + position.Graph, current ? "Warning" : "Text"),
                Label(location, "TextMuted"),
            },
        };
    }

    private void refreshError()
    {
        errorPanel.IsVisible = debug.IsErrorPause;
        if (!debug.IsErrorPause)
        {
            error.Text = null;
            return;
        }
        string stage = debug.ErrorStage switch
        {
            "input" when debug.ErrorPin >= 0 => string.Format(LocaleService.Get("BP_DEBUG_ERROR_PIN"), debug.ErrorPin + 1),
            "input" => LocaleService.Get("BP_DEBUG_ERROR_INPUT"),
            "call" => LocaleService.Get("BP_DEBUG_ERROR_CALL"),
            _ => LocaleService.Get("BP_DEBUG_ERROR_EXECUTION"),
        };
        if (debug.ErrorStage == "input" && debug.ErrorPin >= 0 && debug.CurrentFrame is BlueprintDebugFrame frame
            && frame.Values.FirstOrDefault(item => item.Scope == "input" && item.Node == frame.Position.Node
                && item.Pin == debug.ErrorPin) is { Name.Length: > 0 } input)
            stage += $" ({input.Name})";
        error.Text = $"{stage}  ·  {debug.PauseError}";
        errorPanel.Offset = default;
    }

    private bool watchesChanged()
    {
        if (lastWatches.Length != debug.Watches.Count)
            return true;
        for (int i = 0; i < lastWatches.Length; ++i)
        {
            (BlueprintDebugWatch watch, bool bound) = lastWatches[i];
            if (!ReferenceEquals(watch, debug.Watches[i]) || bound != debug.IsWatchBound(watch))
                return true;
        }
        return false;
    }

    public void Refresh()
    {
        BlueprintDebugFrame? frame = debug.SelectedFrame;
        bool newFrame = !initialized || !ReferenceEquals(frame, lastFrame) || debug.IsErrorPause != errorPanel.IsVisible;
        bool newWatches = !initialized || watchesChanged();
        updating = true;
        if (newFrame)
        {
            variableNotice.Text = LocaleService.Get(debug.IsPaused ? "BP_DEBUG_EMPTY" : "BP_DEBUG_PAUSE_TO_INSPECT");
            stackPanel.IsVisible = frame is not null;
            SetColumn(tabs, frame is null ? 0 : 1);
            SetColumnSpan(tabs, frame is null ? 2 : 1);
            stack.ItemsSource = debug.Stack;
            stack.SelectedItem = frame;
            if (frame is not null && lastFrame is null)
                tabs.SelectedIndex = 0;
            lastFrame = frame;
            refreshError();
        }
        if (newWatches)
        {
            lastWatches = debug.Watches.Select(watch => (watch, debug.IsWatchBound(watch))).ToArray();
            watchTab.Header = $"{LocaleService.Get("BP_DEBUG_WATCHES")} ({lastWatches.Length})";
        }
        if (newFrame || newWatches)
            variables.Refresh(frame, newFrame);
        if (newFrame || newWatches || revision != debug.ValueRevision)
        {
            revision = debug.ValueRevision;
            watches.Refresh(frame, newFrame);
        }
        breakpoints.Refresh();
        if (pointCount != debug.Breakpoints.Count)
        {
            pointCount = debug.Breakpoints.Count;
            breakpointTab.Header = $"{LocaleService.Get("BP_DEBUG_BREAKPOINTS")} ({pointCount})";
        }
        if (frame is null && (!initialized || tabs.SelectedIndex == 0))
            tabs.SelectedItem = lastWatches.Length > 0 ? watchTab : breakpointTab;
        initialized = true;
        updating = false;
    }
}
