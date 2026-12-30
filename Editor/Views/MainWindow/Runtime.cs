using Avalonia.Controls;
using Avalonia;
using Avalonia.Controls.Primitives;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Threading;
using Avalonia.VisualTree;
using AvaloniaEdit.Document;
using Ludork.Controls;
using Ludork.Models;
using Ludork.Plugin.Abstractions;
using Ludork.Services;
using Ludork.Services.BlueprintAssistant;
using Ludork.Services.Plugins;
using Ludork.ViewModels;
using Ludork.Views.Utils;
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Views;

public partial class MainWindow
{
    private void refreshMapPanelState()
    {
        string? layerName = viewModel?.MapWorkspace.SelectedLayerTab is { IsOverview: false } layer ? layer.Name : null;
        EditorPanel.setSelectedLayer(layerName);
        EditorPanel.setSelectedLayerEditable(viewModel?.MapWorkspace.IsSelectedLayerEditable == true);
        ActorInfoPanel.setLayerEditable(viewModel?.MapWorkspace.IsSelectedLayerEditable == true);
        if (tileSelect is not null)
        {
            tileSelect.IsLayerSelected = EditorPanel.EditMode == MapEditMode.Tile && layerName is not null;
        }
        syncTileSelection();
    }

    private void onTileSelectPropertyChanged(object? sender, PropertyChangedEventArgs args)
    {
        if (args.PropertyName is nameof(TileSelectViewModel.SelectedTiles) or nameof(TileSelectViewModel.SelectedAutoTile))
            syncTileSelection();
    }

    private void syncTileSelection()
    {
        EditorPanel.setTileSelection(tileSelect?.SelectedTiles, tileSelect?.SelectedAutoTile?.Key);
    }

    private void onTileSelectionPicked(object? sender, TileSelectionChangedEventArgs args)
    {
        if (tileSelect is null)
            return;
        if (!string.IsNullOrWhiteSpace(args.AutoTileKey))
        {
            tileSelect.SelectedAutoTile = tileSelect.AutoTiles.FirstOrDefault(item => item.Key == args.AutoTileKey);
            return;
        }
        if (args.Tiles is { } tiles)
        {
            tileSelect.setCurrentTilesetKey(tiles.TilesetKey);
            tileSelect.setTiles(tiles.OriginTileNumber, tiles.Width, tiles.Height);
            return;
        }
        tileSelect.ClearSelection();
    }

    private void onTileModeClick(object? sender, RoutedEventArgs args) => selectPreviewMode(MapEditMode.Tile);


    private void onActorModeClick(object? sender, RoutedEventArgs args) => selectPreviewMode(MapEditMode.Actor);

    private async void onPlayClick(object? sender, RoutedEventArgs args)
    {
        if (projectOperations is null || projectOperations.State is ProjectRunState.Building or ProjectRunState.Exporting or ProjectRunState.Packing)
            return;
        if (projectOperations.IsPending || projectRunner?.State is ProjectRunState.Preparing or ProjectRunState.Running)
        {
            GamePanel.SetInputEnabled(false);
            await projectOperations.StopAsync();
            return;
        }
        await projectOperations.ExecuteAsync(EditorProjectOperationKind.Play);
    }

    private async void onConstructClick(object? sender, RoutedEventArgs args)
    {
        if (projectOperations is not null)
            await projectOperations.ExecuteAsync(EditorProjectOperationKind.Construct);
    }

    private async void onChangeCompilerClick(object? sender, RoutedEventArgs args)
    {
        if (projectCompiler is null || projectSession is null)
            return;
        try
        {
            await ProjectCompilerDialog.ShowAsync(this, ProjectPath, projectSession.ProjectConfig.CompilerPath,
                projectCompiler.ApplyAsync);
        }
        catch (Exception exception) when (exception is IOException or InvalidDataException or ArgumentException
            or UnauthorizedAccessException or System.Text.Json.JsonException)
        {
            await AlertDialog.ShowAsync(this, LocaleService.Get("COMPILER_CHANGE"), exception.Message);
        }
    }

