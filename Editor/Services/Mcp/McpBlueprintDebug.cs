using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;
using System.Threading.Tasks;

namespace Ludork.Services.Mcp;

internal static class McpBlueprintDebug
{
    private const string Graph = "Exact graph key: Blueprints/<key>, CommonFunctions/<key> or General/<type>/<member>.";
    private const string Session = "Project session from blueprint_debug_status.";
    private const string Run = "Current connection from blueprint_debug_status. Empty string before Play.";
    private const string Pause = "Current pauseId from blueprint_debug_status.";

    internal static IEnumerable<McpTool> Tools()
    {
        yield return new("blueprint_debug_status", "Inspect the Live Debug session, instances, hit counts, breakpoint settings, watches, error location, stack and recent execution edges. Node indices start at zero. Poll after control commands.",
            McpAccess.Read, McpSchema.Object(), (context, _, _) => Task.FromResult(status(context)), ToolExecution.Observe);
        yield return new("blueprint_debug_values", "Read captured values in a paused frame. Expand a returned reference to inspect children or additional roots without running expressions. References expire on resume. Pin indices start at zero.",
            McpAccess.Read, McpSchema.Object(
                ("runId", McpSchema.String(Run), true), ("pauseId", McpSchema.Int64(Pause), true),
                ("frameId", McpSchema.Int64("Frame from the current paused stack. Defaults to the innermost frame."), false),
                ("reference", McpSchema.Int64("Positive value reference from this frame. Omit offset and limit when expanding."), false),
                ("cursor", McpSchema.Int64("Use next from the previous page of this reference. Omit on the first page."), false),
                ("offset", McpSchema.Integer("First row, default 0"), false), ("limit", McpSchema.Integer("Rows, default 100, maximum 200"), false)),
            (context, args, _) => valuesAsync(context, args), ToolExecution.Observe);
        yield return new("blueprint_breakpoint", "Manage breakpoints in the project EditorCache. Use graph, event and node or an existing breakpointId. Batch and mute actions take no target. Wait for synchronized during Play.",
            McpAccess.Run, McpSchema.Object(
                ("sessionId", McpSchema.String(Session), true), ("runId", McpSchema.String(Run), true),
                ("graph", McpSchema.String(Graph), false), ("event", McpSchema.String("Declared graph event name"), false),
                ("node", McpSchema.Integer("Zero-based node index in the event"), false),
                ("breakpointId", McpSchema.Int64("Current id from status. Use this for an unbound breakpoint."), false),
                ("hitMode", McpSchema.String("Optional rule for enable or disable by node. Omit to preserve the rule.", "always", "nth", "every"), false),
                ("hitEvery", McpSchema.Integer("Positive N required with nth or every."), false),
                ("action", McpSchema.String("Breakpoint action", "enable", "disable", "remove", "enableAll", "disableAll", "clearAll", "mute", "unmute"), true)),
            (context, args, _) => Task.FromResult(breakpoint(context, args)), ToolExecution.Observe);
        yield return new("blueprint_debug_control", "Pause at the next matching node, set break on error, continue, step, observe a graph or select an instance. Error pauses only allow continue. All controls share the editor session.",
            McpAccess.Run, McpSchema.Object(
                ("runId", McpSchema.String(Run), true),
                ("action", McpSchema.String("Debugger operation", "continue", "into", "over", "out", "observe", "instance", "pause", "breakOnError"), true),
                ("sessionId", McpSchema.String(Session + " Required for breakOnError only."), false),
                ("enabled", McpSchema.Boolean("Required for breakOnError only. May be set before Play."), false),
                ("pauseId", McpSchema.Int64(Pause + " Required for continue and stepping."), false),
                ("graph", McpSchema.String(Graph + " For observe only. Empty string clears the automation trace."), false),
                ("instanceId", McpSchema.String("For instance only. Runtime ID or empty string for all."), false)),
            (context, args, _) => controlAsync(context, args), ToolExecution.Observe);
        yield return new("blueprint_debug_watch", "Pin a root value by absolute index in blueprint_debug_values, or unpin by watchIndex from blueprint_debug_status. Watches persist in the project EditorCache.",
            McpAccess.Run, McpSchema.Object(
                ("sessionId", McpSchema.String(Session), true), ("runId", McpSchema.String(Run), true),
                ("pauseId", McpSchema.Int64(Pause + " Required to pin a value."), false),
                ("frameId", McpSchema.Int64("Frame ID for the value, defaults to the innermost frame."), false),
                ("valueIndex", McpSchema.Integer("Zero-based absolute value index to pin"), false),
                ("watchIndex", McpSchema.Integer("Zero-based watch index to remove"), false)),
            (context, args, _) => Task.FromResult(watch(context, args)), ToolExecution.Observe);
    }

