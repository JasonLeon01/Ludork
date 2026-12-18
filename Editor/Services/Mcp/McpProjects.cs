using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;
using System.Threading.Tasks;

namespace Ludork.Services.Mcp;

internal static class McpProjects
{
    internal static IEnumerable<McpTool> Tools()
    {
        yield return new("project_status", "Inspect project type, unsaved state, last successful build and export records, and editor operation.",
            McpAccess.Read, McpSchema.Object(), (context, _, _) =>
            {
                ProjectRunnerService runner = context.Session.ProjectRunner;
                bool standalone = context.Session.ProjectConfig.IsStandalone;
                return Task.FromResult<object>(new
                {
                    version = EditorVersionService.FullVersion, project = context.Options.Project,
                    gameVersion = context.Session.ProjectConfig.Version, standalone, permissions = context.Options.Allow.Prepend("read"),
                    modified = context.Session.MainViewModel.IsModified, state = context.Tasks.State,
                    canEdit = context.Session.MainViewModel.CanEdit && context.Options.Allows(McpAccess.Edit),
                    hasBuild = standalone ? (bool?)null : runner.NativeBuildState.HasSuccessfulBuild,
                    hasExport = runner.ExportState.HasSuccessfulExport, connected = runner.CanSendCommand,
                    invalidFiles = context.Data.InvalidLoadDetails
                });
            }, ToolExecution.Observe);
        yield return new("project_changes", "Review ALL pending edits including human changes and moves. Use this revision to explicitly save all files.",
            McpAccess.Read, McpSchema.Object(), (context, _, _) =>
            {
                context.ReviewedRevision = context.Revision;
                return Task.FromResult<object>(new
                {
                    documents = context.Data.Documents.ModifiedDocuments.Select(document => new
                    {
                        document.Section, document.Key, path = context.Relative(document.Path),
                        savedPath = context.Relative(document.SavedPath), document.IsDeleted,
                        created = document.SavedState.InternalData is null, document.CanUndo, document.CanRedo
                    }).ToArray(),
                    mapOrder = context.Data.MapOrder.GetModifiedPaths().Select(context.Relative).ToArray(),
                    pending = context.Session.ProjectSave.PendingInputPaths,
                    errors = context.Session.ProjectSave.PendingInputErrors
                });
            });
        yield return new("project_validate", "Validate the working project without saving it. Run Export separately for compiler and plug-in checks.",
            McpAccess.Read, McpSchema.Object(), async (context, _, _) =>
            {
                ProjectSaveService service = context.Session.ProjectSave;
                ProjectSaveAttempt result = await service.ValidateProjectAsync();
                string[] issues = errors(result).Concat(service.PendingInputErrors).ToArray();
                return new { valid = result.Success && issues.Length == 0, issues, uiRegistryReady = service.UiControlRegistry.IsReady };
            }, ToolExecution.Exclusive);
        yield return new("project_save", "Save all modified files including human edits. Requires the revision from project_changes on this connection.",
            McpAccess.Edit, McpSchema.Object(), async (context, _, _) =>
            {
                if (context.ReviewedRevision != context.Revision)
                    throw new McpException("review_required", "Call ludork_project_changes to review the full save scope first.");
                context.ReviewedRevision = null;
                IEnumerable<string> paths = context.Data.Documents.ModifiedDocuments.SelectMany(document =>
                    context.Data.Documents.GetPaths(document).Append(document.SavedPath))
                    .Concat(context.Data.MapOrder.GetModifiedPaths());
                foreach (string path in paths.Distinct(ProjectDiskSnapshot.PathComparer))
                    if (!EditorPathSandbox.TryResolve(context.Data.ProjectPath, path, out _, allowMissing: true))
                        throw new McpException("invalid_path", "A pending save path is inaccessible or linked.");
                ProjectSaveAttempt result = await context.Session.ProjectSave.TrySaveAsync(false);
                if (!result.Success)
                    throw new McpException("save_failed", string.Join("\n", errors(result)));
                return new { saved = true, detail = result.Result.Details };
            });
        yield return new("history", "Undo or redo an edit in a named document. GameVariables share one history. AssetPaths uses its history key from project_changes.",
            McpAccess.Edit, McpSchema.Object(("section", McpSchema.String("Section", [.. McpAuthoring.Sections, "AssetPaths"]), true),
                ("key", McpSchema.String("Resource key"), true), ("action", McpSchema.String("Direction", "undo", "redo"), true)),
            async (context, args, _) =>
            {
                string section = args["section"]!.GetValue<string>();
                string key = section == "GameVariables" ? section : args["key"]!.GetValue<string>();
                if (context.Data.Documents.Find(section, key) is null)
                    throw new McpException("not_found", "Unknown document.");
                HistoryResult result = args["action"]!.GetValue<string>() == "undo"
                    ? await context.Data.UndoAsync(section, key) : await context.Data.RedoAsync(section, key);
                if (!result.Success)
                    throw new McpException("history_blocked", result.Message ?? result.Status.ToString());
                return new { result.Changes, action = args["action"] };
            });
    }

    private static IEnumerable<string> errors(ProjectSaveAttempt result)
    {
        if (!result.Success && !string.IsNullOrWhiteSpace(result.Result.Details))
            yield return result.Result.Details;
        foreach (BlueprintValidationResult item in result.ValidationResults.Where(item => !item.IsValid))
            foreach (string message in item.Errors)
                yield return item.BlueprintKey + ": " + message;
    }
}
