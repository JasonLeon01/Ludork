using System;
using System.Collections.Generic;
using System.Linq;

namespace Ludork.Services;

public sealed partial class BlueprintDebugSession
{
    private readonly Dictionary<long, Binding> bindings = [];
    private readonly Dictionary<BlueprintDebugWatch, Binding> watchBindings = new(ReferenceEqualityComparer.Instance);
    private long nextBreakpointId;

    internal BlueprintBreakpoint? BreakpointAt(BlueprintDebugPosition position) =>
        breakpoints.FirstOrDefault(item => item.Position == position && item.Bound)
        ?? breakpoints.FirstOrDefault(item => item.Position == position && bindings[item.Id].Located);

    public void SetBreakpoint(BlueprintDebugPosition position, bool enabled, string? hitMode = null, int hitEvery = 1)
    {
        if (hitMode is not null && !validRule(hitMode, hitEvery))
            throw new ArgumentException("Invalid Blueprint breakpoint hit rule.");
        if (BreakpointAt(position) is BlueprintBreakpoint point)
        {
            updateBreakpoint(point.Id, enabled, hitMode, hitEvery);
            return;
        }
        Binding? binding = createBinding(position.Graph, position.Event, position.Node);
        if (binding is not { Bound: true })
            return;
        long id = ++nextBreakpointId;
        bindings.Add(id, binding);
        breakpoints.Add(new BlueprintBreakpoint(position, enabled, true, hitMode ?? "always", hitMode is null ? 1 : hitEvery, id));
        publishBreakpoints();
    }

    public void SetEnabled(BlueprintBreakpoint item, bool enabled) => updateBreakpoint(item.Id, enabled, null, 1);

    private static bool validRule(string mode, int n) =>
        mode == "always" ? n == 1 : mode is "nth" or "every" && n > 0;

    public void SetHitRule(BlueprintBreakpoint item, string mode, int n)
    {
        if (!validRule(mode, n))
            throw new ArgumentException("Invalid Blueprint breakpoint hit rule.");
        updateBreakpoint(item.Id, null, mode, n);
    }

    private void updateBreakpoint(long id, bool? enabled, string? mode, int n)
    {
        int index = breakpoints.FindIndex(point => point.Id == id);
        if (index < 0)
            return;
        BlueprintBreakpoint point = breakpoints[index];
        if (mode is not null && (mode != point.HitMode || n != point.HitEvery))
        {
            long next = ++nextBreakpointId;
            bindings[next] = bindings[id];
            bindings.Remove(id);
            hits.Remove(id);
            point = point with { HitMode = mode, HitEvery = n, Id = next };
        }
        if (enabled.HasValue && point.Enabled != enabled.Value)
            point = point with { Enabled = enabled.Value };
        if (point == breakpoints[index])
            return;
        breakpoints[index] = point;
        publishBreakpoints();
    }

    public void RemoveBreakpoint(BlueprintBreakpoint item)
    {
        if (!bindings.Remove(item.Id))
            return;
        breakpoints.RemoveAll(point => point.Id == item.Id);
        hits.Remove(item.Id);
        publishBreakpoints();
    }

    public void RemoveBreakpoint(BlueprintDebugPosition position)
    {
        BlueprintBreakpoint? item = BreakpointAt(position) ?? breakpoints.FirstOrDefault(point => point.Position == position);
        if (item is not null)
            RemoveBreakpoint(item);
    }

    public void SetAllBreakpoints(bool? enabled)
    {
        if (enabled is null)
        {
            breakpoints.Clear();
            bindings.Clear();
            hits.Clear();
        }
        else
        {
            for (int index = 0; index < breakpoints.Count; index++)
                breakpoints[index] = breakpoints[index] with { Enabled = enabled.Value };
        }
        publishBreakpoints();
    }

    private void publishBreakpoints()
    {
        saveBindings();
        configure();
    }

    public void ToggleBreakpoint(BlueprintDebugPosition position)
    {
        if (BreakpointAt(position) is BlueprintBreakpoint item)
            RemoveBreakpoint(item);
        else
            SetBreakpoint(position, true);
    }

    private static bool validWatch(string scope, int node, int pin) => scope switch
    {
        "input" or "output" => node >= 0 && pin >= 0,
        "parameter" => node == -1 && pin >= 0,
        "local" or "attribute" or "game" => node == -1 && pin == -1,
        _ => false
    };

    private readonly record struct WatchKey(string Graph, string Event, string Scope, int Node, int Pin, string? Name);

    private static WatchKey watchKey(BlueprintDebugWatch watch, int? node = null) =>
        new(watch.Graph, watch.Event, watch.Scope, node ?? watch.Node, watch.Pin,
            watch.Scope is "input" or "output" ? null : watch.Name);

    internal bool IsWatched(BlueprintDebugWatch watch) =>
        watches.Any(item => watchKey(item) == watchKey(watch) && watchBindings[item].Bound);

    internal BlueprintDebugWatch? WatchAt(BlueprintDebugWatch watch) =>
        watches.FirstOrDefault(item => watchKey(item) == watchKey(watch) && watchBindings[item].Located);

