using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Controls.Templates;
using Avalonia.Input;
using Avalonia.Layout;
using Avalonia.Media;
using Ludork.Services;
using System;
using System.Collections.Generic;
using System.Linq;

namespace Ludork.Views.Utils.BlueprintGraph;

internal sealed class BlueprintDebugPanel : Grid, IDisposable
{
    private readonly BlueprintDebugSession debug;
    private readonly Button toggle;
    private readonly ComboBox instances;
    private readonly Button pause;
    private readonly ToggleButton breakOnError;
    private readonly ToggleButton mute;
    private readonly Button resume;
    private readonly Button stepOver;
    private readonly Button stepInto;
    private readonly Button stepOut;
    private readonly Button locate;
    private BlueprintDebugPosition? navigationTarget;
    private readonly TextBlock status;
    private readonly GridSplitter splitter;
    private readonly BlueprintDebugInspector inspector;
    private readonly BlueprintDebugInstance all = new(string.Empty, string.Empty, LocaleService.Get("BP_DEBUG_ALL"));
    private string? graph;
    private IDisposable? observation;
    private bool selecting;
    private bool wasPaused;
    private bool autoOpened;
    private bool disposed;
    private GridLength panelHeight = new(1, GridUnitType.Star);
    private GridLength graphHeight = new(2, GridUnitType.Star);

    public BlueprintDebugPanel(BlueprintDebugSession debug, Control content)
    {
        this.debug = debug;
        RowDefinitions = new RowDefinitions("Auto,*,0,0");
        RowDefinitions[1].MinHeight = 120;
        toggle = button("BP_DEBUG_PANEL");
        instances = new ComboBox
        {
            Width = 205,
            Height = 28,
            Margin = new Thickness(0, 2, 8, 2),
            ItemTemplate = new FuncDataTemplate<BlueprintDebugInstance>((item, _) =>
            {
                if (item is null)
                    return null;
                TextBlock label = new() { Text = item.Label, TextTrimming = TextTrimming.CharacterEllipsis };
                ToolTip.SetTip(label, item.Graph.Length == 0 ? item.Label : item.Label + Environment.NewLine + item.Graph);
                return label;
            }),
        };
        AutomationProperties.SetName(instances, LocaleService.Get("BP_DEBUG_INSTANCE"));
        ToolTip.SetTip(instances, LocaleService.Get("BP_DEBUG_INSTANCE"));
        instances.SelectionChanged += (_, _) =>
        {
            if (!selecting && !debug.IsPaused && instances.SelectedItem is BlueprintDebugInstance selected)
                debug.SelectInstance(selected.Id);
        };
        instances.DropDownOpened += (_, _) => refreshInstances(true);
        pause = button("BP_DEBUG_PAUSE");
        ToolTip.SetTip(pause, LocaleService.Get("BP_DEBUG_PAUSE_NEXT"));
        pause.Click += async (_, _) => await debug.CommandAsync("pause");
        breakOnError = toggleButton("BP_DEBUG_BREAK_ON_ERROR");
        breakOnError.Click += (_, _) => debug.SetBreakOnError(breakOnError.IsChecked == true);
        mute = toggleButton("BP_DEBUG_MUTE");
        mute.Click += (_, _) => debug.SetMuted(mute.IsChecked == true);
        resume = commandButton("BP_DEBUG_CONTINUE", "F5", "continue");
        resume.Classes.Add("accent");
        stepOver = commandButton("BP_DEBUG_OVER", "F10", "over");
        stepInto = commandButton("BP_DEBUG_INTO", "F11", "into");
        stepOut = commandButton("BP_DEBUG_OUT", "Shift+F11", "out");
        locate = button("BP_DEBUG_CURRENT");
        locate.Click += (_, _) =>
        {
            if (debug.CurrentFrame is BlueprintDebugFrame frame)
                debug.SelectFrame(frame.Id);
            else if (navigationTarget is not null)
                debug.Navigate(navigationTarget);
        };
        status = new TextBlock
        {
            MaxWidth = 270, Margin = new Thickness(4, 4), VerticalAlignment = VerticalAlignment.Center,
            TextTrimming = TextTrimming.CharacterEllipsis,
        };
        Border toolbar = new()
        {
            Background = EditorTheme.Brush("Surface"),
            BorderBrush = EditorTheme.Brush("BorderSubtle"),
            BorderThickness = new Thickness(0, 0, 0, 1),
            Padding = new Thickness(8, 3),
            Child = new WrapPanel
            {
                Children = { toggle, instances, pause, resume, stepOver, stepInto, stepOut, locate, breakOnError, mute, status },
            },
        };
        splitter = new GridSplitter
        {
            Height = 5,
            ResizeDirection = GridResizeDirection.Rows,
            HorizontalAlignment = HorizontalAlignment.Stretch,
            IsVisible = false,
        };
        inspector = new BlueprintDebugInspector(debug) { IsVisible = false };
        toggle.Click += (_, _) =>
        {
            autoOpened = false;
            showInspector(!inspector.IsVisible);
        };
        Children.Add(toolbar);
        addRow(content, 1);
        addRow(splitter, 2);
        addRow(inspector, 3);
        debug.Changed += onChanged;
        onChanged(this, EventArgs.Empty);
    }

