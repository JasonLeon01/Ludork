using Ludork.Plugin.Abstractions;
using System.Collections.Generic;
using CommunityToolkit.Mvvm.Input;
using Ludork.Models;
using Ludork.Services;
using System;
using System.Collections.ObjectModel;
using System.ComponentModel;
using System.IO;
using System.Linq;
using System.Text.Json.Nodes;
using System.Threading.Tasks;

namespace Ludork.ViewModels;

public sealed class MainViewModel : ViewModelBase, IDisposable
{
    private bool disposed;
    private EditorDocument? activeDocument;
    private EditorDocument? pendingActorDocument;
    private string? pendingActorReference;
    private bool canEdit = true;
    private readonly IRelayCommand[] editingCommands;

    public MainViewModel(
        ProjectDataStore gameData,
        ProjectConfigService projectConfig,
        GameVariableService gameVariables,
        BlueprintClassResolver blueprintClasses,
        BlueprintPreviewService blueprintPreviews,
        GameConfigService gameConfig,
        ProjectSaveService projectSave,
        ReferenceIndexService referenceIndex,
        TileSelectViewModel tileSelect,
        FileExplorerWorkspaceViewModel fileExplorers,
        EditorActionRouter actions,
        MapWorkspaceViewModel mapWorkspace)
    {
        GameData = gameData;
        ProjectConfig = projectConfig;
        GameVariables = gameVariables;
        BlueprintClasses = blueprintClasses;
        BlueprintPreviews = blueprintPreviews;
        GameConfig = gameConfig;
        ProjectSave = projectSave;
        ReferenceIndex = referenceIndex;
        TileSelect = tileSelect;
        FileExplorers = fileExplorers;
        Actions = actions;
        MapWorkspace = mapWorkspace;
        MapWorkspace.PropertyChanged += onMapWorkspacePropertyChanged;
        MapWorkspace.SelectedMapChanged += onUndoRedoStateChanged;
        SaveCommand = new RelayCommand(() => SaveRequested?.Invoke(this, EventArgs.Empty),
            () => CanEdit && (IsModified || ProjectConfig.HasSaveError));
        NewProjectCommand = new RelayCommand(() => NewProjectRequested?.Invoke(this, EventArgs.Empty), () => !GameData.EditOperations.IsBusy);
        OpenProjectCommand = new RelayCommand(() => OpenProjectRequested?.Invoke(this, EventArgs.Empty), () => !GameData.EditOperations.IsBusy);
        ExitCommand = new RelayCommand(() => ExitRequested?.Invoke(this, EventArgs.Empty), () => !GameData.EditOperations.IsBusy);
        TileModeCommand = new RelayCommand(() => PreviewModeRequested?.Invoke(this, 0), () => MapWorkspace.CanUseMapTools);
        ActorModeCommand = new RelayCommand(() => PreviewModeRequested?.Invoke(this, 2), () => MapWorkspace.CanUseMapTools);
        HelpCommand = new RelayCommand(Actions.OpenHelp);
        NewBlueprintCommand = new RelayCommand(() => Actions.NewBlueprint(), () => CanEdit);
        NewAnimationCommand = new RelayCommand(Actions.NewAnimation, () => CanEdit);
        NewMaterialCommand = new RelayCommand(() => Actions.NewMaterial(), () => CanEdit);
        NewParticleCommand = new RelayCommand(() => Actions.NewParticle(), () => CanEdit);
        NewSubtitleCommand = new RelayCommand(() => Actions.NewSubtitle(), () => CanEdit);
        NewCurveCommand = new RelayCommand(Actions.NewCurve, () => CanEdit);
        NewTextConfigCommand = new RelayCommand(() => Actions.NewTextConfig(), () => CanEdit);
        NewUiAssetCommand = new RelayCommand(() => Actions.NewUiAsset(), () => CanEdit);
        GameConfigCommand = new RelayCommand(Actions.OpenGameConfig, () => CanEdit);
        SystemConfigCommand = new RelayCommand(Actions.OpenSystemConfig, () => CanEdit);
        AnimationOverviewCommand = new RelayCommand(Actions.OpenAnimationOverview, () => CanEdit);
        ParticleOverviewCommand = new RelayCommand(Actions.OpenParticleOverview, () => CanEdit);
        TilesetsDataCommand = new RelayCommand(() => Actions.OpenTilesets(), () => CanEdit);
        CommonFunctionsCommand = new RelayCommand(() => Actions.OpenCommonFunctions(), () => CanOpenBlueprintGraphs);
        GameVariablesCommand = new RelayCommand(Actions.OpenGameVariables, () => CanEdit);
        GeneralDataCommand = new RelayCommand(() => Actions.OpenGeneralData(), () => CanOpenBlueprintGraphs);
        UndoCommand = new AsyncRelayCommand(() => UndoChangesAsync(), () => CanEdit && ActiveDocument?.CanAttemptUndo == true);
        RedoCommand = new AsyncRelayCommand(() => RedoChangesAsync(), () => CanEdit && ActiveDocument?.CanRedo == true);
        editingCommands =
        [
            SaveCommand, NewProjectCommand, OpenProjectCommand, ExitCommand, UndoCommand, RedoCommand, TileModeCommand, ActorModeCommand,
            NewBlueprintCommand, NewAnimationCommand, NewMaterialCommand, NewParticleCommand, NewSubtitleCommand, NewCurveCommand, NewTextConfigCommand, NewUiAssetCommand,
            GameConfigCommand, SystemConfigCommand, AnimationOverviewCommand, ParticleOverviewCommand, TilesetsDataCommand,
            CommonFunctionsCommand, GameVariablesCommand, GeneralDataCommand,
        ];
        ChangeLanguageCommand = new RelayCommand<string>(changeLanguage);
        LocaleService.LanguageChanged += onLanguageChanged;
        FileExplorers.FileClicked += onExplorerFileClicked;
        FileExplorers.FileOpened += onExplorerFileOpened;
        FileExplorers.FilesChanged += onExplorerFilesChanged;
        BlueprintPreviews.VisualsInvalidated += onActorPlacementSourceChanged;
        GameData.ModifiedChanged += onModifiedChanged;
        GameData.EditOperations.Changed += onEditOperationChanged;
        ProjectSave.PendingInputsChanged += onModifiedChanged;
        ProjectSave.SavePreparing += onSavePreparing;
        GameConfig.Changed += onModifiedChanged;
        GameVariables.Changed += onModifiedChanged;
        GameVariables.Saved += onGameVariablesSaved;
        GameData.Documents.Changed += onDocumentsChanged;
        GameData.DataRestored += onDataRestored;
    }

