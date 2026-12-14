using System.Collections.Generic;
using Ludork.Models;
using Ludork.Services;
using System;
using System.Collections.ObjectModel;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.ViewModels;

public sealed partial class MapWorkspaceViewModel : ViewModelBase, IDisposable
{
    private readonly ProjectDataStore GameData;
    private readonly ProjectConfigService ProjectConfig;
    private readonly TileSelectViewModel TileSelect;
    private readonly ReferenceIndexService references;
    private bool canEdit = true;
    private bool disposed;
    private MapListItemViewModel? selectedMap;
    private LayerTabViewModel? selectedLayerTab;
    private (string Map, string Layer, string? Tileset)? paletteBinding;
    private JsonObject? copiedLayer;
    private string? copiedLayerName;
    private (string? MapKey, LiveDebugSession? Session, string? Context) actorOutlinerSource;
    public event EventHandler? SelectedMapChanged;
    public event EventHandler? ActorOutlinerChanged;
    public event EventHandler? LayerDisplayStateChanged;
    internal long SelectedMapChangedAt { get; private set; }
    public ObservableCollection<MapListItemViewModel> Maps { get; } = [];
    public ObservableCollection<LayerTabViewModel> LayerTabs { get; } = [];
    public ObservableCollection<ActorOutlinerItemViewModel> ActorOutlinerItems { get; } = [];

    public MapWorkspaceViewModel(ProjectDataStore gameData, ProjectConfigService projectConfig, TileSelectViewModel tileSelect, ReferenceIndexService references)
    {
        GameData = gameData;
        ProjectConfig = projectConfig;
        TileSelect = tileSelect;
        this.references = references;
        GameData.Maps.MapPreviewChanged += onMapPreviewChanged;
        GameData.Documents.Changed += onDocumentsChanged;
        GameData.Documents.ContentChanged += onDocumentContentChanged;
        rebuildMapTree(ProjectConfig.MapListExpandedKeys.ToHashSet(StringComparer.Ordinal));
        SelectedMap = findMapItem(ProjectConfig.LastOpenedMapKey) ?? Maps.FirstOrDefault();
    }

    public bool CanEdit
    {
        get => canEdit;
        set
        {
            if (!SetProperty(ref canEdit, value))
                return;
            RefreshConfiguration();
            OnPropertyChanged(nameof(CanUseMapTools));
        }
    }

    public void RefreshConfiguration()
    {
        OnPropertyChanged(nameof(LiveDebug));
        OnPropertyChanged(nameof(CanConfigureLiveDebug));
    }

    public void Dispose()
    {
        if (disposed)
            return;
        disposed = true;
        GameData.Maps.MapPreviewChanged -= onMapPreviewChanged;
        GameData.Documents.Changed -= onDocumentsChanged;
        GameData.Documents.ContentChanged -= onDocumentContentChanged;
        if (liveDebugSession is not null)
            liveDebugSession.Changed -= onRuntimeMapChanged;
        liveDebugSession = null;
    }

    private void onDocumentsChanged(object? sender, EditorDocumentsChangedEventArgs args)
    {
        if (args.Reset)
        {
            foreach (KeyValuePair<(string Section, string Key), MapListItemViewModel> item in mapItems)
                item.Value.IsModified = GameData.Documents.Find(item.Key.Section, item.Key.Key)?.IsModified == true;
            return;
        }
        foreach (EditorDocument document in args.AffectedDocuments)
            if (mapItems.TryGetValue((document.Section, document.Key), out MapListItemViewModel? item))
                item.IsModified = document.IsModified;
    }

    public MapListItemViewModel? SelectedMap
    {
        get => selectedMap;
        set
        {
            if (liveDebugSession is not null && !selectingRuntimeMap)
                return;
            long started = Stopwatch.GetTimestamp();
            if (!SetProperty(ref selectedMap, value))
                return;
            SelectedMapChangedAt = started;
            if (liveDebugSession is null && !selectingRuntimeMap)
                ProjectConfig.LastOpenedMapKey = value?.Key;
            refreshLayerTabs();
            SelectedMapChanged?.Invoke(this, EventArgs.Empty);
        }
    }

