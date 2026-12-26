using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Threading;
using Avalonia.VisualTree;
using Ludork.Models;
using Ludork.Services;
using Ludork.ViewModels.BlueprintGraph;
using System;
using System.Collections.Generic;
using System.Linq;

namespace Ludork.Views.Utils.BlueprintGraph;

public sealed partial class BlueprintGraphControl
{
    private BlueprintDebugSession? debug;
    private string debugGraph = string.Empty;
    private BlueprintDebugFrame? shownFrame;
    private BlueprintGraphNodeViewModel? currentNode;
    private BlueprintGraphNodeViewModel? selectedCall;
    private int? followNode;
    private int shownValueCount;
    private BlueprintBreakpoint[] shownBreakpoints = [];
    private BlueprintDebugWatch[] shownWatches = [];
    private BlueprintDebugTrace? lastTrace;
    private readonly Dictionary<BlueprintGraphNodeViewModel, long> hotNodes = [];
    private readonly Dictionary<BlueprintGraphConnectionViewModel, long> hotLinks = [];
    private DispatcherTimer? fadeTimer;

    internal void BindDebugger(BlueprintDebugSession session, string graph)
    {
        debug = session;
        debugGraph = graph;
        session.Changed += onDebugChanged;
        refreshDebugger();
    }

    private void releaseDebugger()
    {
        if (debug is not null)
            debug.Changed -= onDebugChanged;
        debug = null;
        if (fadeTimer is not null)
        {
            fadeTimer.Stop();
            fadeTimer.Tick -= onFade;
        }
    }

    internal void FocusNode(int index)
    {
        followNode = index;
        centerNode(index, true);
    }

    private void centerNode(int index, bool focus)
    {
        Dispatcher.UIThread.Post(() =>
        {
            if (disposed || !IsVisible || index != followNode || viewModel.FindSavedNode(index) is not BlueprintGraphNodeViewModel node)
                return;
            if (focus)
            {
                viewModel.SelectedNodes.Clear();
                viewModel.SelectedNodes.Add(node);
                Focus();
            }
            editor.UpdateLayout();
            Control? visual = editor.GetVisualDescendants().OfType<NodifyM.Avalonia.Controls.Node>()
                .FirstOrDefault(item => ReferenceEquals(item.DataContext, node));
            Size size = visual?.Bounds.Size ?? new Size(320, estimateNodeHeight(node.Model));
            double width = Math.Min(size.Width, Bounds.Width / editor.Zoom - 48);
            double height = Math.Min(size.Height, Bounds.Height / editor.Zoom - 48);
            Point center = GraphCoordinates.ToGraphPoint(this, editor, new Rect(Bounds.Size).Center);
            Vector shift = center - (node.Location + new Vector(width / 2, height / 2));
            editor.OffsetX += shift.X;
            editor.OffsetY += shift.Y;
            editor.ViewTranslateTransform.X = editor.OffsetX;
            editor.ViewTranslateTransform.Y = editor.OffsetY;
        }, DispatcherPriority.Loaded);
    }

    private bool sameGraph(BlueprintDebugPosition? position) =>
        position?.Graph == debugGraph && position.Event == Document.EventName;

    private void onDebugChanged(object? sender, EventArgs args) => refreshDebugger();

    private void refreshDebugger()
    {
        if (debug is null || disposed || !visualsInitialized)
            return;
        if (!IsVisible)
        {
            clearTrace();
            return;
        }
        if (!shownBreakpoints.SequenceEqual(debug.Breakpoints))
        {
            foreach (BlueprintGraphNodeViewModel node in viewModel.Nodes.OfType<BlueprintGraphNodeViewModel>())
                if (node.HasBreakpoint)
                    node.SetBreakpoint(null);
            shownBreakpoints = debug.Breakpoints.ToArray();
            foreach (BlueprintBreakpoint item in shownBreakpoints)
                if (item.Bound && sameGraph(item.Position))
                    viewModel.FindSavedNode(item.Position.Node)?.SetBreakpoint(item);
        }
        BlueprintDebugPosition? current = debug.CurrentFrame?.Position;
        BlueprintDebugPosition? selected = debug.SelectedFrame?.Position;
        BlueprintGraphNodeViewModel? next = sameGraph(current) ? viewModel.FindSavedNode(current!.Node) : null;
        BlueprintGraphNodeViewModel? caller = sameGraph(selected) && current != selected ? viewModel.FindSavedNode(selected!.Node) : null;
        if (!ReferenceEquals(currentNode, next) || !ReferenceEquals(caller, selectedCall))
        {
            currentNode?.SetDebugPosition(false, false);
            selectedCall?.SetDebugPosition(false, false);
            currentNode = next;
            selectedCall = caller;
            currentNode?.SetDebugPosition(true, false);
            selectedCall?.SetDebugPosition(false, true);
            followNode = null;
        }
        BlueprintDebugFrame? frame = sameGraph(debug.SelectedFrame?.Position)
            ? debug.SelectedFrame : debug.Stack.FirstOrDefault(item => sameGraph(item.Position));
        IEnumerable<BlueprintDebugWatch> pins = debug.Watches.Where(watch =>
            watch.Graph == debugGraph && watch.Event == Document.EventName && debug.IsWatchBound(watch));
        int valueCount = frame is null ? 0 : debug.frameValues(frame).Count();
        if (!ReferenceEquals(frame, shownFrame) || shownValueCount != valueCount || !shownWatches.SequenceEqual(pins))
        {
            shownFrame = frame;
            shownValueCount = valueCount;
            shownWatches = pins.ToArray();
            refreshDebugPins(debug, frame);
        }
        updateTrace(debug.Trace);
    }

