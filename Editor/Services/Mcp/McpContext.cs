using Ludork.Composition;
using Ludork.Views;
using System;
using System.Collections.Generic;
using System.IO;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services.Mcp;

internal sealed partial class McpContext(MainWindow window, McpOptions options)
{
    internal McpOptions Options { get; } = options;
    internal EditorProjectSession Session { get; } = window.McpSession;
    internal McpTasks Tasks { get; } = window.McpTasks;
    internal IReadOnlyList<string> ImportRoots => Options.ImportRoots;
    internal ProjectDataStore Data => Session.GameData;
    internal string Revision => $"{Tasks.SessionId}.{Data.Documents.Revision}.{Data.MapOrder.Revision}";
    internal string? ReviewedRevision { get; set; }
    internal string Relative(string path) => Path.GetRelativePath(Data.ProjectPath, path).Replace('\\', '/');

    internal async Task<JsonObject> InvokeAsync(McpTool tool, JsonObject args, CancellationToken token)
    {
        if (Data.IsDisposed || !window.IsVisible || window.IsClosingProject)
            throw new McpException("project_closed", "The project was closed. Reconnect to the editor.");
        bool observe = tool.Name is "project_status" or "task_status" or "task_logs" or "task_cancel";
        bool exclusive = tool.Writes || tool.Name is "project_validate" or "resource_validate";
        if (!observe && (Session.EditOperations.IsBusy || (tool.Name == "project_start" || exclusive)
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
        try
        {
            if (tool.Writes || tool.Name == "project_start")
            {
                if (Session.ProjectSave.HasPendingInputErrors)
                    throw new McpException("invalid_input", string.Join("\n", Session.ProjectSave.PendingInputErrors));
                string before = Revision;
                if (!await Task.Run(Session.ExternalChanges.IsCurrent, token) || before != Revision)
                    throw new McpException("revision_conflict", "Project files changed. Synchronize external changes in Ludork.");
                if (!exclusive && (Tasks.Busy || !Session.MainViewModel.CanEdit || window.HasProjectDialog))
                    throw new McpException("busy", "Project is no longer available for running.");
            }
            token.ThrowIfCancellationRequested();
            object result = await tool.Execute(this, args, token);
            if (tool.Writes)
                Data.CompleteDocumentChanges();
            return new JsonObject
            {
                ["revision"] = Revision,
                ["data"] = JsonSerializer.SerializeToNode(result, McpRegistry.Json)
            };
        }
        finally
        {
            if (exclusive)
                Session.EditOperations.Complete();
        }
    }
}