    private void addRow(Control child, int row)
    {
        SetRow(child, row);
        Children.Add(child);
    }

    private static Button button(string key) => new()
    {
        Content = LocaleService.Get(key),
        Padding = new Thickness(9, 3),
        Margin = new Thickness(0, 2, 5, 2),
        Height = 28,
    };

    private static ToggleButton toggleButton(string key) => new()
    {
        Content = LocaleService.Get(key),
        Padding = new Thickness(9, 3),
        Margin = new Thickness(0, 2, 5, 2),
        Height = 28,
    };

    private Button commandButton(string key, string shortcut, string command)
    {
        Button action = button(key);
        ToolTip.SetTip(action, $"{action.Content}  ({shortcut})");
        action.Click += async (_, _) => await debug.CommandAsync(command);
        return action;
    }

    internal bool HandleShortcut(KeyEventArgs args)
    {
        if (!debug.IsPaused)
            return false;
        string? command = (args.Key, args.KeyModifiers) switch
        {
            (Key.F5, KeyModifiers.None) => "continue",
            (Key.F10, KeyModifiers.None) => "over",
            (Key.F11, KeyModifiers.None) => "into",
            (Key.F11, KeyModifiers.Shift) => "out",
            _ => null,
        };
        if (command is null || debug.IsErrorPause && command != "continue")
            return false;
        args.Handled = true;
        _ = debug.CommandAsync(command);
        return true;
    }

    public void SetGraph(string? graph)
    {
        if (this.graph == graph || disposed)
            return;
        this.graph = graph;
        observation?.Dispose();
        observation = graph is null ? null : debug.Observe(graph);
        refreshNavigation();
    }

    private void refreshNavigation()
    {
        locate.IsVisible = debug.IsActive;
        locate.Content = LocaleService.Get(debug.IsPaused ? "BP_DEBUG_CURRENT" : "BP_DEBUG_RECENT");
        BlueprintDebugPosition? target = debug.CurrentFrame?.Position;
        if (!debug.IsPaused && debug.IsActive && graph is not null)
        {
            for (int i = debug.Trace.Count - 1; i >= 0; --i)
            {
                BlueprintDebugTrace trace = debug.Trace[i];
                if (trace.Position.Graph == graph && trace.Position.Node >= 0)
                {
                    target = trace.Position;
                    break;
                }
            }
        }
        locate.IsEnabled = target is not null;
        if (target == navigationTarget)
            return;
        navigationTarget = target;
        ToolTip.SetTip(locate, target is null ? null : $"{target.Graph} / {target.Event}  #{target.Node + 1}");
    }

    private void showInspector(bool visible)
    {
        if (inspector.IsVisible == visible)
            return;
        if (!visible)
        {
            graphHeight = RowDefinitions[1].Height;
            panelHeight = RowDefinitions[3].Height;
        }
        inspector.IsVisible = visible;
        splitter.IsVisible = visible;
        RowDefinitions[1].Height = visible ? graphHeight : GridLength.Star;
        RowDefinitions[2].Height = new GridLength(visible ? 5 : 0);
        RowDefinitions[3].MinHeight = visible ? 128 : 0;
        RowDefinitions[3].Height = visible ? panelHeight : new GridLength(0);
        toggle.Background = EditorTheme.Brush(visible ? "AccentMuted" : "SurfaceElevated");
        if (visible)
            inspector.Refresh();
    }