    private async void onExportClick(object? sender, RoutedEventArgs args)
    {
        if (projectOperations is not null)
            await projectOperations.ExecuteAsync(EditorProjectOperationKind.Export);
    }

    bool IProjectOperationInteraction.IsClosing => closingPrompt || closeConfirmed;
    bool IProjectOperationInteraction.IndividualWindow => viewModel?.IndividualWindow == true;
    void IProjectOperationInteraction.PrepareRun(bool liveDebug) => prepareLiveDebug(liveDebug);
    void IProjectOperationInteraction.RestoreViewport() => restoreEditorViewport();
    Task<nint> IProjectOperationInteraction.PrepareViewportAsync(ProjectWindowMode mode) => prepareGameViewportAsync(mode);

    Task<bool> IProjectOperationInteraction.SaveAsync(bool needsBuild) =>
        EditorSaveWorkflow.TrySaveAsync(this, viewModel!.ProjectSave, beforeNativeBuild: needsBuild);

    Task<bool> IProjectOperationInteraction.PrepareCompilerAsync(CancellationToken token) =>
        projectCompiler!.EnsureAsync(token);

    Task<IAsyncDisposable> IProjectOperationInteraction.SuspendNativeRuntimeAsync() =>
        projectSession!.PreviewService.Runtime.SuspendAsync();

    Task<bool> IProjectOperationInteraction.ConfirmRebuildAsync(CancellationToken token) =>
        ConfirmationDialog.ShowAsync(this, LocaleService.Get("RUN_REBUILD_TITLE"), LocaleService.Get("RUN_REBUILD_CONFIRM"), token);

    Task<bool> IProjectOperationInteraction.ConfirmReexportAsync(CancellationToken token) =>
        ConfirmationDialog.ShowAsync(this, LocaleService.Get("RUN_REEXPORT_TITLE"), LocaleService.Get("RUN_REEXPORT_CONFIRM"), token);

    Task<ProjectRunResult> IProjectOperationInteraction.ExportAsync(CancellationToken token) =>
        exportProjectAsync(appendConsoleLine, token);

    void IProjectOperationInteraction.BeginOutput()
    {
        resetConsoleOutput();
        performanceMonitorWindow?.ClearLocalData();
        string? error = consoleLogSession.Start(ProjectPath);
        if (error is not null)
            appendConsoleLine("[Console] Failed to create the log file: " + error);
    }

    void IProjectOperationInteraction.EndOutput()
    {
        string? error = consoleLogSession.Stop();
        if (error is not null)
            appendConsoleLine("[Console] Failed to close the log file: " + error);
    }

    void IProjectOperationInteraction.NotifyOperationCompleted(EditorProjectOperationKind operation, ProjectRunResult result)
    {
        if (closingPrompt || closeConfirmed)
            return;
        (Application.Current as App)?.Notifications?.ShowCompleted(this, this, ProjectPath,
            operation == EditorProjectOperationKind.Construct ? "CONSTRUCT" : "EXPORT", result.Success,
            () => BottomTabs.SelectedItem = ConsoleTab);
    }

    Task IProjectOperationInteraction.ShowFailureAsync(ProjectRunResult result, bool building)
    {
        string title = result.Failure == ProjectRunFailure.ExportFailed ? "EXPORT_FAILED_TITLE"
            : building ? "BUILD_FAILED_TITLE" : "RUN_FAILED_TITLE";
        return AlertDialog.ShowAsync(this, LocaleService.Get(title), getProjectRunFailureMessage(result));
    }

    private async void onProjectOperationStateChanged(object? sender, ProjectRunState state)
    {
        bool returnedFromRun = setProjectRunState(state);
        if (!returnedFromRun || viewModel is null)
            return;
        GameConfigService gameConfig = viewModel.GameConfig;
        await gameConfig.ReloadAsync();
        if (!closingPrompt && !closeConfirmed && ReferenceEquals(viewModel?.GameConfig, gameConfig)
            && gameConfig.LoadError is string loadError)
            appendConsoleLine(LocaleService.Get("GAME_CONFIG_LOAD_FAILED") + Environment.NewLine + loadError);
    }

