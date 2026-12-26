using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Media;
using Avalonia.VisualTree;
using Ludork.Controls;
using Ludork.Services;
using Ludork.Models;
using Ludork.ViewModels;
using Ludork.Views.Utils;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;
using System.Threading.Tasks;

namespace Ludork.Views;

public sealed class GeneralDataEditorWindow : Window, IProjectSaveParticipant
{
    private readonly ProjectDataStore gameData;
    private readonly ProjectSaveService projectSave;
    private readonly LuaMetadataService metadataService;
    private readonly BlueprintClassResolver classResolver;
    private readonly BlueprintPreviewService previewService;
    private readonly BlueprintDebugSession debug;
    private readonly Toast toast;
    private readonly EditorDocumentBinding documentBinding;
    private readonly TabControl tabControl;
    private readonly DeferredWindowInitializer initializer;
    private readonly BlueprintEditorWindowCollection blueprintWindows = new();
    private readonly Dictionary<string, GeneralDataPageSessionState> pageStates = new(StringComparer.Ordinal);
    private string? pendingTypeKey;
    private string? pendingMember;
    private bool buildingTabs;

    public GeneralDataEditorWindow(
        ProjectDataStore gameData,
        ProjectSaveService projectSave,
        LuaMetadataService metadataService,
        BlueprintClassResolver classResolver,
        BlueprintPreviewService previewService,
        BlueprintDebugSession debug)
    {
        this.gameData = gameData;
        this.projectSave = projectSave;
        this.metadataService = metadataService;
        this.classResolver = classResolver;
        this.previewService = previewService;
        this.debug = debug;
        Title = LocaleService.Get("GENERAL_DATA_EDITOR");
        Width = 1000;
        Height = 600;
        MinWidth = 700;
        MinHeight = 400;
        WindowStartupLocation = WindowStartupLocation.CenterOwner;
        Background = Ludork.Services.EditorTheme.Brush("Background");
        FontFamily = Ludork.Services.EditorTheme.FontFamily;
        EditorWindowIcon.Apply(this);
        EditorLayoutService.AttachWindow(this, nameof(GeneralDataEditorWindow));

        tabControl = new TabControl
        {
            Background = Ludork.Services.EditorTheme.Brush("Background"),
        };
        tabControl.AddHandler(ContextRequestedEvent, onTabContextRequested, RoutingStrategies.Bubble);
        tabControl.SelectionChanged += (_, _) =>
        {
            if (!buildingTabs)
            {
                ensureSelectedPage();
                documentBinding?.Refresh();
            }
        };

        Content = DeferredWindowInitializer.CreateLoadingContent();
        HistoryMergeBehavior.AttachBoundary(this, gameData);
        toast = new Toast(this);
        documentBinding = new EditorDocumentBinding(this, gameData,
            () => (tabControl.SelectedItem as TabItem)?.Tag is string key ? gameData.GetDocument("General", key) : null,
            () => LocaleService.Get("GENERAL_DATA_EDITOR"));
        projectSave.RegisterParticipant(this);
        initializer = new DeferredWindowInitializer(this, async cancellationToken =>
        {
            Content = tabControl;
            await EditorUiBatch.YieldAsync(cancellationToken);
            buildTabs(pendingTypeKey);
            pendingTypeKey = null;
            if (pendingMember is not null && tabControl.SelectedItem is TabItem { Content: GeneralDataPage page })
                page.revealMember(pendingMember);
            pendingMember = null;
        });


        gameData.DataReloaded += onDataReloaded;
        gameData.Documents.ContentChanged += onDocumentsChanged;
        Closed += (_, _) =>
        {
            projectSave.UnregisterParticipant(this);

            gameData.DataReloaded -= onDataReloaded;
            gameData.Documents.ContentChanged -= onDocumentsChanged;
        };
        AddHandler(KeyDownEvent, onKeyDown, RoutingStrategies.Tunnel);
    }

    internal bool IsDebugging => debug.IsActive;

    internal void SetProjectState(bool enabled, bool debugging)
    {
        IsEnabled = enabled || debugging;
        foreach (TabItem tab in tabControl.Items.OfType<TabItem>())
            if (tab.Content is GeneralDataPage page)
                page.SetDebugMode(debugging);
        foreach (BlueprintEditorWindow window in blueprintWindows.Windows)
        {
            window.UpdateDebugMode();
            window.IsEnabled = IsEnabled;
        }
    }