    private static object status(McpContext context)
    {
        BlueprintDebugSession debug = context.Session.BlueprintDebug;
        LiveDebugSession? live = context.Session.MapWorkspace.LiveSession;
        return new
        {
            sessionId = context.Tasks.SessionId, debug.RunId, active = debug.IsActive, connected = debug.IsConnected,
            mapContext = live?.Context, mapKey = live?.MapKey, liveEditable = live?.IsEditable == true,
            debug.Synchronized, debug.Status, debug.Error, paused = debug.IsPaused, debug.PauseId,
            debug.SelectedInstanceId, debug.Instances, debug.Muted, debug.BreakOnError, debug.CanPause,
            debug.PauseError, debug.ErrorStage, debug.ErrorPin,
            breakpoints = debug.Breakpoints.Select(item => new { item.Id, item.Position, item.Enabled, item.Bound,
                item.HitMode, item.HitEvery, hitCount = debug.HitCount(item) }),
            watches = debug.Watches.Select(item => new { watch = item, bound = debug.IsWatchBound(item) }),
            stack = debug.Stack.Select(item => new { item.Id, item.Position, item.InstanceId, valueCount = debug.frameValues(item).Count() }),
            trace = debug.Trace.TakeLast(100).Select(item => new
            {
                item.Position, item.Source, item.Output, item.InstanceId,
                ageMs = Math.Max(0, Environment.TickCount64 - item.Timestamp)
            })
        };
    }

    private static BlueprintDebugSession current(McpContext context, JsonObject args, bool allowIdle = false)
    {
        BlueprintDebugSession debug = context.Session.BlueprintDebug;
        if (args["sessionId"] is JsonNode session && session.GetValue<string>() != context.Tasks.SessionId
            || args["runId"]!.GetValue<string>() != debug.RunId)
            throw new McpException("stale_session", "Request the current Blueprint debugging session.");
        if (debug.IsConnected)
            return debug;
        if (!allowIdle || debug.IsActive)
            throw new McpException("not_connected", "Start Play with Live Debug and wait for the connection.");
        if (context.Tasks.Busy || context.Session.EditOperations.IsBusy)
            throw new McpException("busy", "Wait for the project operation to finish.");
        return debug;
    }

    private static BlueprintDebugFrame pausedFrame(BlueprintDebugSession debug, JsonObject args)
    {
        if (!debug.IsPaused || integer64(args["pauseId"]) != debug.PauseId)
            throw new McpException("stale_pause", "Inspect the current pause before continuing.");
        long frameId = integer64(args["frameId"]) ?? debug.CurrentFrame?.Id
            ?? throw new McpException("invalid_state", "This pause has no visible frames.");
        return debug.Stack.FirstOrDefault(item => item.Id == frameId)
            ?? throw new McpException("invalid_arguments", "The frame is not in this pause.");
    }

    private static long? integer64(JsonNode? value) =>
        value is JsonValue number && number.TryGetValue(out int small) ? small : value?.GetValue<long>();

    private static async Task<object> valuesAsync(McpContext context, JsonObject args)
    {
        BlueprintDebugSession debug = current(context, args);
        BlueprintDebugFrame frame = pausedFrame(debug, args);
        if (integer64(args["reference"]) is long reference)
        {
            long cursor = integer64(args["cursor"]) ?? 0;
            if (reference <= 0 || cursor < 0 || args.ContainsKey("offset") || args.ContainsKey("limit"))
                throw new McpException("invalid_arguments", "Use a positive reference and an optional cursor without offset or limit.");
            BlueprintDebugPage? page = await debug.ExpandAsync(frame.Id, reference, cursor);
            context.CheckOpen();
            if (current(context, args) != debug || pausedFrame(debug, args) != frame || page is null)
                throw new McpException("invalid_state", "The page is unavailable. Read the current frame and reference again.");
            int? rootOffset = page.Values.FirstOrDefault() is BlueprintDebugValue first && first.Scope is not ("item" or "more")
                ? debug.frameValues(frame).TakeWhile(value => !ReferenceEquals(value, first)).Count() : null;
            return new { debug.RunId, debug.PauseId, frame.Id, frame.Position, reference, page.Next, rootOffset, page.Values };
        }
        if (args.ContainsKey("cursor"))
            throw new McpException("invalid_arguments", "A cursor requires a reference.");
        int offset = Math.Max(0, args["offset"]?.GetValue<int>() ?? 0);
        int limit = Math.Clamp(args["limit"]?.GetValue<int>() ?? 100, 1, 200);
        IEnumerable<BlueprintDebugValue> values = debug.frameValues(frame);
        return new { debug.RunId, debug.PauseId, frame.Id, frame.Position, offset,
            total = values.Count(), values = values.Skip(offset).Take(limit) };
    }