    public event EventHandler? SaveRequested;
    public event EventHandler<HistoryCompletedEventArgs>? HistoryCompleted;
    public event EventHandler? NewProjectRequested;
    public event EventHandler? OpenProjectRequested;
    public event EventHandler? ExitRequested;
    public event EventHandler<int>? PreviewModeRequested;
    public event EventHandler<string>? FileOpenFailed;

    public MapWorkspaceViewModel MapWorkspace { get; }
    public ProjectDataStore GameData { get; }
    public ProjectConfigService ProjectConfig { get; }
    public GameVariableService GameVariables { get; }
    public BlueprintClassResolver BlueprintClasses { get; }
    public BlueprintPreviewService BlueprintPreviews { get; }
    public GameConfigService GameConfig { get; }
    public ProjectSaveService ProjectSave { get; }
    public ReferenceIndexService ReferenceIndex { get; }
    public FileExplorerWorkspaceViewModel FileExplorers { get; }
    public string? PendingActorReference => pendingActorReference;
    public EditorActionRouter Actions { get; }
    public TileSelectViewModel TileSelect { get; }
    public IRelayCommand SaveCommand { get; }
    public IRelayCommand NewProjectCommand { get; }
    public IRelayCommand OpenProjectCommand { get; }
    public IRelayCommand ExitCommand { get; }
    public IRelayCommand TileModeCommand { get; }
    public IRelayCommand ActorModeCommand { get; }
    public IRelayCommand HelpCommand { get; }
    public IRelayCommand NewBlueprintCommand { get; }
    public IRelayCommand NewAnimationCommand { get; }
    public IRelayCommand NewMaterialCommand { get; }
    public IRelayCommand NewParticleCommand { get; }
    public IRelayCommand NewSubtitleCommand { get; }
    public IRelayCommand NewCurveCommand { get; }
    public IRelayCommand NewTextConfigCommand { get; }
    public IRelayCommand NewUiAssetCommand { get; }
    public IRelayCommand GameConfigCommand { get; }
    public IRelayCommand SystemConfigCommand { get; }
    public IRelayCommand AnimationOverviewCommand { get; }
    public IRelayCommand ParticleOverviewCommand { get; }
    public IRelayCommand TilesetsDataCommand { get; }
    public IRelayCommand CommonFunctionsCommand { get; }
    public IRelayCommand GameVariablesCommand { get; }
    public IRelayCommand GeneralDataCommand { get; }
    public IRelayCommand UndoCommand { get; }
    public IRelayCommand RedoCommand { get; }
    public IRelayCommand<string> ChangeLanguageCommand { get; }
    public string SelectedLanguage => LocaleService.CurrentLanguage;
    public bool IndividualWindow
    {
        get => ProjectConfig.IndividualWindow;
        set
        {
            if (ProjectConfig.IndividualWindow == value)
                return;
            ProjectConfig.IndividualWindow = value;
            OnPropertyChanged();
            MapWorkspace.RefreshConfiguration();
        }
    }
    public bool CanEdit
    {
        get => canEdit && !GameData.EditOperations.IsBusy;
        set
        {
            if (canEdit == value)
                return;
            canEdit = value;
            onEditOperationChanged(this, EventArgs.Empty);
        }
    }
    public bool CanConfigureIndividualWindow => CanEdit && ProjectConfig.CanConfigureIndividualWindow;
    public bool CanOpenBlueprintGraphs => CanEdit || MapWorkspace.IsLiveDebugActive;
    public event EventHandler? LanguageChangeRequested;
    public bool IsModified => GameData.IsModified || GameData.Documents.IsModified || ProjectSave.HasPendingInputErrors;
    public EditorDocument? ActiveDocument => activeDocument is { Exists: true } ? activeDocument : null;
    public void SetActiveDocument(EditorDocument? document)
    {
        if (ReferenceEquals(activeDocument, document))
            return;
        activeDocument = document;
        GameData.BreakHistoryGesture();
        onUndoRedoStateChanged(this, EventArgs.Empty);
    }
    public string WindowTitle => GameData.Configs.getGameTitle() + (IsModified ? " *" : string.Empty);

