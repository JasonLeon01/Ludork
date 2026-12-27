using Avalonia.Threading;
using Ludork.Models;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

public sealed class LiveDebugSession : IMapEditingContext, IDisposable
{
    public MapDocumentSnapshot? ReadMapDocument(string mapKey)
    {
        return ReadMapSnapshot(mapKey) is JsonObject snapshot ? new MapDocumentSnapshot(snapshot) : null;
    }

    private readonly ProjectRunnerService runner;
    private readonly BlueprintDebugSession blueprintDebug;
    private readonly long generation;
    private readonly CancellationTokenSource lifetime = new();
    private readonly DispatcherTimer timer = new() { Interval = TimeSpan.FromMilliseconds(100) };
    private readonly record struct Command(JsonObject Request, TaskCompletionSource<JsonObject>? Reply = null,
        CancellationToken CancellationToken = default, LiveComponentList? Source = null);

    private readonly List<Command> commands = [];
    private TaskCompletionSource<JsonObject>? inFlight;
    private JsonObject? snapshot;
    private long connection;
    private bool connected;
    private bool pumping;
    private bool pumpScheduled;
    private bool pollPending;
    private bool refreshMap;
    private bool disposed;
    private int pollCount;
    private string? selectedActorId;

    public LiveDebugSession(ProjectRunnerService runner, BlueprintDebugSession blueprintDebug)
    {
        this.runner = runner;
        this.blueprintDebug = blueprintDebug;
        blueprintDebug.Changed += onDebugChanged;
        generation = runner.RunGeneration;
        timer.Tick += onTick;
    }

    public bool IsRuntime => true;
    private bool editable;
    public bool IsEditable
    {
        get => editable && !blueprintDebug.BlocksMap;
        private set => editable = value;
    }

    private void onDebugChanged(object? sender, EventArgs args)
    {
        if (blueprintDebug.BlocksMap)
        {
            clearCommands();
            if (editable)
            {
                editable = false;
                StateChanged?.Invoke(this, EventArgs.Empty);
            }
        }
    }
    public string? MapKey { get; private set; }
    public string Context { get; private set; } = string.Empty;
    internal long Connection => connection;
    internal bool IsCurrent(string context, long expectedConnection)
        => !disposed && IsEditable && context == Context && expectedConnection == connection
            && runner.IsCurrentConnection(generation, connection);
    public string Status { get; private set; } = "waiting";
    public event EventHandler<MapPreviewChangedEventArgs>? Changed;
    public event EventHandler? StateChanged;
    public event EventHandler<string>? ErrorReceived;
    internal event Action<string, string, string, long>? ListRevisionChanged;

    public JsonObject? ReadMapSnapshot(string mapKey)
    {
        return string.Equals(mapKey, MapKey, StringComparison.Ordinal)
            ? snapshot?.DeepClone() as JsonObject : null;
    }

    public void SetConnection(bool available)
    {
        connected = false;
        refreshMap = false;
        IsEditable = false;
        clearCommands();
        timer.Stop();
        Status = available ? "waiting" : "disconnected";
        StateChanged?.Invoke(this, EventArgs.Empty);
        if (!disposed && available)
        {
            connection = runner.ConnectionGeneration;
            Context = string.Empty;
            timer.Start();
            _ = pumpAsync();
        }
    }

    public void SelectActor(string? actorId)
    {
        if (selectedActorId == actorId)
            return;
        selectedActorId = actorId;
        if (IsEditable && actorId is not null)
            enqueue(new JsonObject { ["action"] = "info", ["actorId"] = actorId });
    }

