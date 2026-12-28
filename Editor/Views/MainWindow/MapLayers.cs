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
using System.Threading.Tasks;

namespace Ludork.Views;

public partial class MainWindow
{
    private void onPreviewModeRequested(object? sender, int modeIndex)
    {
        if (viewModel?.MapWorkspace.CanUseMapTools != true)
            return;
        MapEditMode mode = modeIndex switch
        {
            2 => MapEditMode.Actor,
            _ => MapEditMode.Tile,
        };
        selectPreviewMode(mode);
    }

    private void onExitRequested(object? sender, EventArgs args) => Close();

    private void onProjectConfigSaveErrorChanged(object? sender, string? message)
    {
        viewModel?.SaveCommand.NotifyCanExecuteChanged();
        if (message is not null)
            toast.ShowMessage(message, 6000);
    }

    private async void onNewProjectRequested(object? sender, EventArgs args)
    {
        if (viewModel?.GameData.EditOperations.IsBusy == true || editorSettings is null || !await confirmLeaveAsync())
            return;
        string? projectFilePath = await NewProjectWindow.ShowAsync(this, editorSettings);
        if (projectFilePath is null)
            return;
        if (Avalonia.Application.Current is App app)
            app.openProject(this, projectFilePath);
    }

    private async void onOpenProjectRequested(object? sender, EventArgs args)
    {
        if (viewModel?.GameData.EditOperations.IsBusy == true || editorSettings is null)
            return;
        string root = Path.GetFullPath(editorSettings.getLastPathOrHome());
        if (!Directory.Exists(root))
            root = Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);
        string? projectFilePath = await FileSelectorDialog.ShowAsync(
            this,
            root,
            FileSelectorDialog.FilesFilter("*.proj"),
            LocaleService.Get("SELECT_PROJ_FILE"));
        if (projectFilePath is null)
            return;
        string fullPath = Path.GetFullPath(projectFilePath);
        if (!fullPath.EndsWith(".proj", StringComparison.OrdinalIgnoreCase) || !File.Exists(fullPath))
        {
            await AlertDialog.ShowAsync(this, LocaleService.Get("HINT"), LocaleService.Get("INVALID_PROJ_FILE"));
            return;
        }
        string? nextProjectPath = Path.GetDirectoryName(fullPath);
        if (string.IsNullOrWhiteSpace(nextProjectPath))
            return;
        if (string.Equals(Path.GetFullPath(nextProjectPath), ProjectPath, StringComparison.OrdinalIgnoreCase))
            return;
        if (!await confirmLeaveAsync())
            return;
        if (Avalonia.Application.Current is App app)
            app.openProject(this, fullPath);
    }

    private void onQuitApplication(object? sender, EventArgs args)
    {
        if (Application.Current is App app)
            app.requestQuit();
    }

    internal bool IsClosingProject => closingPrompt || closeConfirmed;
    internal Task PendingEdit => viewModel?.GameData.EditOperations.Completion ?? Task.CompletedTask;

    internal bool CanCloseImmediately()
    {
        viewModel?.ProjectSave.FlushPendingChanges();
        return !IsClosingProject && viewModel?.IsModified != true && viewModel?.ProjectConfig.HasPendingSave != true
            && viewModel?.GameData.EditOperations.IsBusy != true
            && projectOperations?.IsPending != true && (projectRunner is null || projectRunner.State == ProjectRunState.Idle);
    }

    internal Task<bool> ConfirmQuitAsync() =>
        closingPrompt ? Task.FromResult(false) : confirmLeaveAsync();

    internal async Task CloseConfirmedAsync()
    {
        closingPrompt = true;
        await stopProjectAsync();
        closingPrompt = false;
        closeConfirmed = true;
        Close();
    }

    private async Task stopProjectAsync()
    {
        Task completion = projectOperations?.Completion ?? Task.CompletedTask;
        projectOperations?.Cancel();
        if (projectRunner is not null && projectRunner.State != ProjectRunState.Idle)
        {
            long generation = projectRunner.RunGeneration;
            await projectRunner.SetPerformanceMonitoringAsync(false, generation);
            await projectRunner.StopAsync(generation);
        }
        await completion;
    }

    private async Task<bool> confirmLeaveAsync()
    {
        if (viewModel?.GameData.EditOperations.IsBusy == true)
            return false;
        if (viewModel is null)
            return true;
        viewModel.ProjectSave.FlushPendingChanges();
        bool configFailed = false;
        if (viewModel.ProjectConfig.HasPendingSave)
        {
            EditorEditOperationService edits = viewModel.GameData.EditOperations;
            if (!edits.TryBegin())
                return false;
            try
            {
                configFailed = await viewModel.ProjectConfig.FlushSaveAsync() is not null;
            }
            finally
            {
                edits.Complete();
            }
            if (viewModel?.GameData.EditOperations != edits || edits.IsBusy)
                return false;
        }
        if (!viewModel.IsModified && !configFailed)
            return true;
        IEnumerable<string> paths = viewModel.GameData.GetUnsavedDocumentPaths().Concat(viewModel.ProjectSave.PendingInputPaths);
        if (configFailed)
            paths = paths.Append(Path.Combine(ProjectPath, "Main.proj"));
        UnsavedChangesResult result = await new UnsavedChangesDialog(paths.Distinct(StringComparer.Ordinal).ToArray(),
            ProjectPath).ShowDialog<UnsavedChangesResult>(this);
        if (result == UnsavedChangesResult.Cancel)
            return false;
        if (result == UnsavedChangesResult.Save)
        {
            if (!await EditorSaveWorkflow.TrySaveAsync(this, viewModel.ProjectSave))
                return false;
        }
        return true;
    }

    private void selectPreviewMode(MapEditMode mode)
    {
        bool actorMode = mode == MapEditMode.Actor;
        TileModeToggle.IsChecked = !actorMode;
        ActorModeToggle.IsChecked = actorMode;
        EditorPanel.setEditMode(mode);
        updateMapModePanels();
        if (actorMode)
            viewModel?.MapWorkspace.refreshActorOutliner();
        refreshMapPanelState();
    }

    private void updateMapModePanels()
    {
        bool actorMode = EditorPanel.EditMode == MapEditMode.Actor;
        RightList.IsVisible = !actorMode;
        ActorModePanel.IsVisible = actorMode;
        ActorOutlinerPanel.IsVisible = actorMode;
        ActorOutlinerSplitter.IsVisible = actorMode;
    }

    private void onLayerPointerPressed(object? sender, PointerPressedEventArgs args)
    {
        if (!LayerTabs.IsEnabled)
            return;
        if (isLayerActionSource(args.Source))
            return;
        PointerPoint point = args.GetCurrentPoint(LayerTabs);
        TabStripItem? item = getTabStripItem(args.Source);
        LayerTabViewModel? layer = item?.Content as LayerTabViewModel ?? item?.DataContext as LayerTabViewModel;
        if (!point.Properties.IsLeftButtonPressed || point.Properties.IsRightButtonPressed || layer is null || layer.IsOverview)
            return;
        if (viewModel?.CanEdit != true)
            return;
        draggedLayer = layer;
        dragStart = args.GetPosition(LayerTabs);
        isDraggingLayer = false;
    }

    private void onLayerContextRequested(object? sender, ContextRequestedEventArgs args)
    {
        if (!LayerTabs.IsEnabled || viewModel?.CanEdit != true || isLayerActionSource(args.Source))
            return;
        TabStripItem? item = getTabStripItem(args.Source);
        LayerTabViewModel? layer = item?.Content as LayerTabViewModel ?? item?.DataContext as LayerTabViewModel;
        if (layer is null && !args.TryGetPosition(LayerTabs, out _))
            layer = viewModel.MapWorkspace.SelectedLayerTab;
        showLayerContextMenu(layer, item as Control ?? LayerTabsScroll);
        args.Handled = true;
    }

    private void onLayerVisibilityClick(object? sender, RoutedEventArgs args)
    {
        if (viewModel?.CanEdit != true)
            return;
        if (viewModel is null || (sender as Control)?.DataContext is not LayerTabViewModel layer)
            return;
        viewModel.MapWorkspace.setLayerVisible(layer, !layer.LayerVisible);
        args.Handled = true;
    }

    private void onTilesetContextRequested(object? sender, ContextRequestedEventArgs args)
    {
        if (getTabStripItem(args.Source) is not { Content: TilesetTabViewModel tileset } tab
            || viewModel?.MapWorkspace is not { EditableTilesetLayer: { } layer } workspace)
            return;
        MenuItem bind = new()
        {
            Header = LocaleService.Get("BIND_LAYER_TILESET"),
            IsEnabled = layer.Tileset != tileset.Key,
        };
        bind.Click += async (_, _) =>
        {
            if (layer.HasOrdinaryTiles && !await ConfirmationDialog.ShowAsync(this, LocaleService.Get("BIND_LAYER_TILESET"),
                    string.Format(LocaleService.Get("BIND_LAYER_TILESET_CONFIRMATION"), layer.Name, tileset.Name)))
                return;
            workspace.BindTileset(layer, tileset.Key);
        };
        ContextMenu menu = new();
        menu.Items.Add(bind);
        menu.Open(tab);
        args.Handled = true;
    }

    internal IMapEditorHost createMapEditorHost(string? mapKey)
    {
        return new MapEditorHostBridge(
            viewModel!.GameData,
            projectSession!.PreviewService,
            mapKey,
            refreshPluginMap,
            viewModel.MapWorkspace.canEditLayer,
            new ProjectScriptRunner(viewModel.GameData, projectSession.ProjectConfig, projectSession.ProjectRunner));
    }

    private void refreshPluginMap(string mapKey, string layerName, bool actorMode)
    {
        if (viewModel is null)
            return;
        MapListItemViewModel? map = viewModel.MapWorkspace.findMapItem(mapKey);
        if (map is null)
            return;
        viewModel.MapWorkspace.SelectedMap = map;
        LayerTabViewModel? layer = viewModel.MapWorkspace.LayerTabs.FirstOrDefault(
            item => !item.IsOverview
                && string.Equals(item.Name, layerName, StringComparison.Ordinal));
        if (layer is not null)
            viewModel.MapWorkspace.SelectedLayerTab = layer;
        selectPreviewMode(actorMode ? MapEditMode.Actor : MapEditMode.Tile);
        refreshMapPanel();
    }

    private void onLayerPointerMoved(object? sender, PointerEventArgs args)
    {
        if (!LayerTabs.IsEnabled)
            return;
        if (draggedLayer is null || viewModel is null)
            return;
        PointerPoint point = args.GetCurrentPoint(LayerTabs);
        if (!point.Properties.IsLeftButtonPressed)
            return;
        Point position = args.GetPosition(LayerTabs);
        if (!isDraggingLayer && Math.Abs(position.X - dragStart.X) < 4 && Math.Abs(position.Y - dragStart.Y) < 4)
            return;
        if (!isDraggingLayer)
        {
            isDraggingLayer = true;
            args.Pointer.Capture(LayerTabs);
        }
        TabStripItem? targetItem = LayerTabs.GetVisualDescendants()
            .OfType<TabStripItem>()
            .FirstOrDefault(item => containsPoint(item, position));
        LayerTabViewModel? target = targetItem?.Content as LayerTabViewModel ?? targetItem?.DataContext as LayerTabViewModel;
        if (target is null || target.IsOverview || target == draggedLayer)
            return;
        viewModel.MapWorkspace.moveLayer(draggedLayer, target);
        dragStart = position;
    }

    private void onLayerPointerReleased(object? sender, PointerReleasedEventArgs args)
    {
        if (!LayerTabs.IsEnabled)
            return;
        draggedLayer = null;
        if (isDraggingLayer)
            args.Pointer.Capture(null);
        isDraggingLayer = false;
    }

    private void onLayerPointerCaptureLost(object? sender, PointerCaptureLostEventArgs args)
    {
        if (!LayerTabs.IsEnabled)
            return;
        draggedLayer = null;
        isDraggingLayer = false;
    }

    private void showLayerContextMenu(LayerTabViewModel? layer, Control target)
    {
        if (viewModel?.CanEdit != true)
            return;
        string? insertAfter = layer is { IsOverview: false } ? layer.Name : null;
        MenuItem addItem = new MenuItem { Header = LocaleService.Get("ADD_LAYER") };
        addItem.Click += async (_, _) => await addLayerAsync(insertAfter);
        MenuItem pasteItem = new MenuItem { Header = LocaleService.Get("PASTE"), IsEnabled = viewModel.MapWorkspace.CanPasteLayer };
        pasteItem.Click += (_, _) => viewModel.MapWorkspace.pasteLayer(insertAfter);
        ContextMenu menu = new ContextMenu();
        if (layer is null || layer.IsOverview)
        {
            menu.Items.Add(addItem);
            if (layer is null)
                menu.Items.Add(pasteItem);
        }
        else
        {
            viewModel.MapWorkspace.SelectedLayerTab = layer;
            MenuItem visibilityItem = new MenuItem
            {
                Header = LocaleService.Get(layer.LayerVisible ? "HIDE_LAYER" : "SHOW_LAYER"),
            };
            visibilityItem.Click += (_, _) => viewModel.MapWorkspace.setLayerVisible(layer, !layer.LayerVisible);
            MenuItem renameItem = new MenuItem { Header = LocaleService.Get("RENAME_LAYER") };
            renameItem.Click += async (_, _) => await renameLayerAsync(layer.Name);
            MenuItem copyItem = new MenuItem { Header = LocaleService.Get("COPY") };
            copyItem.Click += (_, _) => viewModel.MapWorkspace.copyLayer(layer.Name);
            MenuItem deleteItem = new MenuItem { Header = LocaleService.Get("DELETE") };
            deleteItem.Click += async (_, _) => await deleteLayerAsync(layer.Name);
            menu.Items.Add(visibilityItem);
            menu.Items.Add(new Separator());
            menu.Items.Add(addItem);
            menu.Items.Add(renameItem);
            menu.Items.Add(new Separator());
            menu.Items.Add(copyItem);
            menu.Items.Add(pasteItem);
            menu.Items.Add(new Separator());
            menu.Items.Add(deleteItem);
        }
        menu.Open(target);
    }

    private async System.Threading.Tasks.Task addLayerAsync(string? insertAfterLayer)
    {
        if (viewModel is null)
            return;
        string? name = await SingleRowDialog.ShowAsync(
            this,
            LocaleService.Get("ADD_LAYER"),
            LocaleService.Get("ADD_MESSAGE"),
            viewModel.MapWorkspace.LayerTabs.Where(item => !item.IsOverview).Select(item => item.Name));
        if (name is not null)
            viewModel.MapWorkspace.addLayer(name, insertAfterLayer);
    }

    private async System.Threading.Tasks.Task renameLayerAsync(string oldName)
    {
        if (viewModel is null)
            return;
        string? name = await SingleRowDialog.ShowAsync(
            this,
            LocaleService.Get("RENAME_LAYER"),
            LocaleService.Get("RENAME_MESSAGE"),
            viewModel.MapWorkspace.LayerTabs.Where(item => !item.IsOverview && item.Name != oldName).Select(item => item.Name),
            oldName);
        if (name is not null
            && !string.Equals(name, oldName, StringComparison.Ordinal)
            && viewModel.MapWorkspace.renameLayer(oldName, name))
        {
            EditorPanel.refreshSelectedActor();
        }
    }

    private async System.Threading.Tasks.Task deleteLayerAsync(string layerName)
    {
        if (viewModel is null)
            return;
        bool confirmed = await ConfirmationDialog.ShowAsync(
            this,
            LocaleService.Get("CONFIRM_DELETE"),
            LocaleService.Get("CONFIRM_DELETE_LAYER").Replace("{name}", layerName, StringComparison.Ordinal));
        if (confirmed)
            viewModel.MapWorkspace.deleteLayer(layerName);
    }

    private static TabStripItem? getTabStripItem(object? source)
    {
        if (source is TabStripItem item)
            return item;
        return (source as Visual)?.GetVisualAncestors().OfType<TabStripItem>().FirstOrDefault();
    }

    private static bool isLayerActionSource(object? source)
    {
        if (source is Button or ScrollBar)
            return true;
        return (source as Visual)?.GetVisualAncestors().Any(visual => visual is Button or ScrollBar) == true;
    }

    private static TreeViewItem? getMapListItem(object? source)
    {
        if (source is TreeViewItem item)
            return item;
        return (source as Visual)?.GetVisualAncestors().OfType<TreeViewItem>().FirstOrDefault();
    }

    private bool containsPoint(TabStripItem item, Point point)
    {
        Point? origin = item.TranslatePoint(new Point(), LayerTabs);
        return origin is not null && new Rect(origin.Value, item.Bounds.Size).Contains(point);
    }

    private async void onClosing(object? sender, WindowClosingEventArgs args)
    {
        if (closeConfirmed)
            return;
        if (closingPrompt || viewModel?.GameData.EditOperations.IsBusy == true
            || Application.Current is App { IsQuitRequested: true })
        {
            args.Cancel = true;
            return;
        }
        if (CanCloseImmediately())
            return;
        args.Cancel = true;
        closingPrompt = true;
        try
        {
            if (await confirmLeaveAsync())
            {
                await stopProjectAsync();
                closeConfirmed = true;
                Dispatcher.UIThread.Post(Close);
            }
        }
        finally
        {
            closingPrompt = false;
        }
    }

    protected override void OnClosed(EventArgs args)
    {
        disposeTutorials();
        EditorLayoutService.Save();
        consoleLogView.Dispose();
        consoleLogSession.Dispose();
        if (actorPreviewService is not null)
        {
            actorPreviewService.StatusChanged -= onActorPreviewStatusChanged;
            actorPreviewService = null;
        }
        if (projectRunner is not null)
        {
            if (viewModel?.ProjectConfig.IsStandalone == false)
                projectRunner.NativeBuildState.Changed -= onNativeBuildStateChanged;
            projectRunner.ExportState.Changed -= onExportStateChanged;
            projectRunner.OutputReceived -= onProjectOutputReceived;
            projectRunner.StateChanged -= onProjectRunStateChanged;
            projectRunner.CommandAvailabilityChanged -= onCommandAvailabilityChanged;
            projectRunner.PerformanceSampleReceived -= onPerformanceSampleReceived;
            projectRunner.TextInputReceived -= onRuntimeTextInputReceived;
        }
        GamePanel.InputBatchReady -= onGameInputBatchReady;
        if (projectSession is not null)
            projectSession.BlueprintDebug.Changed -= onBlueprintDebugChanged;
        if (liveDebug is not null)
        {
            liveDebug.EditingContextChanged -= onLiveDebugEditingContextChanged;
            liveDebug.Started -= onLiveDebugStarted;
            liveDebug.Ended -= onLiveDebugEnded;
            liveDebug.ContextChanged -= onLiveDebugContextChanged;
            liveDebug.StatusChanged -= onLiveDebugStatusChanged;
            liveDebug.ErrorReceived -= onLiveDebugError;
            liveDebug.Dispose();
        }
        projectOperations?.Dispose();
        if (projectOperations is not null)
            projectOperations.StateChanged -= onProjectOperationStateChanged;
        externalChanges?.Dispose();
        documentWindows?.Dispose();
        attachViewModel(null);
        projectSession?.Dispose();
        base.OnClosed(args);
    }
}