    public void SelectActorForPlacement(string reference)
    {
        if (disposed || !CanEdit || !GameData.Blueprints.ContainsReference(reference))
            return;
        string normalized = BlueprintReference.ToReference(reference);
        if (!BlueprintClasses.IsDerivedFrom(normalized, "Engine.Actor")
            || GameData.GetDocument("Blueprints", BlueprintReference.NormalizeKey(normalized)) is not EditorDocument { Exists: true } document)
            return;
        pendingActorDocument = document;
        if (!SetProperty(ref pendingActorReference, normalized, nameof(PendingActorReference)))
            OnPropertyChanged(nameof(PendingActorReference));
    }

    public void ClearPendingActor()
    {
        pendingActorDocument = null;
        SetProperty(ref pendingActorReference, null, nameof(PendingActorReference));
    }

    private void onActorPlacementSourceChanged(object? sender, EventArgs args)
    {
        if (disposed || pendingActorDocument is not EditorDocument document)
            return;
        string reference = BlueprintReference.ToReference(document.Key);
        if (!document.Exists || !ReferenceEquals(GameData.Documents.Find("Blueprints", document.Key), document)
            || !GameData.Blueprints.ContainsReference(reference)
            || !BlueprintClasses.IsDerivedFrom(reference, "Engine.Actor"))
        {
            ClearPendingActor();
            return;
        }
        SetProperty(ref pendingActorReference, reference, nameof(PendingActorReference));
    }

    public Func<bool, Task<HistoryResult>>? HistoryOperation { get; set; }

    public async Task<HistoryResult> UndoChangesAsync()
    {
        if (!CanEdit || HistoryOperation is null)
            return new HistoryResult(false);
        HistoryResult result = await HistoryOperation(true);
        HistoryCompleted?.Invoke(this, new HistoryCompletedEventArgs("Undo", result));
        return result;
    }

    public async Task<HistoryResult> RedoChangesAsync()
    {
        if (!CanEdit || HistoryOperation is null)
            return new HistoryResult(false);
        HistoryResult result = await HistoryOperation(false);
        HistoryCompleted?.Invoke(this, new HistoryCompletedEventArgs("Redo", result));
        return result;
    }

    private void onEditOperationChanged(object? sender, EventArgs args)
    {
        OnPropertyChanged(nameof(CanEdit));
        OnPropertyChanged(nameof(CanOpenBlueprintGraphs));
        OnPropertyChanged(nameof(CanConfigureIndividualWindow));
        MapWorkspace.CanEdit = CanEdit;
        FileExplorers.IsReadOnly = !CanEdit;
        foreach (IRelayCommand command in editingCommands)
            command.NotifyCanExecuteChanged();
    }