    private void refreshDebugPins(BlueprintDebugSession session, BlueprintDebugFrame? frame)
    {
        Dictionary<(string, int, int), string> values = [];
        if (frame is not null)
            foreach (BlueprintDebugValue value in session.frameValues(frame))
                values[(value.Scope, value.Node, value.Pin)] = value.Value;
        HashSet<(string, int, int)> watched = [];
        foreach (BlueprintDebugWatch watch in shownWatches)
            watched.Add((watch.Scope, watch.Node, watch.Pin));
        string unavailable = LocaleService.Get("BP_DEBUG_NOT_EVALUATED");
        int index = 0;
        foreach (BlueprintGraphNodeViewModel node in viewModel.Nodes.OfType<BlueprintGraphNodeViewModel>())
        {
            int number = node.Model.IsVirtual ? -1 : index++;
            foreach (BlueprintGraphPortViewModel port in node.Input.Concat(node.Output).OfType<BlueprintGraphPortViewModel>())
            {
                if (!port.IsData)
                    continue;
                (string, int, int) key = (scopeOf(node, port), number, port.Model.PinIndex);
                port.SetDebugValue(frame is null ? null : values.GetValueOrDefault(key, unavailable), watched.Contains(key));
            }
        }
    }

    private void updateTrace(IReadOnlyList<BlueprintDebugTrace> records)
    {
        if (records.Count == 0)
        {
            clearTrace();
            return;
        }
        if (ReferenceEquals(lastTrace, records[^1]))
            return;
        for (int i = records.Count - 1; i >= 0; i--)
        {
            BlueprintDebugTrace trace = records[i];
            if (ReferenceEquals(trace, lastTrace))
                break;
            if (!sameGraph(trace.Position) || viewModel.FindSavedNode(trace.Position.Node) is not BlueprintGraphNodeViewModel target)
                continue;
            hotNodes[target] = Math.Max(trace.Timestamp, hotNodes.GetValueOrDefault(target));
            if (viewModel.FindSavedNode(trace.Source) is not BlueprintGraphNodeViewModel source
                || viewModel.FindExecutionLink(source.Model, trace.Output, target.Model) is not BlueprintGraphConnectionViewModel link)
                continue;
            hotNodes[source] = Math.Max(trace.Timestamp, hotNodes.GetValueOrDefault(source));
            hotLinks[link] = Math.Max(trace.Timestamp, hotLinks.GetValueOrDefault(link));
        }
        lastTrace = records[^1];
        if (hotNodes.Count == 0)
            return;
        if (fadeTimer is null)
        {
            fadeTimer = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(40) };
            fadeTimer.Tick += onFade;
        }
        if (!fadeTimer.IsEnabled)
            fadeTimer.Start();
        onFade(null, EventArgs.Empty);
    }

    private void clearTrace()
    {
        fadeTimer?.Stop();
        lastTrace = null;
        foreach (BlueprintGraphNodeViewModel node in hotNodes.Keys)
            node.Highlight(0);
        foreach (BlueprintGraphConnectionViewModel link in hotLinks.Keys)
            link.Highlight(0);
        hotNodes.Clear();
        hotLinks.Clear();
    }

    private void onFade(object? sender, EventArgs args)
    {
        long now = Environment.TickCount64;
        int level(long timestamp) => (int)Math.Clamp((1100 + timestamp - now) * BlueprintGraphBrushes.FadeSteps / 900,
            0, BlueprintGraphBrushes.FadeSteps);
        foreach ((BlueprintGraphNodeViewModel node, long time) in hotNodes)
        {
            int intensity = level(time);
            node.Highlight(intensity);
            if (intensity == 0)
                hotNodes.Remove(node);
        }
        foreach ((BlueprintGraphConnectionViewModel link, long time) in hotLinks)
        {
            int intensity = level(time);
            link.Highlight(intensity);
            if (intensity == 0)
                hotLinks.Remove(link);
        }
        if (hotNodes.Count == 0 && hotLinks.Count == 0)
            fadeTimer?.Stop();
    }

    private static BlueprintGraphPortViewModel? findContextPort(object? source) =>
        (source as Visual)?.GetSelfAndVisualAncestors().OfType<Control>()
            .Select(control => control.DataContext).OfType<BlueprintGraphPortViewModel>().FirstOrDefault();

    private int debugIndex(BlueprintGraphNodeViewModel node) =>
        node.Model.IsVirtual ? -1 : Document.Nodes.Where(model => !model.IsVirtual).TakeWhile(model => model != node.Model).Count();

    private static string scopeOf(BlueprintGraphNodeViewModel node, BlueprintGraphPortViewModel port) =>
        node.Model.IsEntry ? "parameter" : port.Model.Direction == BlueprintGraphPortDirection.Input ? "input" : "output";

    private static bool canBreak(BlueprintGraphNodeViewModel node) =>
        !node.Model.IsVirtual && node.Model.IsResolved && node.Model.Inputs.Any(port => port.Kind == BlueprintGraphPortKind.Exec);

    private bool toggleSelectedBreakpoint()
    {
        if (debug is null || viewModel.SelectedNodes.Count != 1
            || viewModel.SelectedNodes[0] is not BlueprintGraphNodeViewModel node || !canBreak(node))
            return false;
        FlushPendingChanges();
        BlueprintDebugPosition position = new(debugGraph, Document.EventName, debugIndex(node));
        debug.ToggleBreakpoint(position);
        return true;
    }

    private void addDebugMenuItems(ContextMenu menu, BlueprintGraphNodeViewModel? node, BlueprintGraphPortViewModel? port)
    {
        if (debug is not BlueprintDebugSession session || node is null || !node.Model.IsResolved)
            return;
        FlushPendingChanges();
        int index = debugIndex(node);
        if (port is { IsData: true } && port.Model.NodeId == node.Model.Id)
        {
            string scope = scopeOf(node, port);
            BlueprintDebugWatch watch = new(debugGraph, Document.EventName, scope, port.Model.Name, index, port.Model.PinIndex);
            BlueprintDebugWatch? watched = session.WatchAt(watch);
            MenuItem pin = new() { Header = LocaleService.Get(watched is null ? "BP_DEBUG_WATCH" : "BP_DEBUG_UNWATCH") + " · " + port.Title };
            pin.Click += (_, _) =>
            {
                if (ReferenceEquals(watched, session.WatchAt(watch)))
                    session.ToggleWatch(watched ?? watch);
            };
            menu.Items.Add(pin);
        }
        if (!canBreak(node))
            return;
        BlueprintDebugPosition position = new(debugGraph, Document.EventName, index);
        BlueprintBreakpoint? point = session.BreakpointAt(position);
        if (point is null && !session.IsExecutable(position))
            return;
        MenuItem toggle = new()
        {
            Header = LocaleService.Get(point is null ? "BP_DEBUG_ADD" : "BP_DEBUG_REMOVE"),
            InputGesture = new KeyGesture(Key.F9),
        };
        toggle.Click += (_, _) =>
        {
            if (point is null)
                session.SetBreakpoint(position, true);
            else
                session.RemoveBreakpoint(point);
        };
        menu.Items.Add(toggle);
        if (point is null)
            return;
        MenuItem enable = new() { Header = LocaleService.Get(point.Enabled ? "BP_DEBUG_DISABLE" : "BP_DEBUG_ENABLE") };
        enable.Click += (_, _) => session.SetEnabled(point, !point.Enabled);
        menu.Items.Add(enable);
        MenuItem rule = new() { Header = LocaleService.Get("BP_DEBUG_HIT_RULE") };
        rule.Click += async (_, _) => await BlueprintHitRuleDialog.EditAsync(this, session, point);
        menu.Items.Add(rule);
    }
}