    private async Task<ProjectRunResult> exportProjectAsync(Action<string> writeOutput, CancellationToken cancellationToken)
    {
        ProjectExportResult result = await EditorExportWorkflow.ExportAsync(
            this, viewModel!.ProjectSave, projectRunner!.ExportState, writeOutput, cancellationToken);
        return result.Success ? ProjectRunResult.Completed()
            : result.Cancelled ? ProjectRunResult.CancelledResult()
            : ProjectRunResult.Failed(ProjectRunFailure.ExportFailed, result.Detail);
    }

    private void onExportStateChanged(object? sender, EventArgs args)
    {
        Dispatcher.UIThread.Post(updateRunButtons);
    }

    private void onNativeBuildStateChanged(object? sender, EventArgs args)
    {
        Dispatcher.UIThread.Post(updateRunButtons);
    }

    private void onMainWindowActivated(object? sender, EventArgs args)
    {
        projectRunner?.ExportState.RefreshAvailability();
        if (viewModel?.ProjectConfig.IsStandalone == false && projectRunner is not null)
            projectRunner.NativeBuildState.RefreshAvailability();
    }

    private void onProjectOutputReceived(object? sender, string line)
    {
        appendConsoleLine(line);
    }

    private void onPerformanceSampleReceived(object? sender, PerformanceSample sample)
    {
        performanceMonitorWindow?.AddLocalSample(sample);
    }

    private void onProjectRunStateChanged(object? sender, ProjectRunState state)
    {
        if (sender is not ProjectRunnerService runner)
            return;
        long generation = runner.RunGeneration;
        Dispatcher.UIThread.Post(() =>
        {
            if (!ReferenceEquals(projectRunner, runner) || generation != runner.RunGeneration)
                return;
            if (state == ProjectRunState.Running)
                projectRunReachedRunning = true;
            if (state == runner.State)
                projectOperations?.ObserveRunnerState(state);
        });
    }

    private void onCommandAvailabilityChanged(object? sender, bool available)
    {
        if (sender is not ProjectRunnerService runner)
            return;
        long generation = runner.RunGeneration;
        long connection = runner.ConnectionGeneration;
        Dispatcher.UIThread.Post(() =>
        {
            if (!ReferenceEquals(projectRunner, runner)
                || runner.RunGeneration != generation
                || runner.ConnectionGeneration != connection)
                return;
            GamePanel.ResetTextInput();
            liveDebug?.SetConnection(available);
            updateConsoleInputState();
            GamePanel.SetInputEnabled(
                available
                && projectRunner?.State == ProjectRunState.Running
                && activeWindowMode == ProjectWindowMode.Embedded);
            if (!available || projectRunner is null)
                return;
            bool enabled = performanceMonitorWindow?.IsLocal == true;
            if (enabled)
                performanceMonitorWindow?.ClearLocalData();
            _ = projectRunner.SetPerformanceMonitoringAsync(enabled, projectRunner.RunGeneration);
        });
    }

    private void onOpenPerformanceMonitor(object? sender, EventArgs args) => OpenPerformanceMonitor();

    private void onTriggerTestCrash(object? sender, EventArgs args)
    {
        throw new InvalidOperationException("Test crash triggered from Ludork MainWindow.");
    }

    internal PerformanceMonitorWindow? PerformanceWindow => performanceMonitorWindow;

    internal PerformanceMonitorWindow OpenPerformanceMonitor()
    {
        if (performanceMonitorWindow is not null)
        {
            performanceMonitorWindow.Show();
            performanceMonitorWindow.Activate();
            return performanceMonitorWindow;
        }
        PerformanceMonitorWindow window = new(projectSession!.ProjectConfig, projectSession.ProjectRunner,
            projectSession.GameData.Configs.GameDisplayName ?? Path.GetFileName(ProjectPath));
        performanceMonitorWindow = window;
        window.Closed += onPerformanceMonitorClosed;
        window.Show(this);
        if (projectRunner?.CanSendCommand == true)
            _ = projectRunner.SetPerformanceMonitoringAsync(true, projectRunner.RunGeneration);
        return window;
    }