    public bool PaintMapCells(string mapKey, string layerName, IReadOnlyList<MapTileEdit> cells, string? tilesetKey = null)
    {
        if (!canEdit(mapKey) || cells.Count == 0
            || snapshot?["layers"]?[layerName] is not JsonObject layer
            || layer["visible"]?.GetValue<bool>() == false)
            return false;
        int width = snapshot["width"]!.GetValue<int>();
        int height = snapshot["height"]!.GetValue<int>();
        MapTileEdit[] validCells = cells.Where(cell => cell.X >= 0 && cell.Y >= 0
            && cell.X < width && cell.Y < height).ToArray();
        string? boundTileset = layer["layerTileset"]?.GetValue<string>();
        if (validCells.Any(cell => cell.TileNumber.HasValue)
            && (string.IsNullOrEmpty(boundTileset) || tilesetKey is not null && tilesetKey != boundTileset))
            return false;
        foreach (MapTileEdit[] batch in validCells.Chunk(128))
        {
            JsonArray values = [];
            foreach (MapTileEdit cell in batch)
            {
                JsonNode? tileId = cell.AutoTileKey is not null
                    ? JsonValue.Create(cell.AutoTileKey) : JsonValue.Create(cell.TileNumber);
                values.Add(new JsonObject { ["x"] = cell.X, ["y"] = cell.Y, ["tileId"] = tileId });
            }
            enqueue(new JsonObject { ["action"] = "tiles", ["layer"] = layerName, ["tiles"] = values });
        }
        return validCells.Length != 0;
    }

    public bool MoveActor(string mapKey, string layerName, string actorId, int x, int y)
    {
        if (snapshot?["actors"] is JsonObject groups && groups.SelectMany(
            group => (group.Value as JsonArray)?.OfType<JsonObject>() ?? []).Any(
                actor => actor["runtimeId"]?.GetValue<string>() == actorId && actor["parentRuntimeId"] is not null))
            return false;
        return canEdit(mapKey) && enqueue(new JsonObject
        {
            ["action"] = "move", ["layer"] = layerName, ["actorId"] = actorId, ["x"] = x, ["y"] = y,
        });
    }

    public bool DeleteActor(string mapKey, string layerName, string actorId)
    {
        return canEdit(mapKey) && enqueue(new JsonObject
        {
            ["action"] = "delete", ["layer"] = layerName, ["actorId"] = actorId,
        });
    }

    public bool SetActorVariable(string mapKey, string layerName, string actorId, string name, JsonNode? value)
    {
        return canEdit(mapKey) && enqueue(new JsonObject
        {
            ["action"] = "setVariable", ["layer"] = layerName, ["actorId"] = actorId,
            ["name"] = name, ["value"] = value?.DeepClone(),
        });
    }

    private bool canEdit(string mapKey) => !disposed && IsEditable
        && string.Equals(mapKey, MapKey, StringComparison.Ordinal);

    private bool enqueue(JsonObject command)
    {
        if (disposed || !IsEditable)
            return false;
        command["context"] = Context;
        string? action = command["action"]?.GetValue<string>();
        if (action == "tiles" && commands.Count != 0 && mergeTileCommand(commands[^1].Request, command))
            return true;
        if (action is "move" or "setVariable" or "info" && commands.Count != 0)
        {
            JsonObject previous = commands[^1].Request;
            if (commands[^1].Reply is null && previous["action"]?.GetValue<string>() == action
                && previous["actorId"]?.GetValue<string>() == command["actorId"]?.GetValue<string>()
                && previous["name"]?.GetValue<string>() == command["name"]?.GetValue<string>()
                && (command["name"]?.GetValue<string>().StartsWith("__component:", StringComparison.Ordinal) != true
                    || previous["value"] is JsonObject before && command["value"] is JsonObject after
                        && before.Count == 1 && after.Count == 1 && before.First().Key == after.First().Key))
            {
                commands[^1] = new(command);
                return true;
            }
        }
        commands.Add(new(command));
        return true;
    }

    internal Task<JsonObject> RequestComponentAsync(string context, JsonObject request,
        CancellationToken cancellationToken = default, LiveComponentList? source = null)
    {
        if (cancellationToken.IsCancellationRequested)
            return Task.FromCanceled<JsonObject>(cancellationToken);
        if (!IsCurrent(context, connection))
            return Task.FromResult(staleTarget());
        request["context"] = context;
        if (source is not null && !cancellationToken.CanBeCanceled && commands.Count != 0
            && commands[^1] is { Reply: { } existing, CancellationToken.CanBeCanceled: false } prior
            && ReferenceEquals(source, prior.Source) && sameListField(prior.Request, request))
        {
            commands[^1] = prior with { Request = request };
            return existing.Task;
        }
        TaskCompletionSource<JsonObject> reply = new(TaskCreationOptions.RunContinuationsAsynchronously);
        commands.Add(new(request, reply, cancellationToken, source));
        schedulePump();
        return reply.Task.WaitAsync(cancellationToken);
    }