    private static object breakpoint(McpContext context, JsonObject args)
    {
        BlueprintDebugSession debug = current(context, args, true);
        string action = args["action"]!.GetValue<string>();
        if (action is "enableAll" or "disableAll" or "clearAll" or "mute" or "unmute")
        {
            if (args.Count != 3)
                throw new McpException("invalid_arguments", "Batch and mute actions take no target or hit rule.");
            if (action is "mute" or "unmute")
                debug.SetMuted(action == "mute");
            else
                debug.SetAllBreakpoints(action == "clearAll" ? null : action == "enableAll");
            return status(context);
        }
        if (integer64(args["breakpointId"]) is long id)
        {
            if (args.Count != 4 || debug.Breakpoints.FirstOrDefault(point => point.Id == id) is not BlueprintBreakpoint point)
                throw new McpException("invalid_arguments", "Supply an existing breakpointId without a graph or rule.");
            if (action == "remove")
                debug.RemoveBreakpoint(point);
            else
                debug.SetEnabled(point, action == "enable");
            return status(context);
        }
        if (args["graph"]?.GetValue<string>() is not string graph || args["event"]?.GetValue<string>() is not string name
            || args["node"]?.GetValue<int>() is not int node || node < 0)
            throw new McpException("invalid_arguments", "Supply graph, event and a zero-based node index.");
        string? mode = args["hitMode"]?.GetValue<string>();
        int? interval = args["hitEvery"]?.GetValue<int>();
        if (action == "remove" && mode is not null || (mode is "nth" or "every" ? interval is not > 0 : interval is not null))
            throw new McpException("invalid_arguments", "Supply a positive hitEvery only with nth or every when enabling or disabling a node.");
        if (!debug.IsActive)
        {
            context.Session.ProjectSave.FlushPendingChanges();
            context.Data.CompleteDocumentChanges();
        }
        BlueprintDebugPosition position = new(graph, name, node);
        if (action == "remove")
        {
            if (debug.BreakpointAt(position) is not BlueprintBreakpoint item)
                throw new McpException("invalid_arguments", "No breakpoint at this node. Use the id for a missing target.");
            debug.RemoveBreakpoint(item);
        }
        else
        {
            if (!debug.IsExecutable(position))
                throw new McpException("invalid_arguments", "Choose an execution node in an existing Blueprint graph.");
            debug.SetBreakpoint(position, action == "enable", mode, interval ?? 1);
        }
        return status(context);
    }

    private static async Task<object> commandAsync(McpContext context, JsonObject args, BlueprintDebugSession debug, string action)
    {
        bool accepted = await debug.CommandAsync(action);
        context.CheckOpen();
        current(context, args);
        if (!accepted)
            throw new McpException("invalid_state", action == "pause"
                ? "Cannot pause this run at the next node." : "This step is no longer available.");
        return status(context);
    }

    private static async Task<object> controlAsync(McpContext context, JsonObject args)
    {
        string action = args["action"]!.GetValue<string>();
        BlueprintDebugSession debug = current(context, args, action == "breakOnError");
        if (action == "breakOnError")
        {
            if (args.Count != 4 || args["enabled"] is null || args["sessionId"] is null)
                throw new McpException("invalid_arguments", "Supply sessionId, runId and enabled with breakOnError.");
            debug.SetBreakOnError(args["enabled"]!.GetValue<bool>());
            return status(context);
        }
        if (action == "pause")
        {
            if (args.Count != 2)
                throw new McpException("invalid_arguments", "Supply only runId and action to pause.");
            return await commandAsync(context, args, debug, action);
        }
        string target = action switch { "observe" => "graph", "instance" => "instanceId", _ => "pauseId" };
        if (args.Count != 3 || args[target] is null)
            throw new McpException("invalid_arguments", $"Supply runId, action and {target}.");
        if (action == "observe")
        {
            string graph = args["graph"]!.GetValue<string>();
            if (graph.Length != 0 && !debug.HasGraph(graph))
                throw new McpException("invalid_arguments", "Unknown Blueprint graph.");
            debug.ObserveForAutomation(graph);
        }
        else if (action == "instance")
        {
            string id = args["instanceId"]!.GetValue<string>();
            if (debug.IsPaused || id.Length != 0 && !debug.Instances.Any(item => item.Id == id))
                throw new McpException("invalid_arguments", "Select a live instance while the game is running.");
            debug.SelectInstance(id);
        }
        else
        {
            pausedFrame(debug, args);
            return await commandAsync(context, args, debug, action);
        }
        return status(context);
    }

    private static object watch(McpContext context, JsonObject args)
    {
        BlueprintDebugSession debug = current(context, args, true);
        if (args["watchIndex"] is JsonNode index)
        {
            int remove = index.GetValue<int>();
            if (args.Count != 3 || remove < 0 || remove >= debug.Watches.Count)
                throw new McpException("invalid_arguments", "Supply a current watchIndex to remove.");
            debug.ToggleWatch(debug.Watches[remove]);
        }
        else
        {
            BlueprintDebugFrame frame = pausedFrame(debug, args);
            int pin = args["valueIndex"]?.GetValue<int>() ?? -1;
            if (pin < 0 || debug.frameValues(frame).ElementAtOrDefault(pin) is not BlueprintDebugValue value
                || value.Scope is "more" or "item")
                throw new McpException("invalid_arguments", "Supply the absolute index of a captured root value.");
            BlueprintDebugWatch item = new(frame.Position.Graph, frame.Position.Event,
                value.Scope, value.Name, value.Node, value.Pin);
            debug.PinWatch(item);
        }
        return status(context);
    }
}
