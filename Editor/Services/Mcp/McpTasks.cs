using Ludork.Composition;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services.Mcp;

internal sealed class McpTasks(EditorProjectSession session, ProjectOperationCoordinator coordinator, Action<string> output)
{
    internal static readonly string[] Operations = ["construct", "export", "play"];
    internal string SessionId { get; } = Guid.NewGuid().ToString("N");
    internal bool Busy => coordinator.IsPending || coordinator.State != ProjectRunState.Idle;
    internal string State => coordinator.State.ToString();
    private readonly Queue<string> log = new();
    private long first;
    private string? id;
    private string? operation;
    private ProjectRunResult? result;
    private string? pluginId;
    private JsonNode? pluginOutput;

    internal static IEnumerable<McpTool> Tools()
    {
        yield return new("project_start", "Start one operation on saved data. Construct is Debug for Source only. Play requires current build and export. Poll task_status and task_logs.",
            McpAccess.Run, McpSchema.Object(("operation", McpSchema.String("Operation", Operations), true)),
            (context, args, _) => Task.FromResult(context.Tasks.start(args["operation"]!.GetValue<string>())), ToolExecution.StartTask);
        yield return new("task_status", "Inspect the latest project task and runtime connection readiness. Only the latest task is retained.",
            McpAccess.Read, McpSchema.Object(("taskId", McpSchema.String("Expected task ID"), false)),
            (context, args, _) => Task.FromResult(context.Tasks.status(context.Options, args)), ToolExecution.Observe);
        yield return new("task_logs", "Read recent project console lines by cursor. Use nextCursor until caught up.",
            McpAccess.Read, McpSchema.Object(("taskId", McpSchema.String("Expected task ID"), false),
                ("cursor", McpSchema.Integer("Start cursor, default zero"), false),
                ("limit", McpSchema.Integer("Maximum lines, up to 500"), false)),
            (context, args, _) => Task.FromResult(context.Tasks.logs(context.Options, args)), ToolExecution.Observe);
        yield return new("task_cancel", "Cancel a pending Ludork task or stop its running game. Supply the current task ID.",
            McpAccess.Run, McpSchema.Object(("taskId", McpSchema.String("Task to cancel"), true)),
            async (context, args, _) => await context.Tasks.stopAsync(context.Options, args), ToolExecution.Observe);
    }

    internal object StartPlugin(string owner, string name, Func<CancellationToken, Task<JsonNode?>> run) =>
        start(name, owner, run);

    private object start(string action, string? owner = null, Func<CancellationToken, Task<JsonNode?>>? run = null)
    {
        if (Busy || id is not null && result is null)
            throw new McpException("busy", "Another operation is active.");
        if (session.MainViewModel.IsModified || session.ProjectSave.PendingInputPaths.Count != 0)
            throw new McpException("save_required", "Inspect project_changes and explicitly save all changes first.");
        if (action == "construct" && session.ProjectConfig.IsStandalone)
            throw new McpException("unsupported", "Standalone projects use a prebuilt runtime.");
        id = Guid.NewGuid().ToString("N");
        operation = action;
        pluginId = owner;
        pluginOutput = null;
        result = null;
        lock (log)
        {
            first = 0;
            log.Clear();
        }
        _ = runAsync(action, run);
        return currentStatus();
    }

    private async Task runAsync(string action, Func<CancellationToken, Task<JsonNode?>>? run)
    {
        try
        {
            if (run is null)
                result = await coordinator.ExecuteAsync(Enum.Parse<EditorProjectOperationKind>(action, true), exportAsync);
            else
            {
                bool completed = await coordinator.ExecuteExclusiveAsync(ProjectRunState.Preparing, async token =>
                {
                    JsonNode? value = await Task.Run(() => run(token), token);
                    token.ThrowIfCancellationRequested();
                    pluginOutput = value;
                });
                result = completed ? ProjectRunResult.Completed() : ProjectRunResult.CancelledResult();
            }
        }
        catch (OperationCanceledException)
        {
            result = ProjectRunResult.CancelledResult();
        }
        catch (Exception error)
        {
            result = ProjectRunResult.Failed(ProjectRunFailure.LaunchFailed, error.Message);
        }
        if (!string.IsNullOrWhiteSpace(result.Detail))
            WriteLine(result.Detail);
    }

    private async Task<ProjectRunResult> exportAsync(CancellationToken token)
    {
        ProjectExportResult export = await session.ProjectRunner.ExportState.ExportAsync(output, token, session.ExternalChanges);
        return export.Success ? ProjectRunResult.Completed() : export.Cancelled ? ProjectRunResult.CancelledResult()
            : ProjectRunResult.Failed(ProjectRunFailure.ExportFailed, export.Detail);
    }

    internal void WriteLine(string line)
    {
        lock (log)
        {
            if (log.Count >= 2000)
            {
                log.Dequeue();
                first++;
            }
            log.Enqueue(line.Length > 4096 ? line[..4096] : line);
        }
    }

    private void check(McpOptions options, JsonObject args)
    {
        if (pluginId is not null && !options.AllowedPlugins.Contains(pluginId))
            throw new McpException("permission_denied", "The current task belongs to an unauthorised plug-in.");
        if (args["taskId"] is JsonNode requested && requested.GetValue<string>() != id)
            throw new McpException("stale_task", "That task is no longer current.");
    }

    private object logs(McpOptions options, JsonObject args)
    {
        check(options, args);
        int cursor = Math.Max(0, args["cursor"]?.GetValue<int>() ?? 0);
        int limit = Math.Clamp(args["limit"]?.GetValue<int>() ?? 100, 1, 500);
        lock (log)
        {
            long start = Math.Clamp(cursor, first, first + log.Count);
            string[] lines = log.Skip((int)(start - first)).Take(limit).ToArray();
            return new { taskId = id, lines, nextCursor = start + lines.Length, truncated = cursor < first };
        }
    }

    private object status(McpOptions options, JsonObject args)
    {
        check(options, args);
        return currentStatus();
    }

    private object currentStatus()
    {
        var status = new
        {
            taskId = id, operation, state = State, connected = session.ProjectRunner.CanSendCommand,
            finished = result is not null, success = result?.Success, cancelled = result?.Cancelled,
            failure = result?.Failure.ToString(), detail = result?.Detail
        };
        if (pluginId is null)
            return status;
        JsonObject data = System.Text.Json.JsonSerializer.SerializeToNode(status, McpRegistry.Json)!.AsObject();
        data["output"] = pluginOutput?.DeepClone();
        return data;
    }

    private async Task<object> stopAsync(McpOptions options, JsonObject args)
    {
        check(options, args);
        if (id is null || result is not null || !coordinator.IsPending)
            throw new McpException("stale_task", "That operation has finished.");
        if (pluginId is null)
            await coordinator.StopAsync();
        else
            coordinator.Cancel();
        return status(options, args);
    }
}