    private static bool sameListField(JsonObject first, JsonObject next)
        => JsonScalar.String(first["operation"]) == "set"
            && JsonScalar.String(next["operation"]) == "set"
            && JsonNode.DeepEquals(first["rowId"], next["rowId"])
            && JsonNode.DeepEquals(first["field"], next["field"]);

    private static JsonObject staleTarget() => new() { ["success"] = false, ["error"] = "stale_context" };

    private void clearCommands()
    {
        pollPending = false;
        inFlight?.TrySetResult(staleTarget());
        foreach (Command command in commands)
            command.Reply?.TrySetResult(staleTarget());
        commands.Clear();
    }

    private static bool mergeTileCommand(JsonObject previous, JsonObject next)
    {
        if (previous["action"]?.GetValue<string>() != "tiles"
            || previous["context"]?.GetValue<string>() != next["context"]?.GetValue<string>()
            || previous["layer"]?.GetValue<string>() != next["layer"]?.GetValue<string>()
            || previous["tiles"] is not JsonArray previousTiles || next["tiles"] is not JsonArray nextTiles)
            return false;
        Dictionary<(int X, int Y), JsonObject> cells = [];
        foreach (JsonObject cell in previousTiles.Concat(nextTiles).OfType<JsonObject>())
            cells[(cell["x"]!.GetValue<int>(), cell["y"]!.GetValue<int>())] = cell;
        if (cells.Count > 128)
            return false;
        previous["tiles"] = new JsonArray(cells.Values.Select(cell => cell.DeepClone()).ToArray());
        return true;
    }

    private bool HasPendingWork => connected && (commands.Count != 0 || pollPending || refreshMap);

    private void schedulePump()
    {
        if (disposed || pumpScheduled || pumping || !HasPendingWork)
            return;
        pumpScheduled = true;
        Dispatcher.UIThread.Post(() =>
        {
            pumpScheduled = false;
            if (HasPendingWork)
                _ = pumpAsync();
        }, DispatcherPriority.Background);
    }

    private void onTick(object? sender, EventArgs args)
    {
        if (inFlight is not null)
            pollPending = true;
        _ = pumpAsync();
    }

    private static IEnumerable<(string Id, JsonObject Group)> spriteGroups(JsonObject? actors)
    {
        if (actors is null)
            yield break;
        foreach (JsonObject actor in actors.SelectMany(pair => (pair.Value as JsonArray)?.OfType<JsonObject>() ?? []))
            if (actor["visual"]?[InstancedSpriteFields.Name] is JsonObject group &&
                JsonScalar.String(actor["runtimeId"]) is string id)
                yield return (id, group);
    }

    private Dictionary<string, JsonArray> includeSpriteRevisions(JsonObject request)
    {
        Dictionary<string, JsonArray> cached = new(StringComparer.Ordinal);
        if (JsonScalar.String(request["action"]) is not ("start" or "poll" or "setVariable"))
            return cached;
        JsonObject revisions = [];
        if (connected && JsonScalar.String(request["action"]) != "start")
            foreach ((string id, JsonObject group) in spriteGroups(snapshot?["actors"] as JsonObject))
            {
                if (group["instances"] is JsonArray rows && JsonScalar.TryGetInt64(group["revision"], out long revision))
                {
                    revisions[id] = revision;
                    cached[id] = rows;
                }
                if (cached.Count == 512)
                    break;
            }
        request["spriteRevisions"] = revisions;
        return cached;
    }

