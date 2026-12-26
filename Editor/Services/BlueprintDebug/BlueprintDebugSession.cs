using Avalonia.Threading;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

public sealed partial class BlueprintDebugSession : IDisposable
{
    private readonly ProjectDataStore data;
    private readonly ProjectRunnerService runner;
    private readonly BlueprintNodeDefinitionCatalog catalog;
    private readonly DispatcherTimer timer = new() { Interval = TimeSpan.FromMilliseconds(50) };
    private readonly Dictionary<string, int> observed = new(StringComparer.Ordinal);
    private IDisposable? automationObservation;
    private readonly List<BlueprintDebugTrace> trace = [];
    private readonly List<BlueprintDebugWatch> watches = [];
    private readonly List<BlueprintBreakpoint> breakpoints = [];
    private readonly Dictionary<long, long> hits = [];
    private readonly Dictionary<string, BlueprintDebugInstance> actors = new(StringComparer.Ordinal);
    private readonly Dictionary<string, BlueprintDebugInstance> otherInstances = new(StringComparer.Ordinal);
    private CancellationTokenSource? lifetime;
    private long generation;
    private long connection;
    private long revision;
    private long published = -1;
    private bool busy;
    private bool disposed;
    private PendingCommand? pending;

    private sealed record PendingCommand(string Mode, long Pause, TaskCompletionSource<bool> Completion);

    public BlueprintDebugSession(ProjectDataStore data, ProjectRunnerService runner)
    {
        this.data = data;
        this.runner = runner;
        catalog = new BlueprintNodeDefinitionCatalog(data.Metadata, data.BlueprintClasses);
        data.Documents.ContentChanged += onDocumentsChanged;
        initializeBindings();
        timer.Tick += onTick;
    }

    public bool IsActive { get; private set; }
    public bool IsConnected { get; private set; }
    public bool IsPaused => PauseId != 0;
    public bool IsErrorPause => IsPaused && PauseError is not null;
    public bool CanPause => IsConnected && !IsPaused && pending is null && Status is not ("pausing" or "invalidInstance");
    public bool Muted { get; private set; }
    public bool BreakOnError { get; private set; }
    public string? PauseError { get; private set; }
    public string? ErrorStage { get; private set; }
    public int ErrorPin { get; private set; } = -1;
    public bool BlocksMap => IsActive && (!IsConnected || IsPaused);
    public string Status { get; private set; } = "idle";
    public string? Error { get; private set; }
    public string SelectedInstanceId { get; private set; } = string.Empty;
    public long PauseId { get; private set; }
    public BlueprintDebugFrame? CurrentFrame => Stack.FirstOrDefault();
    public BlueprintDebugFrame? SelectedFrame { get; private set; }
    public IReadOnlyList<BlueprintDebugFrame> Stack { get; private set; } = [];
    public IReadOnlyList<BlueprintDebugTrace> Trace => trace;
    public IReadOnlyList<BlueprintBreakpoint> Breakpoints => breakpoints;
    public IReadOnlyList<BlueprintDebugWatch> Watches => watches;
    public IReadOnlyList<BlueprintDebugInstance> Instances { get; private set; } = [];
    internal string RunId { get; private set; } = string.Empty;
    internal bool Synchronized => IsConnected && published == revision;

    public event EventHandler? Changed;
    public event EventHandler<BlueprintDebugPosition>? NavigationRequested;

    public void SetRunState(ProjectRunState state, bool requested)
    {
        if (state == ProjectRunState.Running && requested && !IsActive && !disposed)
        {
            refreshBindings();
            IsActive = true;
            generation = runner.RunGeneration;
            connection = 0;
            Status = "connecting";
            notify();
        }
        else if (state == ProjectRunState.Idle && IsActive)
        {
            IsActive = false;
            clearConnection();
            Status = "idle";
            notify();
        }
    }

    public void SetConnection(bool available)
    {
        if (disposed || !IsActive || available && lifetime is not null && connection == runner.ConnectionGeneration)
            return;
        clearConnection();
        Status = available || connection == 0 ? "connecting" : "disconnected";
        if (available)
        {
            connection = runner.ConnectionGeneration;
            RunId = Guid.NewGuid().ToString("N");
            lifetime = new CancellationTokenSource();
            timer.Start();
            _ = pumpAsync();
        }
        notify();
    }

    private void clearPause()
    {
        PauseId = 0;
        PauseError = null;
        ErrorStage = null;
        ErrorPin = -1;
        clearPages();
        Stack = [];
        SelectedFrame = null;
    }

    private void clearConnection()
    {
        timer.Stop();
        CancellationTokenSource? previous = lifetime;
        lifetime = null;
        previous?.Cancel();
        previous?.Dispose();
        busy = false;
        published = -1;
        retryAt = 0;
        knownHits = 0;
        hits.Clear();
        pending?.Completion.TrySetResult(false);
        pending = null;
        IsConnected = false;
        Error = null;
        RunId = string.Empty;
        automationObservation?.Dispose();
        automationObservation = null;
        SelectedInstanceId = string.Empty;
        actors.Clear();
        otherInstances.Clear();
        Instances = [];
        trace.Clear();
        clearPause();
    }