    public LayerTabViewModel? SelectedLayerTab
    {
        get => selectedLayerTab;
        set
        {
            if (!SetProperty(ref selectedLayerTab, value))
                return;
            bool hasLayer = value is not null && !value.IsOverview && SelectedMap is not null;
            TileSelect.IsLayerSelected = hasLayer;
            syncLayerTileset();
            LayerDisplayStateChanged?.Invoke(this, EventArgs.Empty);
        }
    }

    public bool IsSelectedLayerEditable => SelectedLayerTab is
        {
            IsOverview: false,
            LayerVisible: true,
        };

    public bool canEditLayer(string mapKey, string layerName)
    {
        MapDocumentSnapshot? map = SelectedMap?.Key == mapKey ? SelectedMapDocument : GameData.Maps.ReadMapDocument(mapKey);
        return map?.Layers.GetValueOrDefault(layerName)?.Visible == true;
    }

    public bool moveLayer(LayerTabViewModel moving, LayerTabViewModel target)
    {
        if (!CanEdit)
            return false;
        if (SelectedMap is null || moving.IsOverview || target.IsOverview || moving == target)
            return false;
        if (!GameData.Maps.reorderLayers(SelectedMap.Key, moving.Name, target.Name))
            return false;
        refreshLayerTabs(moving.Name);
        return true;
    }

    public bool addLayer(string name, string? insertAfterLayer)
    {
        if (!CanEdit)
            return false;
        if (SelectedMap is null || !GameData.Maps.addEmptyLayer(SelectedMap.Key, name, insertAfterLayer))
            return false;
        refreshLayerTabs(name);
        return true;
    }

    public bool renameLayer(string oldName, string newName)
    {
        if (!CanEdit)
            return false;
        if (SelectedMap is null || !GameData.Maps.renameLayer(SelectedMap.Key, oldName, newName))
            return false;
        refreshLayerTabs(newName);
        return true;
    }

    public bool deleteLayer(string layerName)
    {
        if (!CanEdit)
            return false;
        if (SelectedMap is null || !GameData.Maps.removeLayer(SelectedMap.Key, layerName))
            return false;
        refreshLayerTabs();
        return true;
    }

    public bool copyLayer(string layerName)
    {
        if (!CanEdit)
            return false;
        if (SelectedMap is null || GameData.Maps.copyLayer(SelectedMap.Key, layerName) is not { } copy)
            return false;
        copiedLayer = copy;
        copiedLayerName = layerName;
        OnPropertyChanged(nameof(CanPasteLayer));
        return true;
    }

    public bool pasteLayer(string? insertAfterLayer)
    {
        if (!CanEdit)
            return false;
        if (SelectedMap is null || copiedLayer is null || string.IsNullOrWhiteSpace(copiedLayerName))
            return false;
        string name = getUniqueLayerName($"{copiedLayerName}_copy");
        if (!GameData.Maps.pasteLayer(SelectedMap.Key, name, copiedLayer, insertAfterLayer))
            return false;
        refreshLayerTabs(name);
        return true;
    }

    public bool CanPasteLayer => copiedLayer is not null;

    public bool setLayerVisible(LayerTabViewModel layer, bool visible)
    {
        if (!CanEdit)
            return false;
        if (SelectedMap is null || layer.IsOverview || layer.LayerVisible == visible)
            return false;
        if (!GameData.Maps.SetLayerVisible(SelectedMap.Key, layer.Name, visible))
            return false;
        layer.LayerVisible = visible;
        updateLayerEditability();
        return true;
    }

    public string getLayerMaterial(string layerName)
    {
        return SelectedMap is null ? string.Empty : GameData.Maps.getLayerMaterial(SelectedMap.Key, layerName);
    }

    public bool setLayerMaterial(string layerName, string material)
    {
        if (!CanEdit)
            return false;
        return SelectedMap is not null && GameData.Maps.setLayerMaterial(SelectedMap.Key, layerName, material);
    }

    public bool layerNameExists(string name, string? except = null)
    {
        return LayerTabs.Any(item => !item.IsOverview && item.Name == name && item.Name != except);
    }