    public void selectDataType(string key)
    {
        if (!initializer.IsInitialized)
        {
            pendingTypeKey = key;
            return;
        }
        selectDataTypeCore(key);
    }

    private void selectDataTypeCore(string key)
    {
        foreach (TabItem tab in tabControl.Items.OfType<TabItem>())
        {
            if (tab.Tag is string tabKey && string.Equals(tabKey, key, StringComparison.Ordinal))
            {
                tabControl.SelectedItem = tab;
                return;
            }
        }
    }

    public void refresh()
    {
        if (!initializer.IsInitialized)
            return;
        string? selectedKey = (tabControl.SelectedItem as TabItem)?.Tag as string;
        buildTabs(selectedKey);
    }

    private void buildTabs(string? preserveKey)
    {
        buildingTabs = true;
        tabControl.Items.Clear();
        foreach (string key in gameData.General.GeneralData.Keys.OrderBy(key => key, StringComparer.Ordinal))
        {
            TabItem tab = new()
            {
                Header = new DocumentStatusPresenter(gameData, "General", key),
                Tag = key,
            };
            tabControl.Items.Add(tab);
            if (string.Equals(key, preserveKey, StringComparison.Ordinal))
                tabControl.SelectedItem = tab;
        }
        if (tabControl.SelectedItem is null && tabControl.Items.Count > 0)
            tabControl.SelectedItem = tabControl.Items[0];
        buildingTabs = false;
        ensureSelectedPage();
        documentBinding.Refresh();
        foreach (string staleKey in pageStates.Keys.Except(gameData.General.GeneralData.Keys, StringComparer.Ordinal).ToArray())
            pageStates.Remove(staleKey);
    }

    private void ensureSelectedPage()
    {
        if (tabControl.SelectedItem is not TabItem { Tag: string typeKey } tab
            || tab.Content is not null
            || !gameData.General.GeneralData.TryGetValue(typeKey, out GeneralDataTypeSnapshot? data))
        {
            return;
        }
        tab.Content = new GeneralDataPage(
            this,
            gameData,
            typeKey,
            data,
            getPageState(typeKey));
    }

    private GeneralDataPageSessionState getPageState(string typeKey)
    {
        if (!pageStates.TryGetValue(typeKey, out GeneralDataPageSessionState? state))
        {
            state = new GeneralDataPageSessionState();
            pageStates[typeKey] = state;
        }
        return state;
    }

    private void onDocumentsChanged(object? sender, EditorDocumentsChangedEventArgs args)
    {
        if (!args.AffectsSection("General"))
            return;
        blueprintWindows.Reindex();
        if (!initializer.IsInitialized || !args.Reset
            && !args.Changes.Any(change => change.Section == "General" && change.IdentityChanged))
            return;
        string[] keys = gameData.General.GeneralData.Keys.OrderBy(key => key, StringComparer.Ordinal).ToArray();
        if (!keys.SequenceEqual(tabControl.Items.OfType<TabItem>().Select(tab => tab.Tag as string), StringComparer.Ordinal))
            buildTabs(documentBinding.Document?.Key);
    }

    private void onDataRestored(object? sender, EventArgs args)
    {
        if (!initializer.IsInitialized)
            return;
        string? selectedKey = (tabControl.SelectedItem as TabItem)?.Tag as string;
        buildTabs(selectedKey);
    }

    private void onDataReloaded(object? sender, EventArgs args)
    {
        if (!initializer.IsInitialized)
            return;
        string? selectedKey = (tabControl.SelectedItem as TabItem)?.Tag as string;
        buildTabs(selectedKey);
    }

    public void FlushPendingChanges() => FlushBlueprintEditors();

    internal void FlushBlueprintEditors()
    {
        foreach (BlueprintEditorWindow window in blueprintWindows.Windows)
            window.FlushPendingChanges();
    }

    internal void closeBlueprintEditor(string typeKey, string memberId)
    {
        string key = BlueprintEditorDocument.GetGeneralDocumentKey(typeKey, memberId);
        if (blueprintWindows.Find(key) is BlueprintEditorWindow window)
            window.Close();
    }

    private void closeBlueprintEditors(string typeKey)
    {
        string prefix = BlueprintEditorDocument.GetGeneralDocumentPrefix(typeKey);
        foreach (BlueprintEditorWindow window in blueprintWindows.Windows
            .Where(window => window.Document.DocumentKey.StartsWith(prefix, StringComparison.Ordinal)))
        {
            window.Close();
        }
    }