    public void Dispose()
    {
        if (disposed)
            return;
        disposed = true;
        LocaleService.LanguageChanged -= onLanguageChanged;
        ProjectSave.PendingInputsChanged -= onModifiedChanged;
        ProjectSave.SavePreparing -= onSavePreparing;
        GameData.ModifiedChanged -= onModifiedChanged;
        GameData.EditOperations.Changed -= onEditOperationChanged;
        GameData.Documents.Changed -= onDocumentsChanged;
        GameData.DataRestored -= onDataRestored;
        GameConfig.Changed -= onModifiedChanged;
        GameVariables.Changed -= onModifiedChanged;
        GameVariables.Saved -= onGameVariablesSaved;
        MapWorkspace.PropertyChanged -= onMapWorkspacePropertyChanged;
        MapWorkspace.SelectedMapChanged -= onUndoRedoStateChanged;
        FileExplorers.FileClicked -= onExplorerFileClicked;
        FileExplorers.FileOpened -= onExplorerFileOpened;
        FileExplorers.FilesChanged -= onExplorerFilesChanged;
        BlueprintPreviews.VisualsInvalidated -= onActorPlacementSourceChanged;
    }

    private void onMapWorkspacePropertyChanged(object? sender, PropertyChangedEventArgs args)
    {
        if (args.PropertyName == nameof(MapWorkspaceViewModel.IsLiveDebugActive))
        {
            OnPropertyChanged(nameof(CanOpenBlueprintGraphs));
            CommonFunctionsCommand.NotifyCanExecuteChanged();
            GeneralDataCommand.NotifyCanExecuteChanged();
        }
        if (args.PropertyName == nameof(MapWorkspaceViewModel.CanUseMapTools))
        {
            TileModeCommand.NotifyCanExecuteChanged();
            ActorModeCommand.NotifyCanExecuteChanged();
        }
    }

    private void onModifiedChanged(object? sender, EventArgs args)
    {
        OnPropertyChanged(nameof(IsModified));
        OnPropertyChanged(nameof(WindowTitle));
        SaveCommand.NotifyCanExecuteChanged();
    }

    private void onGameVariablesSaved(object? sender, EventArgs args)
    {
        onModifiedChanged(sender, args);
    }

    private void onSavePreparing(object? sender, EventArgs args)
    {
        MapWorkspace.SaveMapListExpansion();
    }

    private void onDocumentsChanged(object? sender, EventArgs args)
    {
        onModifiedChanged(sender, args);
        onUndoRedoStateChanged(sender, args);
    }

    private void onUndoRedoStateChanged(object? sender, EventArgs args)
    {
        UndoCommand.NotifyCanExecuteChanged();
        RedoCommand.NotifyCanExecuteChanged();
    }

    private void onDataRestored(object? sender, EventArgs args)
    {
        MapWorkspace.refreshMaps();
        TileSelect.RefreshData();
    }

    public void RefreshExternalFiles(IReadOnlyList<string> paths)
    {
        if (disposed || paths.Count == 0)
            return;
        string assetsRoot = Path.Combine(GameData.ProjectPath, "Assets");
        string mapsRoot = Path.Combine(GameData.ProjectPath, "Data", "Maps");
        string[] assets = paths.Where(path => GameData.IsSameOrChildPath(assetsRoot, path)).ToArray();
        BlueprintPreviews.InvalidateExternalAssets(assets);
        ReferenceIndex.MarkDirty();
        if (paths.Any(path => GameData.IsSameOrChildPath(mapsRoot, path)))
            MapWorkspace.refreshMaps();
        TileSelect.RefreshExternalAssets(assets);
        FileExplorers.RequestRefresh();
        onModifiedChanged(this, EventArgs.Empty);
    }

    private void onExplorerFileClicked(object? sender, FileExplorerFileEventArgs args)
    {
        DataFileInfo? info = args.Info;
        if (info?.Type != "blueprint" || info.Key is null)
            return;
        SelectActorForPlacement(BlueprintReference.ToReference(info.Key));
    }

    private void onExplorerFilesChanged(
        object? sender,
        FileExplorerFilesChangedEventArgs args)
    {
        EditorDocument? movedAsset = args.Moved.Reverse()
            .Select(move => GameData.AssetPaths.GetDocumentByPath(move.NewPath)).FirstOrDefault(document => document is not null);
        if (movedAsset is not null)
            SetActiveDocument(movedAsset);
        ReferenceIndex.MarkDirty();
        MapWorkspace.refreshMaps();
        TileSelect.RefreshData();
    }