    private Command takeCommand()
    {
        if (!connected || refreshMap)
        {
            refreshMap = pollPending = false;
            return new(new JsonObject { ["action"] = "start" });
        }
        if (commands.Count != 0 && !pollPending)
        {
            Command command = commands[0];
            commands.RemoveAt(0);
            return command;
        }
        pollPending = false;
        return new(new JsonObject
        {
            ["action"] = "poll", ["context"] = Context,
            ["actorId"] = selectedActorId, ["includeInfo"] = pollCount++ % 2 == 0,
        });
    }

    private async Task pumpAsync()
    {
        if (pumping || disposed || blueprintDebug.BlocksMap)
            return;
        if (!runner.IsCurrentConnection(generation, connection))
        {
            clearCommands();
            return;
        }
        pumping = true;
        long activeConnection = connection;
        Command command = default;
        bool collectsMap = false;
        try
        {
            command = takeCommand();
            inFlight = command.Reply;
            command.CancellationToken.ThrowIfCancellationRequested();
            collectsMap = JsonScalar.String(command.Request["action"]) is "poll" or "setVariable" or "tiles" or "move" or "delete";
            Dictionary<string, JsonArray> cached = includeSpriteRevisions(command.Request);
            JsonObject? response = await runner.SendLiveDebugRequestAsync(command.Request, generation, activeConnection,
                lifetime.Token, command.CancellationToken);
            if (disposed || activeConnection != connection || !runner.IsCurrentConnection(generation, activeConnection))
                return;
            if (response is null)
            {
                SetConnection(false);
                return;
            }
            if (JsonScalar.Bool(response, "blocked"))
            {
                clearCommands();
                IsEditable = false;
                StateChanged?.Invoke(this, EventArgs.Empty);
                return;
            }
            bool success = JsonScalar.Bool(response, "success");
            if (success)
                connected = true;
            else if (collectsMap && !response.ContainsKey("context")
                && JsonScalar.String(response["code"]) != "request_too_large")
                refreshMap = true;
            if (inFlight is null || response["actors"] is JsonObject || response["map"] is JsonObject
                || response["tileChanges"] is JsonArray)
            {
                if (cached.Count > 0 && JsonScalar.String(response["context"]) == Context)
                    foreach ((string id, JsonObject group) in spriteGroups(response["actors"] as JsonObject))
                        if (!group.ContainsKey("instances") && cached.TryGetValue(id, out JsonArray? rows))
                            group["instances"] = rows.DeepClone();
                applyResponse(response);
            }
            if (inFlight is not null)
                inFlight.TrySetResult(response);
            else if (!success)
            {
                string error = JsonScalar.String(response["error"], "Live Debug request failed.");
                ErrorReceived?.Invoke(this, error);
                if (!connected)
                {
                    timer.Stop();
                    Status = "unavailable";
                    StateChanged?.Invoke(this, EventArgs.Empty);
                }
            }
        }
        catch (OperationCanceledException) when (command.CancellationToken.IsCancellationRequested)
        {
            inFlight?.TrySetCanceled(command.CancellationToken);
        }
        catch (Exception exception)
        {
            if (disposed || activeConnection != connection || !runner.IsCurrentConnection(generation, activeConnection))
                return;
            refreshMap = collectsMap;
            if (inFlight is not null)
                inFlight.TrySetResult(new JsonObject
                {
                    ["success"] = false, ["code"] = "transport_error", ["error"] = exception.Message
                });
            else
                ErrorReceived?.Invoke(this, exception.Message);
        }
        finally
        {
            if (inFlight is { Task.IsCompleted: false })
                inFlight.TrySetResult(staleTarget());
            inFlight = null;
            pumping = false;
            schedulePump();
        }
    }