    private void onPerformanceMonitorClosed(object? sender, EventArgs args)
    {
        if (sender is PerformanceMonitorWindow window)
            window.Closed -= onPerformanceMonitorClosed;
        performanceMonitorWindow = null;
        if (projectRunner?.CanSendCommand == true)
            _ = projectRunner.SetPerformanceMonitoringAsync(false, projectRunner.RunGeneration);
    }

    private void onRuntimeTextInputReceived(object? sender, RuntimeTextInputMessage message)
    {
        Dispatcher.UIThread.Post(() =>
        {
            if (sender is ProjectRunnerService runner
                && ReferenceEquals(projectRunner, runner)
                && runner.State == ProjectRunState.Running
                && activeWindowMode == ProjectWindowMode.Embedded
                && runner.IsCurrentConnection(message.RunGeneration, message.ConnectionGeneration))
            {
                GamePanel.ApplyTextInput(message);
            }
        });
    }

    private void onGameInputBatchReady(object? sender, GameInputBatchEventArgs args)
    {
        if (projectRunner?.State != ProjectRunState.Running
            || !projectRunner.CanSendCommand
            || activeWindowMode != ProjectWindowMode.Embedded)
        {
            return;
        }
        gameInputSendTail = sendGameInputBatchAsync(
            gameInputSendTail, args.Events, projectRunner,
            projectRunner.RunGeneration, projectRunner.ConnectionGeneration);
    }

    private async Task sendGameInputBatchAsync(
        Task previousBatch,
        IReadOnlyList<RuntimeInputEvent> events,
        ProjectRunnerService runner,
        long generation,
        long connection)
    {
        await previousBatch;
        if (!ReferenceEquals(projectRunner, runner)
            || runner.State != ProjectRunState.Running
            || !runner.IsCurrentConnection(generation, connection)
            || activeWindowMode != ProjectWindowMode.Embedded)
        {
            return;
        }
        await runner.SendInputBatchAsync(events, generation, connection);
    }

    private void onConsoleSearchKeyDown(object? sender, KeyEventArgs args)
    {
        if (BottomTabs.SelectedItem != ConsoleTab || args.Key != Key.F || args.KeyModifiers != EditorShortcuts.PrimaryModifier)
            return;
        openConsoleSearch();
        args.Handled = true;
    }

    private void openConsoleSearch()
    {
        ConsoleOutput.SearchPanel.Open();
        Dispatcher.UIThread.Post(ConsoleOutput.SearchPanel.Reactivate, DispatcherPriority.Input);
    }

    private async void onConsoleSendClick(object? sender, RoutedEventArgs args)
    {
        await sendConsoleCommandAsync();
    }

    private async void onConsoleInputKeyDown(object? sender, KeyEventArgs args)
    {
        if (args.Key == Key.Enter)
        {
            args.Handled = true;
            await sendConsoleCommandAsync();
        }
        else if (args.Key == Key.Up)
        {
            args.Handled = navigateConsoleHistory(-1);
        }
        else if (args.Key == Key.Down)
        {
            args.Handled = navigateConsoleHistory(1);
        }
    }

    private void onConsoleInputTextChanged()
    {
        if (!settingConsoleHistoryText && consoleHistoryIndex != consoleHistory.Count)
        {
            consoleHistoryIndex = consoleHistory.Count;
            consoleDraft = ConsoleInput.Text ?? string.Empty;
        }
        updateConsoleInputState();
    }

    private async Task sendConsoleCommandAsync()
    {
        if (projectRunner is null || consoleSendPending || projectSession?.BlueprintDebug.BlocksMap == true)
            return;
        string command = ConsoleInput.Text?.Trim() ?? string.Empty;
        if (command.Length == 0)
            return;

        consoleSendPending = true;
        updateConsoleInputState();
        bool sent = await projectRunner.SendCommandAsync(command);
        consoleSendPending = false;
        if (!sent)
        {
            appendConsoleLine(LocaleService.Get("CONSOLE_SEND_FAILED"));
            updateConsoleInputState();
            return;
        }

        appendConsoleLine(">>> " + command);
        consoleHistory.Add(command);
        consoleHistoryIndex = consoleHistory.Count;
        consoleDraft = string.Empty;
        setConsoleInputText(string.Empty);
    }

