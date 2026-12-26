using Avalonia.Threading;
using Ludork.Models;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

public sealed partial class BlueprintDebugSession
{
    private long retryAt;
    private long knownHits;

    private async void onTick(object? sender, EventArgs args)
    {
        if (trimTrace())
            notify();
        await pumpAsync();
    }

    private bool trimTrace()
    {
        long cutoff = Environment.TickCount64 - 1500;
        int remove = Math.Max(0, trace.Count - 4096);
        while (remove < trace.Count && trace[remove].Timestamp < cutoff)
            remove++;
        if (remove == 0)
            return false;
        trace.RemoveRange(0, remove);
        return true;
    }

    private IEnumerable<JsonObject> configuration()
    {
        foreach (string graph in observed.Keys)
            yield return new JsonObject { ["graph"] = graph };
        foreach (BlueprintBreakpoint entry in breakpoints)
        {
            if (entry.Bound)
            {
                yield return new JsonObject
                {
                    ["graph"] = entry.Position.Graph, ["event"] = entry.Position.Event, ["node"] = entry.Position.Node,
                    ["id"] = entry.Id, ["enabled"] = entry.Enabled, ["hitMode"] = entry.HitMode, ["hitEvery"] = entry.HitEvery
                };
            }
        }
    }

    private JsonObject[] batches()
    {
        List<JsonObject> result = [];
        JsonArray records = [];
        int size = 0;
        foreach (JsonObject row in configuration())
        {
            int bytes = JsonSerializer.SerializeToUtf8Bytes(row).Length + 1;
            if (records.Count != 0 && size + bytes > RuntimeConstants.BridgeMessageBytes - 1024)
            {
                result.Add(new JsonObject { ["action"] = "blueprintConfig", ["records"] = records });
                records = [];
                size = 0;
            }
            records.Add(row);
            size += bytes;
        }
        result.Add(new JsonObject
        {
            ["action"] = "blueprintStart", ["records"] = records, ["instance"] = SelectedInstanceId,
            ["knownPause"] = PauseId, ["knownHits"] = knownHits, ["muted"] = Muted, ["breakOnError"] = BreakOnError
        });
        result[0]["reset"] = true;
        return result.ToArray();
    }

    private async Task pumpAsync()
    {
        if (busy || disposed || lifetime is null || !runner.IsCurrentConnection(generation, connection))
            return;
        CancellationToken token = lifetime.Token;
        long version = revision;
        bool configuring = published != version && Environment.TickCount64 >= retryAt;
        if (published != version && !configuring && pending is null)
            return;
        busy = true;
        try
        {
            PendingCommand? command = configuring ? null : pending;
            JsonObject[] requests = configuring ? batches() :
                command is null ? [new JsonObject { ["action"] = "blueprintPoll", ["knownPause"] = PauseId, ["knownHits"] = knownHits }] :
                command.Mode == "pause" ? [new JsonObject { ["action"] = "blueprintPause" }] :
                [new JsonObject { ["action"] = "blueprintResume", ["pause"] = command.Pause, ["mode"] = command.Mode }];
            JsonObject? response = null;
            foreach (JsonObject request in requests)
            {
                response = await runner.SendLiveDebugRequestAsync(request, generation, connection, token);
                if (token.IsCancellationRequested)
                    return;
                if (response is null)
                {
                    SetConnection(false);
                    return;
                }
                if (response["success"]?.GetValue<bool>() != true)
                {
                    string message = response["error"]?.GetValue<string>() ?? "Blueprint debugging is unavailable.";
                    if (configuring && revision == version)
                        retryAt = Environment.TickCount64 + 500;
                    if (command is not null)
                        pending = null;
                    if (Status != "error" || message != Error || command is not null)
                    {
                        Error = message;
                        Status = "error";
                        notify();
                    }
                    command?.Completion.TrySetResult(false);
                    return;
                }
            }
            if (configuring)
            {
                published = version;
                IsConnected = true;
                retryAt = 0;
                if (version == revision && response!["instance"]?.GetValue<string>() is string instance)
                    SelectedInstanceId = instance;
            }
            if (command is not null)
                pending = null;
            accept(response!);
            command?.Completion.TrySetResult(true);
        }
        catch (OperationCanceledException) when (token.IsCancellationRequested)
        {
        }
        finally
        {
            if (!token.IsCancellationRequested)
            {
                busy = false;
                if (pending is not null || revision != version)
                    Dispatcher.UIThread.Post(() => _ = pumpAsync());
            }
        }
    }

    private static IEnumerable<JsonObject> rows(JsonNode? node) => node is JsonArray array
        ? array.OfType<JsonObject>() : [];