    public void refreshActorOutliner()
    {
        IsRefreshingActorOutliner = true;
        (string? MapKey, LiveDebugSession? Session, string? Context) source =
            (SelectedMap?.Key, liveDebugSession, liveDebugSession?.Context);
        if (actorOutlinerSource != source)
        {
            ActorOutlinerItems.Clear();
            actorOutlinerSource = source;
        }
        ActorOutlinerItemViewModel[] previousItems = ActorOutlinerItems
            .SelectMany(layer => layer.EnumerateDescendants().Prepend(layer)).ToArray();
        Dictionary<string, ActorOutlinerItemViewModel> runtimeActors = previousItems
            .Where(actor => actor.RuntimeId is not null)
            .ToDictionary(actor => actor.RuntimeId!, StringComparer.Ordinal);
        Dictionary<string, ActorOutlinerItemViewModel> currentActors = new(StringComparer.Ordinal);
        List<ActorOutlinerItemViewModel> layers = [];
        Dictionary<ActorOutlinerItemViewModel, List<ActorOutlinerItemViewModel>> childrenToKeep = [];
        List<(ActorOutlinerItemViewModel Item, ActorOutlinerItemViewModel Layer, string? ParentId)> actorEntries = [];
        IReadOnlyDictionary<string, IReadOnlyList<MapActorSnapshot>>? actorGroups = SelectedMapDocument?.Actors;
        foreach (LayerTabViewModel layer in LayerTabs)
        {
            if (layer.IsOverview)
                continue;
            ActorOutlinerItemViewModel layerItem = ActorOutlinerItems.FirstOrDefault(item => item.LayerName == layer.Name)
                ?? new(layer.Name, layer.Name, layer.Name, null, []);
            layers.Add(layerItem);
            childrenToKeep[layerItem] = [];
            if (actorGroups?.GetValueOrDefault(layer.Name) is IReadOnlyList<MapActorSnapshot> layerActors)
            {
                for (int index = 0; index < layerActors.Count; index += 1)
                {
                    MapActorSnapshot actor = layerActors[index];
                    string tag = actor.Tag;
                    string reference = actor.Blueprint;
                    string? runtimeId = actor.RuntimeId;
                    string name = !string.IsNullOrWhiteSpace(tag)
                        ? tag
                        : !string.IsNullOrWhiteSpace(reference)
                            ? reference
                            : $"#{index + 1}";
                    ActorOutlinerItemViewModel? item = runtimeId is not null
                        ? runtimeActors.GetValueOrDefault(runtimeId)
                        : layerItem.Children.FirstOrDefault(child => child.ActorTag == tag);
                    item ??= new(name, reference, layer.Name, index, [], runtimeId, tag);
                    item.Update(name, reference, layer.Name, index, tag);
                    childrenToKeep[item] = [];
                    if (runtimeId is not null)
                        currentActors[runtimeId] = item;
                    actorEntries.Add((item, layerItem, actor.ParentRuntimeId));
                }
            }
        }
        foreach ((ActorOutlinerItemViewModel item, ActorOutlinerItemViewModel layer, string? parentId) in actorEntries)
        {
            ActorOutlinerItemViewModel parent = liveDebugSession is not null && parentId is not null
                && currentActors.TryGetValue(parentId, out ActorOutlinerItemViewModel? owner) && owner != item
                ? owner : layer;
            childrenToKeep[parent].Add(item);
        }
        if (liveDebugSession is not null)
            foreach (ActorOutlinerItemViewModel parent in childrenToKeep.Keys.ToArray())
            {
                List<ActorOutlinerItemViewModel> children = childrenToKeep[parent];
                childrenToKeep[parent] = parent.Children.Where(children.Contains).Concat(children.Except(parent.Children)).ToList();
            }
        foreach (ActorOutlinerItemViewModel parent in previousItems)
            foreach (ActorOutlinerItemViewModel child in parent.Children.ToArray())
                if (!childrenToKeep.TryGetValue(parent, out List<ActorOutlinerItemViewModel>? kept) || !kept.Contains(child))
                    parent.Children.Remove(child);
        reconcileOutlinerItems(ActorOutlinerItems, layers);
        foreach ((ActorOutlinerItemViewModel parent, List<ActorOutlinerItemViewModel> children) in childrenToKeep)
            reconcileOutlinerItems(parent.Children, children);
        IsRefreshingActorOutliner = false;
        ActorOutlinerChanged?.Invoke(this, EventArgs.Empty);
    }