    public void SelectInstance(string id)
    {
        if (id == SelectedInstanceId || !IsActive || IsPaused)
            return;
        SelectedInstanceId = id;
        knownHits = -1;
        hits.Clear();
        trace.Clear();
        configure();
    }

    public void SetMuted(bool muted)
    {
        if (Muted == muted)
            return;
        Muted = muted;
        configure();
    }

    public void SetBreakOnError(bool enabled)
    {
        if (BreakOnError == enabled)
            return;
        BreakOnError = enabled;
        configure();
    }

    public long HitCount(BlueprintBreakpoint breakpoint) => hits.GetValueOrDefault(breakpoint.Id);

    public void SelectFrame(long id)
    {
        BlueprintDebugFrame? frame = Stack.FirstOrDefault(candidate => candidate.Id == id);
        if (frame is null)
            return;
        SelectedFrame = frame;
        notify();
        Navigate(frame.Position);
    }

    public void Navigate(BlueprintDebugPosition position) => NavigationRequested?.Invoke(this, position);

    public IDisposable Observe(string graph)
    {
        int count = observed.GetValueOrDefault(graph);
        observed[graph] = count + 1;
        if (count == 0)
            configure();
        return new Observation(this, graph);
    }

    internal void ObserveForAutomation(string graph)
    {
        automationObservation?.Dispose();
        automationObservation = graph.Length == 0 ? null : Observe(graph);
    }

    private sealed class Observation(BlueprintDebugSession owner, string graph) : IDisposable
    {
        private bool closed;

        public void Dispose()
        {
            if (closed)
                return;
            closed = true;
            if (--owner.observed[graph] == 0)
            {
                owner.observed.Remove(graph);
                owner.configure();
            }
        }
    }

    public Task<bool> CommandAsync(string command)
    {
        if (command == "pause" ? !CanPause : pending is not null || !IsConnected || !IsPaused
            || command is not ("continue" or "into" or "over" or "out")
            || command == "out" && Stack.Count < 2 || IsErrorPause && command != "continue")
            return Task.FromResult(false);
        TaskCompletionSource<bool> completion = new(TaskCreationOptions.RunContinuationsAsynchronously);
        pending = new PendingCommand(command, PauseId, completion);
        notify();
        _ = pumpAsync();
        return completion.Task;
    }

    internal void UpdateActors(JsonObject groups)
    {
        Dictionary<string, BlueprintDebugInstance> next = new(StringComparer.Ordinal);
        foreach (JsonObject actor in groups.SelectMany(group => group.Value is JsonArray rows ? rows.OfType<JsonObject>() : []))
        {
            if (actor["runtimeId"]?.GetValue<string>() is not string id)
                continue;
            string path = actor["bp"]?.GetValue<string>() ?? "";
            string graph = path.StartsWith("Data.Blueprints.", StringComparison.Ordinal)
                ? "Blueprints/" + path["Data.Blueprints.".Length..].Replace('.', '/') : path;
            string tag = actor["tag"]?.GetValue<string>() ?? "";
            if (tag.Length == 0)
                tag = path.Split('.').Last();
            string label = actor["position"] is JsonArray { Count: >= 2 } position
                ? $"{tag} ({position[0]}, {position[1]})  #{id}" : $"{tag}  #{id}";
            next[id] = new BlueprintDebugInstance(id, graph, label);
        }
        if (actors.Count == next.Count && next.All(item => actors.GetValueOrDefault(item.Key) == item.Value))
            return;
        actors.Clear();
        foreach ((string id, BlueprintDebugInstance actor) in next)
            actors.Add(id, actor);
        refreshInstances();
        notify();
    }

    private void refreshInstances()
    {
        Instances = actors.Values.Concat(otherInstances.Values.Where(item => !actors.ContainsKey(item.Id)))
            .OrderBy(item => item.Label, StringComparer.Ordinal).ToArray();
    }

    private void configure()
    {
        ++revision;
        retryAt = 0;
        if (IsActive && !busy && lifetime is not null)
            Dispatcher.UIThread.Post(() => _ = pumpAsync());
        notify();
    }

    private void notify()
    {
        if (!disposed)
            Changed?.Invoke(this, EventArgs.Empty);
    }

    public void Dispose()
    {
        if (disposed)
            return;
        disposeBindings();
        disposed = true;
        if (activePageLoads == 0)
            pageSlots.Dispose();
        data.Documents.ContentChanged -= onDocumentsChanged;
        timer.Tick -= onTick;
        clearConnection();
        IsActive = false;
        breakpoints.Clear();
        watches.Clear();
    }
}