    private static BlueprintDebugPosition positionOf(JsonObject row) =>
        new(row["graph"]!.GetValue<string>(), row["event"]!.GetValue<string>(), row["node"]!.GetValue<int>());

    private BlueprintDebugFrame readFrame(JsonObject item)
    {
        BlueprintDebugPosition position = positionOf(item);
        return new BlueprintDebugFrame(item["id"]!.GetValue<long>(), position,
            item["instance"]?.GetValue<string>() ?? "", readValues(position, item["values"]));
    }

    private IReadOnlyList<BlueprintDebugValue> readValues(BlueprintDebugPosition position, JsonNode? raw)
    {
        JsonObject? graph = graphData(position.Graph, out EditorDocument? resource);
        JsonArray? nodes = graph?["nodeGraph"]?[position.Event]?["nodes"] as JsonArray;
        BlueprintNodeDefinitionSet? definitions = nodes is null || resource is null ? null : definitionsFor(resource);
        List<BlueprintDebugValue> values = [];
        foreach (JsonObject value in rows(raw))
        {
            int node = value["node"]?.GetValue<int>() ?? -1;
            int pin = value["pin"]?.GetValue<int>() ?? -1;
            string scope = value["scope"]!.GetValue<string>();
            string name = value["name"]!.GetValue<string>();
            if (scope is "input" or "output" && nodes is not null && node >= 0 && node < nodes.Count
                && nodes[node]?["nodeFunction"]?.GetValue<string>() is string path
                && definitions?.RuntimeLookup.GetValueOrDefault(path) is BlueprintGraphNodeDefinition definition)
            {
                BlueprintGraphPortDirection direction = scope == "input"
                    ? BlueprintGraphPortDirection.Input : BlueprintGraphPortDirection.Output;
                name = definition.Ports.FirstOrDefault(port => port.Direction == direction
                    && port.Kind == BlueprintGraphPortKind.Params && port.PinIndex == pin)?.Name ?? name;
            }
            bool unevaluated = value["unevaluated"]?.GetValue<bool>() == true;
            string display = unevaluated ? LocaleService.Get("BP_DEBUG_NOT_EVALUATED") : value["value"]!.GetValue<string>();
            values.Add(new BlueprintDebugValue(scope, name, display, node, pin,
                value["reference"]?.GetValue<long>() ?? 0, unevaluated));
        }
        return values;
    }

    private void accept(JsonObject response)
    {
        string status = response["status"]!.GetValue<string>();
        long pause = response["pause"]?.GetValue<long>() ?? 0;
        bool changed = status != Status || Error is not null || pause != PauseId;
        Error = null;
        Status = status;
        if (response["instance"]?.GetValue<string>() == SelectedInstanceId && response["hitRevision"] is JsonNode hitRevision)
        {
            knownHits = hitRevision.GetValue<long>();
            hits.Clear();
            changed = true;
            foreach (JsonObject item in rows(response["hits"]))
            {
                long id = item["id"]!.GetValue<long>();
                long count = item["count"]!.GetValue<long>();
                hits[id] = count;
            }
        }
        if (response["instances"] is JsonNode instances)
        {
            otherInstances.Clear();
            foreach (JsonObject item in rows(instances))
            {
                string id = item["id"]!.GetValue<string>();
                otherInstances[id] = new BlueprintDebugInstance(id, item["graph"]!.GetValue<string>(), item["label"]!.GetValue<string>());
            }
            refreshInstances();
            changed = true;
        }
        long timestamp = Environment.TickCount64;
        foreach (JsonObject item in rows(response["trace"]))
        {
            string id = item["instance"]?.GetValue<string>() ?? "";
            if (SelectedInstanceId.Length != 0 && SelectedInstanceId != id)
                continue;
            trace.Add(new BlueprintDebugTrace(positionOf(item), item["source"]!.GetValue<int>(),
                item["output"]!.GetValue<int>(), id, timestamp));
            changed = true;
        }
        trimTrace();
        if (pause != PauseId)
        {
            clearPause();
            if (pause != 0)
            {
                PauseId = pause;
                PauseError = response["exception"]?.GetValue<string>();
                ErrorStage = response["stage"]?.GetValue<string>();
                ErrorPin = response["pin"]?.GetValue<int>() ?? -1;
                Stack = rows(response["stack"]).Select(readFrame).ToArray();
                SelectedFrame = CurrentFrame;
                notify();
                if (SelectedFrame is not null)
                    Navigate(SelectedFrame.Position);
                return;
            }
        }
        if (changed)
            notify();
    }
}