    private void onExplorerFileOpened(object? sender, FileExplorerFileEventArgs args)
    {
        if (MapWorkspace.IsLiveDebugActive && args.Info?.Type is "blueprint" or "commonFunction" or "general")
        {
            tryOpenDataFile(args.Path, args.Info);
            return;
        }
        if (CanEdit && !tryOpenDataFile(args.Path, args.Info))
            openWithSystem(args.Path);
    }

    internal async Task OpenReferenceAsync(ReferenceIndexSnapshot snapshot, string nodeId)
    {
        if (disposed || !CanEdit)
            return;
        ReferenceNode? node = snapshot.GetNode(nodeId);
        if (node?.Type == "asset" && GameData.AssetPaths.TryResolveAsset(node.Key, out string assetPath))
        {
            openWithSystem(assetPath);
            return;
        }
        if (node is not null && snapshot.DeclaredNodes.Contains(nodeId))
        {
            if (node.Type is "map" or "worldMap")
            {
                if (MapWorkspace.findMapItem(node.Key) is MapListItemViewModel map && map.IsWorld == (node.Type == "worldMap"))
                {
                    MapWorkspace.SelectedMap = map;
                    return;
                }
            }
            else
            {
                string path = snapshot.GetNodePath(nodeId);
                if (path.Length != 0 && GameData.Documents.FindByPath(path) is { Exists: true } document)
                {
                    DataFileInfo? info = await GameData.TryLoadDataFileAsync(path);
                    if (disposed || !CanEdit)
                        return;
                    if (document.Exists && ReferenceEquals(document, GameData.Documents.FindByPath(path))
                        && tryOpenDataFile(path, info))
                        return;
                }
            }
        }
        FileOpenFailed?.Invoke(this, LocaleService.Get("REFERENCE_TREE_OPEN_FAILED")
            .Replace("{name}", node?.Key ?? nodeId, StringComparison.Ordinal));
    }

    private bool tryOpenDataFile(string path, DataFileInfo? info)
    {
        if (info?.Type == "invalidSubtitle")
        {
            FileOpenFailed?.Invoke(this, LocaleService.Get("INVALID_SUBTITLE_TYPE").Replace("{path}", path));
            return true;
        }
        if (info?.Type == "invalidTextConfig")
        {
            FileOpenFailed?.Invoke(
                this,
                LocaleService.Get("INVALID_TEXT_CONFIG_TYPE")
                    .Replace("{path}", path));
            return true;
        }
        if (info is null
            || string.IsNullOrWhiteSpace(info.Key)
            || !EditorDataOpenCatalog.TryResolve(info.Type, out EditorDataOpenTarget target))
            return false;
        switch (target)
        {
            case EditorDataOpenTarget.SystemConfig:
                Actions.OpenSystemConfig();
                break;
            case EditorDataOpenTarget.Tilesets:
                Actions.OpenTilesets(info.Key);
                break;
            case EditorDataOpenTarget.AutoTiles:
                Actions.OpenAutoTiles(info.Key);
                break;
            case EditorDataOpenTarget.Map:
                MapWorkspace.SelectedMap = MapWorkspace.findMapItem(info.Key);
                break;
            case EditorDataOpenTarget.CommonFunctions:
                Actions.OpenCommonFunctions(info.Key);
                break;
            case EditorDataOpenTarget.Blueprint:
                Actions.OpenBlueprint(info.Key);
                break;
            case EditorDataOpenTarget.Animation:
                Actions.OpenAnimation(info.Key);
                break;
            case EditorDataOpenTarget.Subtitle:
                Actions.OpenSubtitle(info.Key);
                break;
            case EditorDataOpenTarget.Material:
                Actions.OpenMaterial(info.Key);
                break;
            case EditorDataOpenTarget.Particle:
                Actions.OpenParticle(info.Key);
                break;
            case EditorDataOpenTarget.Curve:
                Actions.OpenCurve(info.Key);
                break;
            case EditorDataOpenTarget.TextConfig:
                Actions.OpenTextConfig(info.Key);
                break;
            case EditorDataOpenTarget.UiAsset:
                Actions.OpenUiAsset(info.Key);
                break;
            case EditorDataOpenTarget.GeneralData:
                Actions.OpenGeneralData(info.Key);
                break;
        }
        return true;
    }