    private bool navigateConsoleHistory(int direction)
    {
        if (consoleHistory.Count == 0)
            return false;
        if (direction < 0)
        {
            if (consoleHistoryIndex == consoleHistory.Count)
                consoleDraft = ConsoleInput.Text ?? string.Empty;
            if (consoleHistoryIndex > 0)
                consoleHistoryIndex--;
        }
        else
        {
            if (consoleHistoryIndex >= consoleHistory.Count)
                return false;
            consoleHistoryIndex++;
        }

        string text = consoleHistoryIndex < consoleHistory.Count
            ? consoleHistory[consoleHistoryIndex]
            : consoleDraft;
        setConsoleInputText(text);
        return true;
    }

    private void setConsoleInputText(string text)
    {
        settingConsoleHistoryText = true;
        ConsoleInput.Text = text;
        ConsoleInput.CaretIndex = text.Length;
        settingConsoleHistoryText = false;
        updateConsoleInputState();
    }

    private void updateConsoleInputState()
    {
        bool available = projectRunner?.State == ProjectRunState.Running
            && projectRunner.CanSendCommand && projectSession?.BlueprintDebug.BlocksMap != true;
        ConsoleInput.IsEnabled = available;
        ConsoleSendButton.IsEnabled = available
            && !consoleSendPending
            && !string.IsNullOrWhiteSpace(ConsoleInput.Text);
    }

    private void appendConsoleLine(string line)
    {
        if (!line.StartsWith(">>> ", StringComparison.Ordinal))
            mcpTasks?.WriteLine(line);
        lock (consoleOutputSync)
        {
            consoleLogView.AppendLine(line);
            string? logError = consoleLogSession.WriteLine(line);
            if (logError is not null)
                consoleLogView.AppendLine("[Console] Failed to write the log file: " + logError);
        }
    }

    private void resetConsoleOutput()
    {
        lock (consoleOutputSync)
            consoleLogView.Clear();
    }

    private void updateRunButtons()
    {
        ProjectRunState state = projectOperations?.State ?? ProjectRunState.Idle;
        bool busy = state is ProjectRunState.Building or ProjectRunState.Exporting or ProjectRunState.Packing;
        bool playing = state is ProjectRunState.Preparing or ProjectRunState.Running;
        ProjectOperationProgress.IsVisible = busy || state == ProjectRunState.Preparing;
        string operation = LocaleService.Get(state switch
        {
            ProjectRunState.Building => "CONSTRUCT",
            ProjectRunState.Exporting => "EXPORT",
            ProjectRunState.Packing => "PACK_TITLE",
            _ => "EDIT_OPERATION_PREPARING",
        });
        ToolTip.SetTip(ProjectOperationProgress, operation);
        Avalonia.Automation.AutomationProperties.SetName(ProjectOperationProgress, operation);
        bool sourceProject = viewModel?.ProjectConfig.IsStandalone == false;
        bool hasBuild = !sourceProject || projectRunner?.NativeBuildState.HasSuccessfulBuild == true;
        ConstructButton.IsVisible = sourceProject;
        bool hasServer = viewModel?.ProjectConfig.IncludeServer == true;
        ConstructMenuButton.IsVisible = sourceProject && (OperatingSystem.IsWindows() || hasServer);
        ConstructMenuButton.IsEnabled = viewModel is not null && state is ProjectRunState.Idle or ProjectRunState.Running;
        ChangeCompilerMenuItem.IsVisible = OperatingSystem.IsWindows();
        ChangeCompilerMenuItem.Header = LocaleService.Get("COMPILER_CHANGE");
        RunLocalServerMenuItem.Header = LocaleService.Get("RUN_LOCAL_SERVER");
        RunLocalServerMenuItem.IsVisible = hasServer;
        RunLocalServerMenuItem.IsEnabled = state == ProjectRunState.Idle;
        RunLocalServerMenuItem.IsChecked = viewModel?.ProjectConfig.RunLocalServer == true;
        ToolTip.SetTip(ConstructMenuButton, LocaleService.Get(hasServer ? "CONSTRUCT_OPTIONS" : "COMPILER_CHANGE"));
        ConstructButton.IsEnabled = viewModel is not null && (projectOperations?.State ?? ProjectRunState.Idle) == ProjectRunState.Idle;
        bool hasExport = projectRunner?.ExportState.HasSuccessfulExport == true;
        ExportButton.IsEnabled = viewModel is not null && (projectOperations?.State ?? ProjectRunState.Idle) == ProjectRunState.Idle;
        PlayButton.IsEnabled = viewModel is not null && !busy && (playing || hasBuild && hasExport);
        PlayButton.Classes.Set("playing", playing);
        PlayIcon.Source = EditorIconResources.GetImage(playing ? "EditorImage.Stop" : "EditorImage.Play");
        string playTip = LocaleService.Get(playing ? "RUN_STOP" : !hasBuild ? "RUN_BUILD_REQUIRED" : !hasExport ? "RUN_EXPORT_REQUIRED" : "RUN_PLAY");
        ToolTip.SetTip(PlayButtonHint, playTip);
        ToolTip.SetTip(ConstructButton, LocaleService.Get("CONSTRUCT"));
        ToolTip.SetTip(ExportButton, LocaleService.Get("EXPORT"));
        Avalonia.Automation.AutomationProperties.SetName(ExportButton, LocaleService.Get("EXPORT"));
        Avalonia.Automation.AutomationProperties.SetName(PlayButton, LocaleService.Get(playing ? "RUN_STOP" : "RUN_PLAY"));
        Avalonia.Automation.AutomationProperties.SetName(ConstructButton, LocaleService.Get("CONSTRUCT"));
    }

