using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services.Mcp;

internal static class McpLiveComponents
{
    internal static IEnumerable<McpTool> Tools()
    {
        JsonObject run = McpSchema.String("Active runId from blueprint_debug_status.");
        JsonObject map = McpSchema.String("Current mapContext from blueprint_debug_status.");
        JsonObject actor = McpSchema.String("Runtime Actor ID from instances in blueprint_debug_status.");
        JsonObject component = McpSchema.String("Exact component name.");
        JsonObject row = McpSchema.Integer("Current positive row ID, not a list index.");
        JsonObject offset = McpSchema.Integer("Zero-based start of the page, default 0.");
        JsonObject limit = McpSchema.Integer("Number of rows, 1–64, default 32.");
        yield return new("live_component_read",
            "While Live Debug is running, list an Actor's components and supported values. Supply component and member together for a page. rowId selects its page.",
            McpAccess.Read, McpSchema.Object(("runId", run, true), ("mapContext", map, true), ("instanceId", actor, true),
                ("component", component, false), ("member", McpSchema.String("List member.", "items", "instances"), false),
                ("offset", offset, false), ("limit", limit, false), ("rowId", row, false)),
            (context, args, token) => invokeAsync(context, args, false, token), ToolExecution.Observe);
        JsonObject integers = new() { ["type"] = "array", ["items"] = McpSchema.Integer("Integer") };
        JsonObject vector = new() { ["type"] = "array", ["items"] = new JsonObject { ["type"] = "number" }, ["description"] = "[x,y]" };
        JsonObject changes = McpSchema.Object(
            ("resource", McpSchema.String("Particle key or empty string."), false),
            ("position", vector, false), ("scale", vector, false), ("origin", vector, false),
            ("rotation", new JsonObject { ["type"] = "number", ["description"] = "Degrees." }, false),
            ("visible", McpSchema.Boolean("Visibility."), false),
            ("textureRect", new JsonObject { ["type"] = "array", ["items"] = integers.DeepClone(), ["description"] = "[[x,y,width,height]]" }, false),
            ("color", integers, false), ("kind", McpSchema.String("Billboard kind.", "text", "image"), false),
            ("fontSize", McpSchema.Integer("Font size."), false),
            ("text", McpSchema.String("Billboard text."), false),
            ("image", McpSchema.String("Billboard image under /Game/Assets/ or empty."), false));
        yield return new("live_component_edit",
            "Edit the running game only. Use set with exactly one field in changes. For resource use changes.resource. List operations except add require rowId. Inspect state after a timeout before retrying.",
            McpAccess.Run, McpSchema.Object(("runId", run, true), ("mapContext", map, true), ("instanceId", actor, true),
                ("component", component, true), ("member", McpSchema.String("Member.", "resource", "instances", "items"), true),
                ("operation", McpSchema.String("Operation.", "set", "add", "duplicate", "up", "down", "remove"), true),
                ("rowId", row, false), ("changes", changes, false)),
            (context, args, token) => invokeAsync(context, args, true, token), ToolExecution.Observe);
    }

