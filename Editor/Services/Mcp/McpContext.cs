using Ludork.Composition;
using Ludork.Plugin.Abstractions;
using Ludork.Views;
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services.Mcp;

internal sealed partial class McpContext(MainWindow window, McpOptions options)
{
    internal ToolsetRegistry<McpTool> Registry { get; init; } = McpRegistry.BuiltIn;
    internal McpOptions Options { get; } = options;
    internal EditorProjectSession Session { get; } = window.McpSession;
    internal PerformanceMonitorWindow? PerformanceWindow => window.PerformanceWindow;
    internal PerformanceMonitorWindow OpenPerformanceMonitor() => window.OpenPerformanceMonitor();
    internal McpTasks Tasks { get; } = window.McpTasks;
    internal IReadOnlyList<string> ImportRoots => Options.ImportRoots;
    internal ProjectDataStore Data => Session.GameData;
    internal IMapEditorHost CreateMapEditorHost() => window.createMapEditorHost(null);
    internal string Revision => $"{Tasks.SessionId}.{Data.Documents.Revision}.{Data.MapOrder.Revision}";
    internal string? ReviewedRevision { get; set; }
    internal string Relative(string path) => Path.GetRelativePath(Data.ProjectPath, path).Replace('\\', '/');

    internal void CheckOpen()
    {
        if (Data.IsDisposed || !window.IsVisible || window.IsClosingProject)
            throw new McpException("project_closed", "The project was closed. Reconnect to the editor.");
    }

    internal async Task CheckCurrentAsync(string revision, CancellationToken token)
    {
        CheckOpen();
        if (Session.ProjectSave.HasPendingInputErrors)
            throw new McpException("invalid_input", string.Join("\n", Session.ProjectSave.PendingInputErrors));
        if (revision != Revision || !await Task.Run(Session.ExternalChanges.IsCurrent, token) || revision != Revision)
            throw new McpException("revision_conflict", "Project files changed. Synchronize external changes in Ludork.");
        CheckOpen();
        token.ThrowIfCancellationRequested();
    }

    internal async Task<JsonObject> InvokeAsync(McpTool tool, JsonObject args, CancellationToken token)
    {
        CheckOpen();
        bool observe = tool.Execution == ToolExecution.Observe;
        bool exclusive = tool.Writes || tool.Execution == ToolExecution.Exclusive;
        bool start = tool.Execution == ToolExecution.StartTask;
        if (!observe && (Session.EditOperations.IsBusy || (start || exclusive)
            && (!Session.MainViewModel.CanEdit || Tasks.Busy || window.HasProjectDialog)))
            throw new McpException("busy", "Wait for the active operation or dialog to finish.");
        if (!observe && !Tasks.Busy)
        {
            Session.ProjectSave.FlushPendingChanges();
            Data.CompleteDocumentChanges();
        }
        if (tool.Writes && args["revision"]!.GetValue<string>() != Revision)
            throw new McpException("revision_conflict", "Project changed. Inspect the current working copy and retry.");
        if (exclusive && !Session.EditOperations.TryBegin())
            throw new McpException("busy", "An edit is already in progress.");
        Stopwatch stopwatch = Stopwatch.StartNew();
        try
        {
            if (tool.Writes || start)
            {
                await CheckCurrentAsync(Revision, token);
                if (!exclusive && (Tasks.Busy || !Session.MainViewModel.CanEdit || window.HasProjectDialog))
                    throw new McpException("busy", "Project is no longer available for running.");
            }
            token.ThrowIfCancellationRequested();
            object result = await tool.Execute(this, args, token);
            if (tool.Writes)
                Data.CompleteDocumentChanges();
            EditorLog.Info("Mcp", $"Tool '{tool.FullName}' succeeded in {stopwatch.ElapsedMilliseconds} ms (project={Data.ProjectPath}).");
            return new JsonObject
            {
                ["revision"] = Revision,
                ["data"] = JsonSerializer.SerializeToNode(result, McpRegistry.Json)
            };
        }
        catch (Exception error)
        {
            string code = error is McpException mcp ? mcp.Code : error.GetType().Name;
            EditorLog.Warning("Mcp", $"Tool '{tool.FullName}' failed after {stopwatch.ElapsedMilliseconds} ms ({code}): {error.Message}");
            throw;
        }
        finally
        {
            if (exclusive)
                Session.EditOperations.Complete();
        }
    }
}