    private bool setProjectRunState(ProjectRunState state)
    {
        bool active = state != ProjectRunState.Idle;
        if (state == ProjectRunState.Running)
            projectRunReachedRunning = true;
        bool returnedFromRun = !active && projectRunReachedRunning;
        if (returnedFromRun)
            projectRunReachedRunning = false;
        if (viewModel is not null)
        {
            viewModel.CanEdit = !active;
            viewModel.FileExplorers.IsReadOnly = !viewModel.CanEdit;
            if (active)
                viewModel.ClearPendingActor();
        }
        updateRunButtons();
        EditModeToggles.IsEnabled = !active;
        EditorPanel.IsEnabled = !active;
        WorldEditorPanel.IsEnabled = !active;
        MapList.IsEnabled = !active;
        RightList.IsEnabled = !active;
        ActorInfoPanel.IsEnabled = !active;
        RightModePanel.IsEnabled = !active;
        setFileExplorersEnabled(!active);
        ActorOutliner.IsEnabled = !active;
        liveDebug?.SetRunState(state);
        documentWindows?.SetEnabled(!active);
        updateLiveDebugControls();
        if (!active)
        {
            restoreEditorViewport();
        }
        else
            GamePanel.SetInputEnabled(
                projectRunner?.CanSendCommand == true
                && state == ProjectRunState.Running
                && activeWindowMode == ProjectWindowMode.Embedded);
        updateConsoleInputState();
        return returnedFromRun;
    }

    private async Task<nint> prepareGameViewportAsync(ProjectWindowMode windowMode)
    {
        activeWindowMode = windowMode;
        if (windowMode == ProjectWindowMode.Individual)
            return nint.Zero;
        EditorPanel.IsVisible = false;
        GameViewport.IsVisible = true;
        ViewportOptionsButton.IsVisible = false;
        GameViewport.InvalidateMeasure();
        await Dispatcher.UIThread.InvokeAsync(
            () => GamePanel.TryUpdateNativeControlPosition(),
            DispatcherPriority.Render);
        lockGameLayout();
        if (GamePanel.NativeHandle == nint.Zero)
        {
            TaskCompletionSource handleReady = new();
            void onHandleReady(object? sender, EventArgs args) => handleReady.TrySetResult();
            GamePanel.NativeHandleReady += onHandleReady;
            GameViewport.InvalidateMeasure();
            Task completed = await Task.WhenAny(handleReady.Task, Task.Delay(TimeSpan.FromSeconds(1)));
            GamePanel.NativeHandleReady -= onHandleReady;
            if (completed != handleReady.Task)
                return nint.Zero;
        }
        nint handle = GamePanel.NativeHandle;
        await Dispatcher.UIThread.InvokeAsync(
            () => GamePanel.TryUpdateNativeControlPosition(),
            DispatcherPriority.Render);
        return handle != nint.Zero && handle == GamePanel.NativeHandle
            ? handle
            : nint.Zero;
    }