    internal void PinWatch(BlueprintDebugWatch watch)
    {
        if (!validWatch(watch.Scope, watch.Node, watch.Pin) || watchBindings.ContainsKey(watch) || WatchAt(watch) is not null)
            return;
        Binding? binding = createBinding(watch.Graph, watch.Event, watch.Node, watch);
        if (binding is null)
            return;
        watches.Add(watch);
        watchBindings.Add(watch, binding);
        saveBindings();
        notify();
    }

    public void ToggleWatch(BlueprintDebugWatch watch)
    {
        BlueprintDebugWatch? current = watchBindings.ContainsKey(watch) ? watch : WatchAt(watch);
        int index = watches.FindIndex(item => ReferenceEquals(item, current));
        if (index < 0)
        {
            PinWatch(watch);
            return;
        }
        watchBindings.Remove(watches[index]);
        watches.RemoveAt(index);
        saveBindings();
        notify();
    }

    internal bool IsWatchBound(BlueprintDebugWatch watch) =>
        watchBindings.TryGetValue(watch, out Binding? binding) ? binding.Bound : IsWatched(watch);

    internal BlueprintDebugFrame? FrameFor(BlueprintDebugWatch watch)
    {
        if (!IsPaused || !IsWatchBound(watch))
            return null;
        BlueprintDebugFrame? frame = SelectedFrame;
        return frame?.Position.Graph == watch.Graph && frame.Position.Event == watch.Event
            ? frame : Stack.FirstOrDefault(item => item.Position.Graph == watch.Graph && item.Position.Event == watch.Event);
    }

    public BlueprintDebugValue? ValueFor(BlueprintDebugWatch watch)
    {
        BlueprintDebugFrame? frame = FrameFor(watch);
        return frame is null ? null : frameValues(frame).FirstOrDefault(value =>
            value.Scope == watch.Scope && (watch.Scope is "input" or "output"
                ? watch.Node == value.Node && watch.Pin == value.Pin : watch.Name == value.Name));
    }

    private void onDocumentsChanged(object? sender, EditorDocumentsChangedEventArgs args)
    {
        if (IsActive || pendingEdit is not null || !args.Reset
            && !args.Changes.Any(change => change.Section is "Blueprints" or "General" or "CommonFunctions"))
            return;
        foreach (EditorDocument document in args.AffectedDocuments)
            replayIndexChange(document);
        if (bindings.Count + watches.Count == 0)
            return;
        refreshBindings();
        notify();
    }

    private readonly record struct WatchMatch(BlueprintDebugWatch Watch, Binding Binding, Target Original, Target Saved, bool Mapped)
    {
        internal bool Exact => Mapped || Original.Hint is not null && Original.Hint == Binding.Current.Hint;

        internal void Unbind()
        {
            Binding.Current = Original;
            Binding.Saved = Saved;
            Binding.HasNode = Binding.Located = Binding.Bound = false;
        }
    }

    private void refreshBindings(bool loading = false)
    {
        Dictionary<(string, string), BindingGraph?> graphs = [];
        BindingGraph? graphFor(string key, string name)
        {
            if (!graphs.TryGetValue((key, name), out BindingGraph? graph))
                graphs[(key, name)] = graph = bindingGraph(key, name);
            return graph;
        }

        bool changed = false;
        for (int i = 0; i < breakpoints.Count; i++)
        {
            BlueprintBreakpoint point = breakpoints[i];
            BlueprintDebugPosition position = point.Position;
            Binding binding = bindings[point.Id];
            changed |= refreshTarget(binding, graphFor(position.Graph, position.Event));
            if (binding.Current.Node != position.Node)
                position = position with { Node = binding.Current.Node };
            if (position != point.Position || binding.Bound != point.Bound)
                breakpoints[i] = point with { Position = position, Bound = binding.Bound };
        }
        Dictionary<WatchKey, WatchMatch> resolved = [];
        foreach (BlueprintDebugWatch watch in watches)
        {
            Binding binding = watchBindings[watch];
            WatchMatch match = new(watch, binding, binding.Current, binding.Saved, binding.Mapped);
            bool updated = refreshTarget(binding, graphFor(watch.Graph, watch.Event), watch);
            if (!binding.Bound)
            {
                changed |= updated;
                continue;
            }
            WatchKey key = watchKey(watch, binding.Current.Node);
            if (resolved.TryAdd(key, match))
                continue;
            WatchMatch previous = resolved[key];
            if (match.Exact && !previous.Exact)
            {
                resolved[key] = match;
                match = previous;
            }
            if (loading)
            {
                watchBindings.Remove(match.Watch);
                changed = true;
            }
            else
                match.Unbind();
        }
        if (loading)
            watches.RemoveAll(watch => !watchBindings.ContainsKey(watch));
        changed |= resolved.Values.Any(match => match.Saved != match.Binding.Saved);
        for (int i = 0; i < watches.Count; i++)
        {
            BlueprintDebugWatch watch = watches[i];
            Binding binding = watchBindings[watch];
            if (binding.Current.Node == watch.Node)
                continue;
            watchBindings.Remove(watch);
            watches[i] = watch with { Node = binding.Current.Node };
            watchBindings.Add(watches[i], binding);
        }
        if (changed)
            saveBindings();
    }
}