    internal void showBlueprintEditor(string typeKey, string memberId, BlueprintDebugPosition? position = null)
    {
        if (position is not null)
        {
            if (!initializer.IsInitialized)
                pendingMember = memberId;
            else if (tabControl.SelectedItem is TabItem { Content: GeneralDataPage page })
                page.revealMember(memberId);
        }
        BlueprintEditorDocument? document = BlueprintEditorDocument.CreateGeneralData(
            gameData,
            typeKey,
            memberId);
        blueprintWindows.Open(this, document, value => new BlueprintEditorWindow(
            value,
            gameData,
            projectSave,
            metadataService,
            classResolver,
            previewService, debug), position);
    }

    private async void onKeyDown(object? sender, KeyEventArgs args)
    {
        if (IsDebugging)
            return;
        if (projectSave.GameData.EditOperations.IsBusy)
        {
            args.Handled = true;
            return;
        }
        if (EditorShortcuts.HasPrimaryModifier(args.KeyModifiers) && args.Key == Key.S)
            FlushBlueprintEditors();
        await documentBinding.HandleShortcutAsync(args, projectSave, toast);
    }

    private void onTabContextRequested(object? sender, ContextRequestedEventArgs args)
    {
        if (IsDebugging)
            return;
        bool requestedByPointer = args.TryGetPosition(tabControl, out _);
        TabItem? hitTab = (args.Source as Visual)?.GetSelfAndVisualAncestors()
            .OfType<TabItem>()
            .FirstOrDefault(item => tabControl.Items.Contains(item));
        if (hitTab is null && tabControl.ItemCount > 0)
        {
            Control? header = tabControl.Presenter;
            if (header is null || !args.TryGetPosition(header, out Point position)
                || !new Rect(header.Bounds.Size).Contains(position))
            {
                return;
            }
        }
        if (hitTab is not null)
            tabControl.SelectedItem = hitTab;
        args.Handled = true;
        showTabContextMenu(hitTab?.Tag as string, hitTab ?? (Control)tabControl, requestedByPointer);
    }

    private void showTabContextMenu(string? typeKey, Control anchor, bool requestedByPointer)
    {
        ContextMenu menu = new() { Placement = requestedByPointer ? PlacementMode.Pointer : PlacementMode.Bottom };
        MenuItem newItem = new() { Header = LocaleService.Get("NEW_DATA_TYPE") };
        newItem.Click += async (_, _) => await onAddDataTypeAsync();
        menu.Items.Add(newItem);
        if (typeKey is not null)
        {
            menu.Items.Add(new Separator());
            MenuItem renameItem = new() { Header = LocaleService.Get("RENAME_DATA_TYPE") };
            renameItem.Click += async (_, _) => await onRenameDataTypeAsync(typeKey);
            menu.Items.Add(renameItem);
            MenuItem addEventItem = new() { Header = LocaleService.Get("NEW_EVENT") };
            addEventItem.Click += async (_, _) => await onAddEventAsync(typeKey);
            menu.Items.Add(addEventItem);
            if (gameData.General.GeneralData[typeKey].Events.Count != 0)
            {
                MenuItem renameEventItem = new() { Header = LocaleService.Get("RENAME_EVENT") };
                renameEventItem.Click += async (_, _) => await onRenameEventAsync(typeKey);
                menu.Items.Add(renameEventItem);
                MenuItem deleteEventItem = new() { Header = LocaleService.Get("DELETE_EVENT") };
                deleteEventItem.Click += async (_, _) => await onDeleteEventAsync(typeKey);
                menu.Items.Add(deleteEventItem);
            }
            menu.Items.Add(new Separator());
            MenuItem deleteItem = new() { Header = LocaleService.Get("DELETE_DATA_TYPE") };
            deleteItem.Click += async (_, _) => await onDeleteDataTypeAsync(typeKey);
            menu.Items.Add(deleteItem);
        }
        menu.Open(anchor);
    }

    private async Task onAddDataTypeAsync()
    {
        string? name = await SingleRowDialog.ShowAsync(
            this,
            LocaleService.Get("NEW_DATA_TYPE"),
            LocaleService.Get("ENTER_DATA_TYPE_NAME"),
            gameData.General.GeneralData.Keys);
        if (string.IsNullOrWhiteSpace(name))
            return;
        gameData.General.CreateGeneralType(name);
        buildTabs(name);
    }