    private void lockGameLayout()
    {
        if (gameLayoutLocked)
            return;
        double width = CenterArea.Bounds.Width;
        double height = UpperGrid.Bounds.Height;
        if (width <= 0 || height <= 0)
            return;
        previousCenterWidth = centerColumn.Width;
        previousCenterMinWidth = centerColumn.MinWidth;
        previousCenterMaxWidth = centerColumn.MaxWidth;
        previousUpperHeight = upperRow.Height;
        previousUpperMinHeight = upperRow.MinHeight;
        previousUpperMaxHeight = upperRow.MaxHeight;
        centerColumn.Width = new GridLength(width);
        centerColumn.MinWidth = width;
        centerColumn.MaxWidth = width;
        upperRow.Height = new GridLength(height);
        upperRow.MinHeight = height;
        upperRow.MaxHeight = height;
        UpperLeftSplitter.IsEnabled = false;
        UpperRightSplitter.IsEnabled = false;
        UpperLowerSplitter.IsEnabled = false;
        gameLayoutLocked = true;
    }

    private void restoreEditorViewport()
    {
        GamePanel.SetInputEnabled(false);
        GameViewport.IsVisible = false;
        ViewportOptionsButton.IsVisible = viewModel?.MapWorkspace.SelectedMap is { IsWorld: false };
        EditorPanel.IsVisible = true;
        activeWindowMode = null;
        if (gameLayoutLocked)
        {
            centerColumn.Width = previousCenterWidth;
            centerColumn.MinWidth = previousCenterMinWidth;
            centerColumn.MaxWidth = previousCenterMaxWidth;
            upperRow.Height = previousUpperHeight;
            upperRow.MinHeight = previousUpperMinHeight;
            upperRow.MaxHeight = previousUpperMaxHeight;
            UpperLeftSplitter.IsEnabled = true;
            UpperRightSplitter.IsEnabled = true;
            UpperLowerSplitter.IsEnabled = true;
            gameLayoutLocked = false;
        }
        Dispatcher.UIThread.Post(() =>
        {
            if (!IsActive
                || projectRunner?.State != ProjectRunState.Idle
                || activeWindowMode is not null
                || !EditorPanel.IsVisible
                || !EditorPanel.IsEnabled)
            {
                return;
            }
            EditorPanel.Focus();
        }, DispatcherPriority.Input);
    }

    private static string getProjectRunFailureMessage(ProjectRunResult result)
    {
        string key = result.Failure switch
        {
            ProjectRunFailure.ProjectInvalid => "RUN_PROJECT_INVALID",
            ProjectRunFailure.PluginPreparationFailed => "RUN_PLUGIN_PREPARATION_FAILED",
            ProjectRunFailure.BuildToolMissing => "RUN_BUILD_TOOL_MISSING",
            ProjectRunFailure.BuildFailed => "RUN_BUILD_FAILED",
            ProjectRunFailure.BuildRequired => "RUN_BUILD_REQUIRED",
            ProjectRunFailure.ExportRequired => "RUN_EXPORT_REQUIRED",
            ProjectRunFailure.ExportFailed => "EXPORT_FAILED_TITLE",
            ProjectRunFailure.ExecutableMissing => "RUN_EXECUTABLE_MISSING",
            ProjectRunFailure.EmbeddedHandleUnavailable => "RUN_EMBED_HANDLE_UNAVAILABLE",
            ProjectRunFailure.ProtocolMismatch => "RUN_PROTOCOL_MISMATCH",
            ProjectRunFailure.GameFailed => "RUN_GAME_FAILED",
            _ => "RUN_LAUNCH_FAILED",
        };
        string message = LocaleService.Get(key);
        return string.IsNullOrWhiteSpace(result.Detail)
            ? message
            : message + Environment.NewLine + result.Detail;
    }

}