    private static async Task<object> invokeAsync(McpContext context, JsonObject args, bool edit, CancellationToken token)
    {
        token.ThrowIfCancellationRequested();
        LiveDebugSession? session = context.Session.MapWorkspace.LiveSession;
        if (session is null || !session.IsEditable)
            throw new McpException("not_connected", "Wait for Live Debug to enter an editable map and resume execution.");
        string run = args["runId"]!.GetValue<string>();
        string map = args["mapContext"]!.GetValue<string>();
        string id = args["instanceId"]!.GetValue<string>();
        long connection = session.Connection;
        void checkSession()
        {
            context.CheckOpen();
            token.ThrowIfCancellationRequested();
            if (context.Session.MapWorkspace.LiveSession != session || context.Session.BlueprintDebug.RunId != run
                || !session.IsCurrent(map, connection))
                throw new McpException("stale_session", "Inspect the current run and map in blueprint_debug_status.");
        }

        checkSession();
        string? component = JsonScalar.String(args["component"]);
        string? member = JsonScalar.String(args["member"]);
        string op = JsonScalar.String(args["operation"]) ?? "read";
        JsonObject? changes = args["changes"] as JsonObject;
        int row = JsonScalar.Int32(args["rowId"]);
        bool inspect = !edit && component is null && member is null && args.Count == 3;
        if (!inspect && (string.IsNullOrWhiteSpace(component) || member is null || args.ContainsKey("rowId") && row < 1
            || (op == "set" ? changes?.Count != 1 : changes is not null)))
            throw new McpException("invalid_arguments", "Supply component, member and the arguments for one operation.");

        if (inspect || member == "resource")
        {
            if (edit && (op != "set" || row != 0 || changes?["resource"] is not JsonValue))
                throw new McpException("invalid_arguments", "Use set with changes.resource and no row ID.");
            JsonObject snapshot = await session.RequestComponentAsync(map,
                new JsonObject { ["action"] = "info", ["actorId"] = id }, token);
            checkSession();
            JsonObject info = requireInfo(snapshot, map, id, false);
            if (edit)
            {
                if (info["schema"]!["__component:" + component] is not JsonObject descriptor
                    || JsonScalar.String(descriptor["type"]) is not string type
                    || !context.Session.Metadata.IsTypeAssignable(type, "Engine.EmitterComponent"))
                    throw new McpException("invalid_arguments", "Choose a live emitter component for resource edits.");
                JsonObject result = await session.RequestComponentAsync(map, new JsonObject
                {
                    ["action"] = "setVariable", ["actorId"] = id, ["name"] = "__component:" + component,
                    ["value"] = changes!.DeepClone()
                }, token);
                checkSession();
                info = requireInfo(result, map, id, true);
            }
            return new
            {
                instanceId = id,
                components = info["schema"]!.AsObject().Where(entry => JsonScalar.Bool(entry.Value as JsonObject, "component"))
                    .OrderBy(entry => JsonScalar.Int32(entry.Value!["order"])).Select(entry => new
                    {
                        name = entry.Value!["componentName"], type = entry.Value["type"],
                        values = info["values"]![entry.Key], collection = entry.Value["collection"]
                    }).ToArray()
            };
        }

        int offset = JsonScalar.Int32(args["offset"], args.ContainsKey("offset") ? -1 : 0);
        int limit = JsonScalar.Int32(args["limit"], args.ContainsKey("limit") ? -1 : 32);
        if (edit && (op == "add" ? row != 0 : row == 0) || offset < 0 || limit is < 1 or > 64)
            throw new McpException("invalid_arguments", "Invalid row ID or page bounds.");
        LiveComponentList target = new(session, map, connection, id, component!, member!);
        KeyValuePair<string, JsonNode?> change = changes?.First() ?? default;
        JsonObject response = await target.RequestAsync(op, offset, limit, row, change.Key, change.Value, token);
        checkSession();
        requireSuccess(response, map, edit);
        if (!LiveComponentPage.TryRead(response, target, limit, out JsonObject page))
            throw failed(edit, "Invalid component list response.");
        return page;
    }

    private static JsonObject requireInfo(JsonObject result, string map, string actorId, bool edit)
    {
        requireSuccess(result, map, edit);
        if (result["info"] is not JsonObject info || JsonScalar.String(info["actorId"]) != actorId)
            throw new McpException("actor_missing", "The Actor is no longer available. Inspect the current instances before continuing.");
        if (info["schema"] is not JsonObject || info["values"] is not JsonObject)
            throw failed(edit, "Invalid live Actor information.");
        return info;
    }

    private static void requireSuccess(JsonObject result, string map, bool edit)
    {
        string? error = JsonScalar.String(result["error"]);
        if (error == "stale_context" || JsonScalar.String(result["context"]) is string context && context != map)
            throw new McpException("stale_session", "Inspect the current run and map in blueprint_debug_status.");
        if (error is "actor_missing" or "stale_item")
            throw new McpException(error, "The target no longer exists. Read the current Actor and component before continuing.");
        if (!JsonScalar.Bool(result, "success"))
            throw failed(edit, error ?? "Live component request failed.");
        if (JsonScalar.String(result["context"]) != map)
            throw failed(edit, "Missing live map context.");
    }

    private static McpException failed(bool edit, string message)
        => edit ? new McpException("live_edit_failed", message + " Check the current state before retrying.")
            : new McpException("live_read_failed", message);
}