    private async Task onRenameDataTypeAsync(string typeKey)
    {
        string? newName = await SingleRowDialog.ShowAsync(
            this,
            LocaleService.Get("RENAME_DATA_TYPE"),
            LocaleService.Get("ENTER_DATA_TYPE_NAME"),
            gameData.General.GeneralData.Keys.Where(k => k != typeKey),
            typeKey);
        if (string.IsNullOrWhiteSpace(newName) || newName == typeKey)
            return;
        if (!await EditorEditWorkflow.RunAsync(this, gameData, LocaleService.Get("EDIT_OPERATION_RENAMING"),
                progress => gameData.RenameDocumentResourceAsync("General", typeKey, newName, progress), false))
            return;
        if (pageStates.Remove(typeKey, out GeneralDataPageSessionState? state))
            pageStates[newName] = state;
        buildTabs(newName);
    }

    private async Task onAddEventAsync(string typeKey)
    {
        IReadOnlyList<string> eventNames = gameData.General.GeneralData[typeKey].Events;
        string? eventName = await SingleRowDialog.ShowAsync(
            this,
            LocaleService.Get("NEW_EVENT"),
            LocaleService.Get("ENTER_EVENT_NAME"),
            eventNames);
        if (!isValidEventName(eventName))
            return;
        closeBlueprintEditors(typeKey);
        if (!gameData.General.AddGeneralEvent(typeKey, eventName!))
            return;
        buildTabs(typeKey);
    }

    private async Task onRenameEventAsync(string typeKey)
    {
        IReadOnlyList<string> eventNames = gameData.General.GeneralData[typeKey].Events;
        string? currentName = await ItemSelectorDialog.ShowAsync(
            this,
            LocaleService.Get("RENAME_EVENT"),
            LocaleService.Get("ENTER_EVENT_NAME"),
            eventNames);
        if (currentName is null)
            return;
        string? newName = await SingleRowDialog.ShowAsync(
            this,
            LocaleService.Get("RENAME_EVENT"),
            LocaleService.Get("ENTER_EVENT_NAME"),
            eventNames.Where(name => name != currentName),
            currentName);
        if (!isValidEventName(newName) || string.Equals(currentName, newName!.Trim(), StringComparison.Ordinal))
            return;
        closeBlueprintEditors(typeKey);
        if (!gameData.General.RenameGeneralEvent(typeKey, currentName, newName!))
            return;
        buildTabs(typeKey);
    }

    private async Task onDeleteEventAsync(string typeKey)
    {
        IReadOnlyList<string> eventNames = gameData.General.GeneralData[typeKey].Events;
        string? eventName = await ItemSelectorDialog.ShowAsync(
            this,
            LocaleService.Get("DELETE_EVENT"),
            LocaleService.Get("ENTER_EVENT_NAME"),
            eventNames);
        if (eventName is null)
            return;
        string message = LocaleService.Get("CONFIRM_DELETE_EVENT")
            .Replace("{name}", eventName, StringComparison.Ordinal);
        bool confirmed = await ConfirmationDialog.ShowAsync(
            this,
            LocaleService.Get("DELETE_EVENT"),
            message);
        if (!confirmed)
            return;
        closeBlueprintEditors(typeKey);
        if (!gameData.General.DeleteGeneralEvent(typeKey, eventName))
            return;
        buildTabs(typeKey);
    }

    private async Task onDeleteDataTypeAsync(string typeKey)
    {
        string msg = LocaleService.Get("CONFIRM_DELETE_DATA_TYPE").Replace("{}", typeKey) + Environment.NewLine + LocaleService.Get("DELETE_DOCUMENT_CONFIRMATION");
        bool confirmed = await ConfirmationDialog.ShowAsync(this, LocaleService.Get("DELETE_DATA_TYPE"), msg,
            details: LocaleService.Get("DELETE_DOCUMENT_DETAILS"));
        if (!confirmed)
            return;
        if (!await EditorResourceOperations.DeleteAsync(this, gameData,
            progress => gameData.DeleteDocumentResourceAsync("General", typeKey, progress)))
            return;
        closeBlueprintEditors(typeKey);
        pageStates.Remove(typeKey);
        buildTabs(null);
    }

    private static bool isValidEventName(string? eventName)
    {
        string value = eventName?.Trim() ?? string.Empty;
        return value.Length != 0 && !char.IsDigit(value[0]);
    }
}
