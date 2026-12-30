using Ludork.Composition;
using Avalonia.Controls;
using Avalonia;
using Ludork.Services;
using Ludork.Views.Utils;
using System.Diagnostics;
using System.IO;
using System.Threading.Tasks;

namespace Ludork.Views.Coordination;

internal sealed class ProjectPackCoordinator(Window owner, EditorProjectSession session, ProjectOperationCoordinator operations,
    ProjectCompilerCoordinator compiler)
{
    private PackSelectionDialog? packSelectionDialog;
    private PackLogDialog? packLogDialog;

    public async Task ShowAsync()
    {
        if (!session.MainViewModel.CanEdit)
            return;
        if (packLogDialog is not null)
        {
            packLogDialog.Activate();
            return;
        }
        if (packSelectionDialog is not null)
        {
            packSelectionDialog.Activate();
            return;
        }
        if (!Directory.Exists(session.ProjectPath))
        {
            await AlertDialog.ShowAsync(owner, LocaleService.Get("PACK_TITLE"), LocaleService.Get("PACK_NO_PROJECT"));
            return;
        }
        string projectFilePath = Path.Combine(session.ProjectPath, "Main.proj");
        if (!File.Exists(projectFilePath))
        {
            await AlertDialog.ShowAsync(owner, LocaleService.Get("PACK_TITLE"), LocaleService.Get("PACK_ENTRY_MISSING"));
            return;
        }
        bool offersServer = session.ProjectConfig.IncludeServer;
        Task<bool> saveClientAsync() => EditorSaveWorkflow.TrySaveAsync(owner, session.ProjectSave,
            beforeNativeBuild: !session.ProjectConfig.IsStandalone);
        if (!offersServer && !await saveClientAsync())
            return;
        PackSelectionDialog selectionDialog = new(session.ProjectConfig, session.ProjectPath, compiler.ApplyAsync);
        packSelectionDialog = selectionDialog;
        ProjectPackOptions? options = await selectionDialog.ShowDialog<ProjectPackOptions?>(owner);
        packSelectionDialog = null;
        if (options is null)
            return;
        bool packsServer = options.Kind == ProjectPackKind.Server;
        if (offersServer && !packsServer && !await saveClientAsync())
            return;
        if (!ProjectPackService.IsPackToolAvailable(options))
        {
            await AlertDialog.ShowAsync(owner, LocaleService.Get("PACK_TITLE"), LocaleService.Get("PACK_TOOL_MISSING"));
            return;
        }

        Task? closed = null;
        await operations.PackAsync(async token =>
        {
            if (!packsServer && options.Kind != ProjectPackKind.XcodeProject
                && options.Platform != ProjectPackPlatform.Linux && !await compiler.EnsureAsync(token))
                return;
            await using System.IAsyncDisposable? suspension = !packsServer && System.OperatingSystem.IsWindows()
                ? await session.PreviewService.Runtime.SuspendAsync() : null;
            using ConsoleLogSession packLog = new();
            string? logError = packLog.Start(session.ProjectPath, "Pack");
            if (logError is not null)
                EditorLog.Warning("Pack", $"Failed to open Pack.log for {session.ProjectPath}: {logError}");
            Stopwatch stopwatch = Stopwatch.StartNew();
            EditorLog.Info("Pack", $"Starting pack for {session.ProjectPath} (kind={options.Kind}, platform={options.Platform}, version={options.Version}, dev={options.Dev}).");
            PackLogDialog logDialog = new();
            ProjectPackService packService = new(session.ProjectPath, session.ProjectRunner.ExportState,
                (writeOutput, exportToken) => EditorExportWorkflow.ExportAsync(
                    logDialog, session.ProjectSave, session.ProjectRunner.ExportState, writeOutput, exportToken,
                    options.Kind == ProjectPackKind.XcodeProject));
            packLogDialog = logDialog;
            packService.OutputReceived += (_, text) =>
            {
                logDialog.AppendLog(text);
                packLog.Write(text);
            };
            closed = logDialog.ShowDialog(owner);
            ProjectPackResult result = await packService.PackAsync(options, token);
            if (result.Success)
                EditorLog.Info("Pack", $"Pack succeeded for {session.ProjectPath} ({options.Kind}/{options.Platform}) in {stopwatch.ElapsedMilliseconds} ms.");
            else if (result.Failure == ProjectPackFailure.Cancelled)
                EditorLog.Info("Pack", $"Pack cancelled for {session.ProjectPath} ({options.Kind}/{options.Platform}) after {stopwatch.ElapsedMilliseconds} ms.");
            else
                EditorLog.Error("Pack", $"Pack failed for {session.ProjectPath} ({options.Kind}/{options.Platform}) after {stopwatch.ElapsedMilliseconds} ms ({result.Failure}): {result.Detail}");
            logDialog.Finish(result);
            if (!token.IsCancellationRequested && result.Failure != ProjectPackFailure.Cancelled)
                (Application.Current as App)?.Notifications?.ShowCompleted(
                    owner, logDialog, session.ProjectPath, "PACK_TITLE", result.Success);
        });
        if (closed is not null)
            await closed;
        packLogDialog = null;
    }

}