    private void refreshInstances(bool opening)
    {
        if (!debug.IsActive || !opening && instances.IsDropDownOpen)
            return;
        string id = debug.SelectedInstanceId;
        BlueprintDebugInstance selected = id.Length == 0 ? all : debug.Instances.FirstOrDefault(item => item.Id == id)
            ?? new BlueprintDebugInstance(id, string.Empty, $"{LocaleService.Get("BP_DEBUG_INVALID_INSTANCE")}  #{id}");
        if (!opening && instances.SelectedItem is BlueprintDebugInstance previous && selected == previous)
            return;
        selecting = true;
        List<BlueprintDebugInstance> items = [all];
        items.AddRange(debug.Instances.OrderByDescending(item => item.Graph == graph));
        if (!items.Contains(selected))
            items.Add(selected);
        instances.ItemsSource = items;
        instances.SelectedItem = selected;
        selecting = false;
    }

    private void onChanged(object? sender, EventArgs args)
    {
        if (disposed)
            return;
        instances.IsVisible = debug.IsActive;
        instances.IsEnabled = debug.IsConnected && !debug.IsPaused;
        refreshInstances(false);
        refreshNavigation();
        pause.IsVisible = debug.IsActive && !debug.IsPaused;
        pause.IsEnabled = debug.CanPause;
        resume.IsVisible = stepOver.IsVisible = stepInto.IsVisible = stepOut.IsVisible = debug.IsPaused;
        stepOver.IsEnabled = stepInto.IsEnabled = !debug.IsErrorPause;
        stepOut.IsEnabled = !debug.IsErrorPause && debug.Stack.Count > 1;
        breakOnError.IsChecked = debug.BreakOnError;
        mute.IsChecked = debug.Muted;
        mute.IsVisible = debug.Muted || debug.Breakpoints.Count > 0;
        mute.Content = LocaleService.Get(debug.Muted ? "BP_DEBUG_UNMUTE" : "BP_DEBUG_MUTE");
        string message = debug.Error ?? LocaleService.Get(debug.Status switch
        {
            "connecting" => "BP_DEBUG_CONNECTING",
            "running" => "BP_DEBUG_RUNNING",
            "breakpoint" => "BP_DEBUG_HIT",
            "pause" or "step" => "BP_DEBUG_PAUSED",
            "waiting" or "pausing" => "BP_DEBUG_WAITING",
            "exception" => "BP_DEBUG_EXCEPTION",
            "finished" => "BP_DEBUG_FINISHED",
            "cancelled" => "BP_DEBUG_CANCELLED",
            "disconnected" => "BP_DEBUG_DISCONNECTED",
            "invalidInstance" => "BP_DEBUG_INVALID_INSTANCE",
            _ => "BP_DEBUG_IDLE",
        });
        if (debug.CurrentFrame is { InstanceId.Length: > 0 } frame)
            message += " · " + (debug.Instances.FirstOrDefault(item => item.Id == frame.InstanceId)?.Label ?? "#" + frame.InstanceId);
        if (status.Text != message)
        {
            status.Text = message;
            ToolTip.SetTip(status, message);
            status.Foreground = EditorTheme.Brush(debug.Error is not null || debug.IsErrorPause ? "Error" : debug.IsPaused ? "Warning" : "TextMuted");
        }
        if (!debug.IsActive && autoOpened)
        {
            autoOpened = false;
            showInspector(false);
        }
        if (debug.IsPaused && !wasPaused && !inspector.IsVisible)
        {
            autoOpened = true;
            showInspector(true);
        }
        else if (inspector.IsVisible || wasPaused && !debug.IsPaused)
            inspector.Refresh();
        wasPaused = debug.IsPaused;
    }

    public void Dispose()
    {
        disposed = true;
        debug.Changed -= onChanged;
        observation?.Dispose();
    }
}
