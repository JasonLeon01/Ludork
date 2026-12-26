using Ludork.Plugin.Abstractions;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json;

namespace Ludork.Services;

public sealed partial class BlueprintDebugSession
{
    private const string SettingsFile = ProjectToolConstants.EditorCacheDirectory + "/BlueprintDebuggerSettings.json";
    private static readonly JsonSerializerOptions settingsOptions = new() { PropertyNamingPolicy = JsonNamingPolicy.CamelCase };
    private sealed record SavedBreakpoint(string Graph, string Event, Target Target, bool Enabled, string HitMode, int HitEvery);
    private sealed record SavedWatch(string Graph, string Event, Target Target, string Scope, string Name, int Pin);
    private sealed record Settings(int Version, SavedBreakpoint[] Breakpoints, SavedWatch[] Watches);

    private void initializeBindings()
    {
        data.DataSaved += onProjectSaved;
        data.Documents.Changed += onHistoryChanged;
        if (!data.TryResolveProjectPath(SettingsFile, out string path) || !File.Exists(path))
            return;
        Settings? settings;
        try
        {
            settings = JsonSerializer.Deserialize<Settings>(File.ReadAllBytes(path), settingsOptions);
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException or JsonException)
        {
            return;
        }
        if (settings is not { Version: 1, Breakpoints: not null, Watches: not null })
            return;

        HashSet<(string, string, Target)> points = [];
        foreach (SavedBreakpoint point in settings.Breakpoints)
        {
            if (point is null || !validTarget(point.Graph, point.Event, point.Target) || point.Target.Node < 0
                || !validRule(point.HitMode, point.HitEvery) || !points.Add((point.Graph, point.Event, point.Target)))
                continue;
            BlueprintDebugPosition position = new(point.Graph, point.Event, point.Target.Node);
            long id = ++nextBreakpointId;
            bindings[id] = new Binding(point.Target);
            breakpoints.Add(new BlueprintBreakpoint(position, point.Enabled, false, point.HitMode, point.HitEvery, id));
        }
        foreach (SavedWatch item in settings.Watches.Distinct())
        {
            if (item is null || !validTarget(item.Graph, item.Event, item.Target) || item.Name is null
                || !validWatch(item.Scope, item.Target.Node, item.Pin))
                continue;
            BlueprintDebugWatch watch = new(item.Graph, item.Event, item.Scope, item.Name, item.Target.Node, item.Pin);
            if (watchBindings.TryAdd(watch, new Binding(item.Target)))
                watches.Add(watch);
        }
        refreshBindings(loading: true);
    }

    private static bool validTarget(string graph, string name, Target target) =>
        !string.IsNullOrWhiteSpace(graph) && !string.IsNullOrWhiteSpace(name)
        && target is { Removed: false, Node: >= -1, Function: not null, Port: not null, Copies: > 0, Ordinal: >= 0 }
        && target.Ordinal < target.Copies && (target.Node < 0 || target.Function.Length != 0);

    private void saveBindings()
    {
        if (!data.TryResolveProjectPath(SettingsFile, out string path, allowMissing: true) || Directory.Exists(path))
            return;
        Settings settings = new(1,
            breakpoints.Where(point => !bindings[point.Id].Saved.Removed)
                .Select(point => new SavedBreakpoint(point.Position.Graph, point.Position.Event,
                    bindings[point.Id].Saved, point.Enabled, point.HitMode, point.HitEvery)).ToArray(),
            watches.Where(watch => !watchBindings[watch].Saved.Removed)
                .Select(watch => new SavedWatch(watch.Graph, watch.Event, watchBindings[watch].Saved,
                    watch.Scope, watch.Name, watch.Pin)).ToArray());
        try
        {
            FilePersistence.WriteAllTextAtomic(path, JsonSerializer.Serialize(settings, settingsOptions) + "\n");
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException)
        {
        }
    }

    private void onProjectSaved(object? sender, EventArgs args)
    {
        if (IsActive || bindings.Count + watches.Count == 0)
            return;
        refreshBindings();
        notify();
    }

    private void disposeBindings()
    {
        data.DataSaved -= onProjectSaved;
        data.Documents.Changed -= onHistoryChanged;
        pendingEdit = pendingGesture = null;
        indexChanges.Clear();
        savedVersions.Clear();
        bindings.Clear();
        watchBindings.Clear();
    }
}