    public bool IsRefreshingActorOutliner { get; private set; }

    private static void reconcileOutlinerItems(
        ObservableCollection<ActorOutlinerItemViewModel> items, IReadOnlyList<ActorOutlinerItemViewModel> expected)
    {
        for (int index = items.Count - 1; index >= 0; index--)
            if (!expected.Contains(items[index]))
                items.RemoveAt(index);
        for (int index = 0; index < expected.Count; index++)
        {
            ActorOutlinerItemViewModel item = expected[index];
            int previous = items.IndexOf(item);
            if (previous < 0)
                items.Insert(index, item);
            else if (previous != index)
                items.Move(previous, index);
        }
    }

    private void refreshLayerTabs(string? preferredLayerName = null)
    {
        string? previousName = preferredLayerName ?? (SelectedLayerTab is { IsOverview: false } ? SelectedLayerTab.Name : null);
        if (SelectedMap is not { IsMap: true })
        {
            LayerTabs.Clear();
            SelectedLayerTab = null;
            refreshActorOutliner();
            updateLayerEditability();
            return;
        }
        List<LayerTabViewModel> nextTabs =
        [
            LayerTabs.FirstOrDefault(item => item.IsOverview)
                ?? new LayerTabViewModel(LocaleService.Get("OVERVIEW"), true, true),
        ];
        if (SelectedMap is not null)
        {
            foreach (string name in displayedLayerNames())
            {
                bool visible = SelectedMapDocument?.Layers.GetValueOrDefault(name)?.Visible ?? true;
                LayerTabViewModel tab = LayerTabs.FirstOrDefault(item => !item.IsOverview && item.Name == name)
                    ?? new LayerTabViewModel(name, false, visible);
                tab.LayerVisible = visible;
                nextTabs.Add(tab);
            }
        }
        for (int index = LayerTabs.Count - 1; index >= 0; index--)
            if (!nextTabs.Contains(LayerTabs[index]))
                LayerTabs.RemoveAt(index);
        for (int index = 0; index < nextTabs.Count; index++)
        {
            int previous = LayerTabs.IndexOf(nextTabs[index]);
            if (previous < 0)
                LayerTabs.Insert(index, nextTabs[index]);
            else if (previous != index)
                LayerTabs.Move(previous, index);
        }
        SelectedLayerTab = previousName is null
            ? LayerTabs[0]
            : LayerTabs.FirstOrDefault(item => !item.IsOverview && item.Name == previousName) ?? LayerTabs[0];
        syncLayerTileset();
        refreshActorOutliner();
        updateLayerEditability();
    }

    private void updateLayerEditability()
    {
        LayerDisplayStateChanged?.Invoke(this, EventArgs.Empty);
    }

    private string getUniqueLayerName(string baseName)
    {
        string candidate = baseName;
        int suffix = 2;
        while (layerNameExists(candidate))
            candidate = $"{baseName}_{suffix++}";
        return candidate;
    }

    private void syncLayerTileset()
    {
        if (SelectedMap is null || SelectedLayerTab is not { IsOverview: false } layer)
        {
            paletteBinding = null;
            return;
        }
        string? tileset = liveDebugSession is null
            ? GameData.Maps.getLayerTilesetKey(SelectedMap.Key, layer.Name)
            : SelectedMapDocument?.Layers.GetValueOrDefault(layer.Name)?.Tileset;
        if (paletteBinding == (SelectedMap.Key, layer.Name, tileset))
            return;
        paletteBinding = (SelectedMap.Key, layer.Name, tileset);
        TileSelect.setCurrentTilesetKey(tileset);
    }

    internal MapLayerSnapshot? EditableTilesetLayer =>
        CanEdit && liveDebugSession is null && SelectedLayerTab is { IsOverview: false, LayerVisible: true } layer
            ? SelectedMapDocument?.Layers.GetValueOrDefault(layer.Name)
            : null;

    internal void BindTileset(MapLayerSnapshot layer, string tilesetKey)
    {
        if (SelectedMap is not null && SelectedLayerTab is not null && ReferenceEquals(EditableTilesetLayer, layer))
            GameData.Maps.setLayerTilesetKey(SelectedMap.Key, SelectedLayerTab.Name, tilesetKey);
    }
}