    private void openWithSystem(string path)
    {
        try
        {
            GameData.AssetPaths.AssertCanWrite([path]);
            SystemLauncher.Open(path);
        }
        catch (Win32Exception exception)
        {
            FileOpenFailed?.Invoke(this, exception.Message);
        }
        catch (InvalidOperationException exception)
        {
            FileOpenFailed?.Invoke(this, exception.Message);
        }
    }

    private void changeLanguage(string? language)
    {
        if (string.IsNullOrWhiteSpace(language)
            || string.Equals(SelectedLanguage, language, StringComparison.Ordinal)
            || !LocaleService.SetLanguage(language))
            return;
        LanguageChangeRequested?.Invoke(this, EventArgs.Empty);
    }

    private void onLanguageChanged(object? sender, EventArgs args)
    {
        OnPropertyChanged(nameof(SelectedLanguage));
        MapWorkspace.refreshMaps();
    }

    public string File => LocaleService.Get("FILE");
    public string NewProject => LocaleService.Get("NEW_PROJECT");
    public string OpenProject => LocaleService.Get("OPEN_PROJECT");
    public string Save => LocaleService.Get("SAVE");
    public string PackProject => LocaleService.Get("PACK_PROJECT");
    public string CloseWindow => LocaleService.Get("CLOSE_WINDOW");
    public string QuitApplication => LocaleService.Get("QUIT_LUDORK");
    public string Plugins => LocaleService.Get("PLUGINS");
    public string ImportPlugin => LocaleService.Get("IMPORT_PLUGIN");
    public string ManagePlugins => LocaleService.Get("MANAGE_PLUGINS");
    public string Edit => LocaleService.Get("EDIT");
    public string DevelopmentToolsSettings => LocaleService.Get("DEVELOPMENT_TOOLS_SETTINGS");
    public string IndividualWindowLabel => LocaleService.Get("IndividualWindow");
    public string Undo => LocaleService.Get("UNDO");
    public string Redo => LocaleService.Get("REDO");
    public string Game => LocaleService.Get("GAME");
    public string GameConfigLabel => LocaleService.Get("GAME_CONFIG");
    public string PerformanceMonitor => LocaleService.Get("PERFORMANCE_MONITOR");
    public string TriggerTestCrash => LocaleService.Get("TRIGGER_TEST_CRASH");
    public bool ShowDevelopmentCrashTest => EditorVersionService.IsDevelopment;
    public string ReloadModule => LocaleService.Get("RELOAD_MODULE");
    public string NewBlueprint => LocaleService.Get("NEW_BLUEPRINT");
    public string NewAnimation => LocaleService.Get("NEW_ANIMATION");
    public string NewMaterial => LocaleService.Get("NEW_MATERIAL");
    public string NewParticle => LocaleService.Get("NEW_PARTICLE");
    public string NewSubtitle => LocaleService.Get("NEW_SUBTITLE");
    public string NewCurve => LocaleService.Get("NEW_CURVE");
    public string NewTextConfig => LocaleService.Get("NEW_TEXT_CONFIG");
    public string NewUiAsset => LocaleService.Get("NEW_UI_ASSET");
    public string Database => LocaleService.Get("DATABASE");
    public string SystemConfig => LocaleService.Get("SYSTEM_CONFIG");
    public string AnimationOverview => LocaleService.Get("ANIMATION_OVERVIEW");
    public string ParticleOverview => LocaleService.Get("PARTICLE_OVERVIEW");
    public string TilesetsData => LocaleService.Get("TILESETS_DATA");
    public string CommonFunctions => LocaleService.Get("COMMON_FUNCTIONS");
    public string GameVariablesLabel => LocaleService.Get("GAME_VARIABLES");
    public string GeneralData => LocaleService.Get("GENERAL_DATA");
    public string Help => LocaleService.Get("HELP");
    public string HelpExplanation => LocaleService.Get("HELP_EXPLANATION");
    public string HelpLanguage => LocaleService.Get("HELP_LANGUAGE");
    public string About => LocaleService.Get("ABOUT_MENU");
    public string MapList => LocaleService.Get("MAP_LIST");
    public string WorldOutliner => LocaleService.Get("WORLD_OUTLINER");
    public string FileExplorer => LocaleService.Get("FILE_EXPLORER");
    public string Console => LocaleService.Get("CONSOLE");
}