    private void applyResponse(JsonObject response)
    {
        string nextContext = response["context"]?.GetValue<string>() ?? Context;
        string? nextMapKey = response["mapKey"]?.GetValue<string>() ?? MapKey;
        bool contextChanged = nextContext != Context;
        if (response["actors"] is JsonObject actorGroups)
            blueprintDebug.UpdateActors(actorGroups);
        else if (contextChanged)
            blueprintDebug.UpdateActors([]);
        if (contextChanged)
        {
            clearCommands();
            selectedActorId = null;
            snapshot = null;
        }
        Context = nextContext;
        MapKey = nextMapKey;
        if (response["editable"] is JsonValue editable)
            IsEditable = connected && editable.GetValue<bool>();
        Status = response["status"]?.GetValue<string>() ?? (IsEditable ? "ready" : "waiting");
        List<JsonDataEdit> edits = [];
        bool replaced = response["map"] is JsonObject;
        if (response["map"] is JsonObject map)
        {
            JsonObject nextSnapshot = (JsonObject)map.DeepClone();
            if (!contextChanged && snapshot is not null)
            {
                nextSnapshot["BPClassVarChanged"] = snapshot["BPClassVarChanged"]?.DeepClone();
                nextSnapshot["runtimeInfo"] = snapshot["runtimeInfo"]?.DeepClone();
            }
            snapshot = nextSnapshot;
        }
        if (snapshot is not null)
        {
            if (response["tileChanges"] is JsonArray tileChanges)
            {
                foreach (JsonObject cell in tileChanges.OfType<JsonObject>())
                {
                    string layer = cell["layer"]!.GetValue<string>();
                    int x = cell["x"]!.GetValue<int>();
                    int y = cell["y"]!.GetValue<int>();
                    edits.Add(new JsonDataEdit(JsonDataEdit.Operation.Set, ["layers", layer, "tiles", y, x], cell["tile"]));
                    edits.Add(new JsonDataEdit(JsonDataEdit.Operation.Set, ["layers", layer, "autoTiles", y, x], cell["autoTile"]));
                }
            }
            if (response["actors"] is JsonObject actors)
                edits.Add(new JsonDataEdit(JsonDataEdit.Operation.Set, ["actors"], actors));
            JsonObject variables = snapshot["BPClassVarChanged"]?.DeepClone() as JsonObject ?? [];
            if (response["variables"] is JsonObject values)
            {
                foreach ((string id, JsonNode? value) in values)
                    variables[id] = value?.DeepClone();
            }
            if (response["info"] is JsonObject source && JsonScalar.String(source["actorId"]) is string actorId)
            {
                JsonObject info = (JsonObject)source.DeepClone();
                if (info["schema"] is JsonObject schema)
                    foreach (JsonObject descriptor in schema.Select(entry => entry.Value).OfType<JsonObject>())
                        if (descriptor["collection"] is JsonObject summary &&
                            JsonScalar.String(descriptor["componentName"]) is string componentName &&
                            JsonScalar.String(summary["member"]) is string member)
                        {
                            descriptor["collection"] = member;
                            ListRevisionChanged?.Invoke(actorId, componentName, member, JsonScalar.Int64(summary["revision"]));
                        }
                variables[actorId] = info["values"]?.DeepClone();
                JsonObject runtimeInfo = snapshot["runtimeInfo"]?.DeepClone() as JsonObject ?? [];
                runtimeInfo[actorId] = info;
                edits.Add(new JsonDataEdit(JsonDataEdit.Operation.Set, ["runtimeInfo"], runtimeInfo));
            }
            if (!JsonNode.DeepEquals(variables, snapshot["BPClassVarChanged"]))
                edits.Add(new JsonDataEdit(JsonDataEdit.Operation.Set, ["BPClassVarChanged"], variables));
            foreach (JsonDataEdit edit in edits)
                edit.Apply(snapshot);
        }
        StateChanged?.Invoke(this, EventArgs.Empty);
        if (MapKey is not null)
        {
            MapDataEditedEventArgs? change = replaced || contextChanged ? null : new(MapKey, edits);
            Changed?.Invoke(this, new MapPreviewChangedEventArgs(MapKey, change));
        }
    }

    public void Dispose()
    {
        if (disposed)
            return;
        disposed = true;
        blueprintDebug.Changed -= onDebugChanged;
        timer.Stop();
        lifetime.Cancel();
        clearCommands();
        snapshot = null;
        IsEditable = false;
        lifetime.Dispose();
    }
}
