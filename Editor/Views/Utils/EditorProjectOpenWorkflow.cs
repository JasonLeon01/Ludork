using Avalonia.Controls;
using Avalonia.Threading;
using Ludork.Models;
using Ludork.Services;
using Ludork.Services.Mcp;
using Ludork.Services.Plugins;
using System;
using System.IO;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Views.Utils;

internal static class EditorProjectOpenWorkflow
{
    public static async Task<ProjectDataStore?> LoadAsync(Window owner, string projectPath,
        PluginWorkspace? plugins, CancellationToken token, McpOptions? automation = null)
    {
        ProjectConfigService config = new(projectPath);
        EditorOperationProgressWindow dialog = new(LocaleService.Get("OPEN_PROJECT"));
        EditorOperationProgressReporter progress = new();
        DispatcherTimer timer = new() { Interval = TimeSpan.FromMilliseconds(100) };
        timer.Tick += (_, _) => dialog.Update(progress.Current);
        dialog.Update(progress.Current);
        _ = dialog.ShowDialog(owner);
        timer.Start();
        try
        {
            if (await config.FlushSaveAsync() is string configError)
                throw new IOException(configError);
            if (plugins is not null)
                await plugins.InitializeProjectAsync(projectPath, token, progress);
            token.ThrowIfCancellationRequested();
            if (config.IsStandalone)
                return await loadDataAsync(projectPath, progress, token);
            using ProjectRunnerService runner = new(projectPath);
            ProjectOpenPreparation preparation = await runner.NativeBuildState.HasGeneratedFilesAsync(token)
                ? await runner.ExportState.GetOpenPreparationAsync(token)
                : ProjectOpenPreparation.ConstructAndExport;
            if (preparation != ProjectOpenPreparation.None && automation is not null && !automation.Allows(McpAccess.Run))
                throw new McpException("preparation_required", "Open this project in Ludork first or grant run permission to prepare generated files.");
            if (preparation != ProjectOpenPreparation.None
                && !await prepareAsync(dialog, runner, projectPath, progress, preparation, token, automation is not null))
                return null;
            ProjectDataStore data = await loadDataAsync(projectPath, progress, token);
            if (preparation != ProjectOpenPreparation.None || !data.HasBlueprintSchemaLoadErrors)
                return data;
            string details = string.Join(Environment.NewLine, data.InvalidLoadDetails);
            data.Dispose();
            if (automation is not null)
                throw new McpException("rebuild_required", details);
            bool rebuild = await ConfirmationDialog.ShowAsync(dialog,
                LocaleService.Get("PROJECT_OPEN_REBUILD_TITLE"),
                LocaleService.Get("PROJECT_OPEN_REBUILD_CONFIRM"), token, details);
            if (!rebuild)
                return null;
            if (!await prepareAsync(dialog, runner, projectPath, progress, ProjectOpenPreparation.ConstructAndExport, token))
                return null;
            return await loadDataAsync(projectPath, progress, token);
        }
        finally
        {
            timer.Stop();
            dialog.Finish();
        }
    }

    private static async Task<ProjectDataStore> loadDataAsync(string projectPath,
        IProgress<EditorOperationProgress> progress, CancellationToken token)
    {
        progress.Report(new("EDIT_OPERATION_VALIDATING"));
        ProjectDataStore data = await Task.Run(() =>
        {
            ProjectDataStore loaded = new(projectPath, loadCancellationToken: token,
                loadProgress: path => progress.Report(new("EDIT_OPERATION_VALIDATING",
                    Path.GetRelativePath(projectPath, path))));
            try
            {
                loaded.BlueprintNodeSearch = new BlueprintNodeSearchService(loaded, token);
                return loaded;
            }
            catch
            {
                loaded.Dispose();
                throw;
            }
        }, token);
        if (token.IsCancellationRequested)
        {
            data.Dispose();
            token.ThrowIfCancellationRequested();
        }
        return data;
    }

    private static async Task<bool> prepareAsync(Window owner, ProjectRunnerService runner, string projectPath,
        IProgress<EditorOperationProgress> progress, ProjectOpenPreparation preparation, CancellationToken token,
        bool automated = false)
    {
        bool construct = preparation == ProjectOpenPreparation.ConstructAndExport;
        if (construct && OperatingSystem.IsWindows())
        {
            string? compiler = ProjectConfigService.ReadCompilerPath(projectPath);
            await WindowsCompilerService.ValidateAsync(compiler, token);
            WindowsCompilerStatus status = await WindowsCompilerService.StatusAsync(projectPath, compiler, token);
            if (status.NeedsCleanup)
            {
                if (automated)
                    throw new McpException("compiler_change_required", "Confirm compiler changes in Ludork first.");
                if (!await ProjectCompilerDialog.ConfirmChangeAsync(owner, status.CurrentCompiler, compiler, token))
                    return false;
                await WindowsCompilerService.SwitchAsync(projectPath, compiler, compiler);
            }
        }
        using ConsoleLogSession log = new();
        string? logError = log.Start(projectPath);
        if (logError is not null)
            throw new IOException(logError);
        string stage = construct ? "CONSTRUCT" : "EXPORT";
        void writeOutput(string line)
        {
            log.WriteLine(line);
            progress.Report(new(stage, line.Length > 240 ? line[..240] : line));
        }
        void onOutput(object? sender, string line) => writeOutput(line);
        runner.OutputReceived += onOutput;
        try
        {
            if (construct)
            {
                progress.Report(new(stage));
                ProjectRunResult build = await runner.BuildAsync(token);
                token.ThrowIfCancellationRequested();
                if (!build.Success)
                    throw preparationError(projectPath, "BUILD_FAILED_TITLE", build.Detail);
                stage = "EXPORT";
            }
            progress.Report(new(stage));
            ProjectExportResult export = await runner.ExportState.ExportAsync(writeOutput, token);
            token.ThrowIfCancellationRequested();
            if (export.AssetCompilationError)
            {
                writeOutput(export.Detail);
                if (!automated)
                    await AlertDialog.ShowAsync(owner, LocaleService.Get("EXPORT_FAILED_TITLE"), export.Detail);
                return true;
            }
            if (!export.Success)
                throw preparationError(projectPath, "EXPORT_FAILED_TITLE", export.Detail);
        }
        finally
        {
            runner.OutputReceived -= onOutput;
        }
        return true;
    }

    private static InvalidOperationException preparationError(string projectPath, string title, string detail) =>
        new(LocaleService.Get(title) + Environment.NewLine + detail + Environment.NewLine
            + string.Format(LocaleService.Get("PROJECT_OPEN_PREPARATION_LOG"), EditorPaths.GetProjectLogFilePath(projectPath)));
}
