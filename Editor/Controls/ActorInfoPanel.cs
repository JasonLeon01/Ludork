using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Threading;
using Avalonia.VisualTree;
using Ludork.Models;
using Ludork.Services;
using Ludork.ViewModels;
using Ludork.Views.Utils;
using System;
using System.Collections.Generic;
using System.IO;
using System.Text.Json.Nodes;

namespace Ludork.Controls;

public sealed partial class ActorInfoPanel : UserControl
{
    private const double ClassContentMinimumWidth = 288;
    private readonly ActorInfoViewModel viewModel = new();
    private readonly TextBox blueprintName = EditorInputs.CreateReadOnlyTextBox();
    private ResourcePreview? blueprintPreview;
    private readonly Dictionary<(string Name, string? Member), Button> resetButtons = [];
    private ProjectDataStore? historyData;
    private MapPanel? editorPanel;
    private TextBox? materialDraft;
    private bool loading;

    public event EventHandler<ActorSelectionChangedEventArgs>? ActorTagChanged;
    public event EventHandler<string>? BlueprintOpenRequested;
    public event EventHandler<string>? BlueprintLocateRequested;
    internal string? RuntimeActorId => viewModel.IsRuntime ? viewModel.ActorData?.RuntimeId : null;

    public ActorInfoPanel()
    {
        InitializeComponent();
        DataContext = viewModel;
        NoSelectionLabel.Foreground = EditorTheme.Brush("TextMuted");
        TitleLabel.Text = LocaleService.Get("ACTOR_INFO");
        TagLabel.Text = LocaleService.Get("TAG");
        BlueprintLabel.Text = LocaleService.Get("BLUEPRINT");
        BlueprintOpenButton.Content = LocaleService.Get("OPEN");
        BlueprintLocateButton.Content = LocaleService.Get("LOCATE");
        PositionLabel.Text = LocaleService.Get("POSITION");
        LayerReadOnlyLabel.Text = LocaleService.Get("LAYER_READ_ONLY");
        ClassTitleLabel.Text = LocaleService.Get("CLASS_DETAIL");
        ResetAllButton.Content = LocaleService.Get("RESET_ALL_OVERRIDES");
        NoSelectionLabel.Text = LocaleService.Get("GENERAL_DATA_PLACEHOLDER");
        EditorInputs.ApplyEditable(TagEdit);
        EditorInputs.ApplyEditable(PositionX);
        EditorInputs.ApplyEditable(PositionY);
        TagEdit.TextChanged += (_, _) =>
        {
            if (!loading)
                viewModel.SetTag(TagEdit.Text ?? string.Empty);
        };
        PositionX.ValueChanged += onPositionChanged;
        PositionY.ValueChanged += onPositionChanged;
        BlueprintOpenButton.Click += (_, _) =>
        {
            if (viewModel.HasProjectBlueprint)
                BlueprintOpenRequested?.Invoke(this, viewModel.BlueprintReference);
        };
        BlueprintLocateButton.Click += (_, _) =>
        {
            if (viewModel.HasProjectBlueprint)
                BlueprintLocateRequested?.Invoke(this, viewModel.BlueprintReference);
        };
        ResetAllButton.Click += (_, _) => viewModel.resetAllOverrides();
        ComponentPanel.CanChangeSelection = ClassForm.CanSwitchFields;
        ComponentPanel.SelectionChanged += viewModel.SelectComponent;
        viewModel.ComponentEditRejected += async message =>
        {
            if (TopLevel.GetTopLevel(this) is Window { IsVisible: true } owner)
                await AlertDialog.ShowAsync(owner, LocaleService.Get("ERROR"), message);
        };
        ClassForm.ShowSourceGroups = true;
        ClassForm.FieldActionFactory = field => createResetAction(field);
        ClassForm.ValueChanged += (_, args) =>
        {
            if (args.Name == "materialParameters")
                materialDraft = null;
            if (!loading)
                viewModel.SetVariable(args.Name, args.Value, args.RequiresRefresh, args.Path);
        };
        ClassForm.AddHandler(TextBox.TextChangingEvent, (_, args) =>
        {
            if (!loading && !viewModel.IsRuntime && viewModel.SelectedComponentName is not null
                && args.Source is TextBox { IsKeyboardFocusWithin: true } input
                && input.FindAncestorOfType<MaterialInstanceParameterEditor>() is not null)
                materialDraft = input;
        }, RoutingStrategies.Bubble, true);
        ClassForm.AddHandler(KeyDownEvent, (_, args) =>
        {
            if (args.Key == Key.Enter)
                checkMaterialDraft(args);
        }, RoutingStrategies.Bubble, true);
        ClassForm.AddHandler(LostFocusEvent, (_, args) => checkMaterialDraft(args), RoutingStrategies.Bubble, true);
        ClassForm.SuspensionStateChanged += (_, _) =>
        {
            if (viewModel.MaterialRefreshPending && !loading && ClassForm.CanSuspend && IsEffectivelyVisible
                && TopLevel.GetTopLevel(this) is Window { IsVisible: true })
                viewModel.refreshClassDetail();
        };
        ScrollArea.ScrollChanged += (_, args) =>
        {
            if (args.ViewportDelta.X != 0)
                DetailContent.Width = Math.Max(ClassContentMinimumWidth, ScrollArea.Viewport.Width);
        };
        viewModel.HeaderChanged += (_, _) => updateHeader();
        viewModel.EditableStateChanged += (_, _) => updateEditableState();
        viewModel.OverridesChanged += (_, _) => updateResetActions();
        viewModel.FieldsChanged += (_, _) => updateClassFields();
        viewModel.FieldValuesChanged += (_, _) => updateClassFieldValues();
        viewModel.FieldStatesChanged += (_, _) => ClassForm.SetMultipleFieldStates(viewModel.FormFields);
        viewModel.ClassRefreshRequested += (_, _) => Dispatcher.UIThread.Post(viewModel.refreshClassDetail);
        viewModel.RefreshSelectedActorRequested += (_, _) => editorPanel?.refreshSelectedActor();
        viewModel.ActorTagChanged += (_, _) => ActorTagChanged?.Invoke(this,
            new ActorSelectionChangedEventArgs(viewModel.MapKey, viewModel.LayerName, viewModel.ActorIndex, viewModel.ActorData?.ToJson()));
        updateHeader();
        updateEditableState();
    }

    private void checkMaterialDraft(RoutedEventArgs args)
    {
        if (materialDraft is null || !ReferenceEquals(args.Source, materialDraft))
            return;
        materialDraft = null;
        if (!loading && IsEffectivelyVisible && TopLevel.GetTopLevel(this) is Window { IsVisible: true })
            viewModel.CheckMaterialDraft();
    }

    public void configure(
        ProjectDataStore nextGameData,
        LuaMetadataService nextMetadataService,
        BlueprintClassResolver nextClassResolver,
        IGameVariableCatalog nextGameVariables,
        MapPanel nextEditorPanel)
    {
        historyData = nextGameData;
        editorPanel = nextEditorPanel;
        ClassForm.AssetsDirectory = Path.Combine(nextGameData.ProjectPath, "Assets");
        ClassForm.ProjectDirectory = nextGameData.ProjectPath;
        ClassForm.EnumService = nextGameData.Enums;
        ClassForm.CellSize = nextGameData.Configs.getCellSize();
        ClassForm.GameVariables = nextGameVariables;
        ClassForm.ResourcePreviews = new ResourcePreviewContext(nextGameData);
        blueprintPreview = new ResourcePreview(nextGameData, ResourcePreview.Kind.Actor);
        viewModel.Configure(nextGameData, nextMetadataService, nextClassResolver);
        updateHistoryContext();
    }

    public void ConfigureEditingContext(IMapEditingContext context)
    {
        if (viewModel.ConfigureEditingContext(context))
            updateHistoryContext();
    }

    public void setActor(string mapKey, string? layerName, int? actorIndex, JsonObject? actorData)
        => viewModel.setActor(mapKey, layerName, actorIndex, actorData is null ? null : MapDocumentCodec.DecodeActor(actorData),
            PositionX.IsKeyboardFocusWithin || PositionY.IsKeyboardFocusWithin, ClassForm.IsKeyboardFocusWithin);

    public void setActors(string mapKey, IReadOnlyList<MapActorReference> actors, MapActorReference? primary, bool preserveDrafts = true)
        => viewModel.setActors(mapKey, actors, primary,
            preserveDrafts && (PositionX.IsKeyboardFocusWithin || PositionY.IsKeyboardFocusWithin),
            preserveDrafts && ClassForm.IsKeyboardFocusWithin);

    public void setLayerEditable(bool editable) => viewModel.setLayerEditable(editable);

    internal void ApplyActorDataChanged(MapPreviewChangedEventArgs args)
        => viewModel.ApplyActorDataChanged(args,
            PositionX.IsKeyboardFocusWithin || PositionY.IsKeyboardFocusWithin, ClassForm.IsKeyboardFocusWithin);

    public void refreshActorPosition()
        => viewModel.refreshActorPosition(PositionX.IsKeyboardFocusWithin || PositionY.IsKeyboardFocusWithin,
            ClassForm.IsKeyboardFocusWithin);

    private void updateHistoryContext()
    {
        ClassForm.HistoryGameData = viewModel.IsRuntime ? null : historyData;
        if (viewModel.IsRuntime)
        {
            HistoryMergeBehavior.Detach(TagEdit);
            HistoryMergeBehavior.Detach(PositionX);
            HistoryMergeBehavior.Detach(PositionY);
            HistoryMergeBehavior.DetachBoundary(this);
        }
        else if (historyData is not null)
        {
            HistoryMergeBehavior.Attach(TagEdit, historyData);
            HistoryMergeBehavior.Attach(PositionX, historyData);
            HistoryMergeBehavior.Attach(PositionY, historyData);
            HistoryMergeBehavior.AttachBoundary(this, historyData);
        }
    }

    private void updateHeader()
    {
        loading = true;
        IsEnabled = viewModel.HasSelection;
        NoSelectionLabel.IsVisible = !viewModel.HasSelection;
        TitleContainer.IsVisible = viewModel.HasSelection;
        ScrollArea.IsVisible = viewModel.HasSelection;
        if (!string.Equals(TagEdit.Text, viewModel.Tag, StringComparison.Ordinal))
            TagEdit.Text = viewModel.Tag;
        if (viewModel.HasProjectBlueprint && blueprintPreview is not null)
        {
            blueprintPreview.SetReference(viewModel.BlueprintReference);
            BlueprintPath.Content = blueprintPreview;
        }
        else
        {
            blueprintName.Text = viewModel.BlueprintReference;
            BlueprintPath.Content = blueprintName;
        }
        PositionX.Maximum = viewModel.MaximumX;
        PositionY.Maximum = viewModel.MaximumY;
        PositionX.PlaceholderText = viewModel.IsPositionXMixed ? LocaleService.Get("MULTIPLE_CHOICES") : null;
        PositionY.PlaceholderText = viewModel.IsPositionYMixed ? LocaleService.Get("MULTIPLE_CHOICES") : null;
        PositionX.Value = viewModel.IsPositionXMixed ? null : viewModel.PositionX;
        PositionY.Value = viewModel.IsPositionYMixed ? null : viewModel.PositionY;
        loading = false;
    }

    private void updateEditableState()
    {
        if (viewModel.CanEdit && !viewModel.IsRuntime && !viewModel.IsMultipleSelection)
            EditorInputs.ApplyEditable(TagEdit);
        else
            EditorInputs.ApplyReadOnly(TagEdit);
        PositionX.IsReadOnly = !viewModel.CanMove;
        PositionY.IsReadOnly = !viewModel.CanMove;
        PositionX.Focusable = viewModel.CanMove;
        PositionY.Focusable = viewModel.CanMove;
        bool unlockComponent = ClassForm.IsReadOnly && viewModel.CanEdit && ClassForm.ComponentName is not null;
        ClassForm.IsReadOnly = !viewModel.CanEdit;
        if (unlockComponent)
            ClassForm.RefreshEditors();
        BlueprintOpenButton.IsEnabled = viewModel.HasProjectBlueprint;
        BlueprintLocateButton.IsEnabled = viewModel.HasProjectBlueprint;
        LayerReadOnlyLabel.IsVisible = viewModel.HasSelection && !viewModel.CanEdit;
        ResetAllButton.IsVisible = !viewModel.IsRuntime;
        ClassSeparator.IsVisible = viewModel.ClassDetailVisible;
        ClassTitleContainer.IsVisible = viewModel.ClassDetailVisible;
        ComponentPanel.IsVisible = viewModel.ClassDetailVisible && viewModel.SupportsComponents;
        ClassForm.IsVisible = viewModel.ClassDetailVisible;
        updateResetActions();
    }

    private void updateClassFields()
    {
        loading = true;
        materialDraft = null;
        resetButtons.Clear();
        ComponentPanel.SetComponents(viewModel.Components, viewModel.SelectedComponentName, ClassForm.ProjectDirectory);
        ClassForm.ComponentName = viewModel.SelectedComponentName;
        ClassForm.RuntimeList = viewModel.IsRuntime ? viewModel.RuntimeList : null;
        ClassForm.SurfaceActionFactory = viewModel.IsRuntime ? null : createResetAction;
        if (viewModel.FormFields.Count == 0)
            ClassForm.Clear();
        else
            ClassForm.SetFields(viewModel.FormFields);
        loading = false;
    }

    private void updateClassFieldValues()
    {
        loading = true;
        bool updated = ClassForm.TryUpdateFieldValues(viewModel.FormFields);
        loading = false;
        if (!updated)
            updateClassFields();
    }

    private Control createResetAction(BlueprintVariableField field, string? member = null)
    {
        Button button = new()
        {
            Content = "↶",
            Width = 24,
            Height = 28,
            Padding = new Thickness(0),
            IsVisible = !viewModel.IsRuntime && viewModel.IsOverridden(field.Name, member),
            IsEnabled = viewModel.CanEdit && !viewModel.IsRuntime,
        };
        ToolTip.SetTip(button, LocaleService.Get("RESET_OVERRIDE"));
        button.Click += (_, _) => viewModel.resetOverride(field.Name, member);
        resetButtons[(field.Name, member)] = button;
        return button;
    }

    private void updateResetActions()
    {
        foreach (((string name, string? member), Button button) in resetButtons)
        {
            button.IsVisible = !viewModel.IsRuntime && viewModel.IsOverridden(name, member);
            button.IsEnabled = viewModel.CanEdit && !viewModel.IsRuntime;
        }
        ResetAllButton.IsEnabled = viewModel.CanEdit && !viewModel.IsRuntime && viewModel.HasOverrides;
    }

    private void onPositionChanged(object? sender, NumericUpDownValueChangedEventArgs args)
    {
        if (!loading && args.NewValue is decimal value)
            viewModel.SetPositionAxis(ReferenceEquals(sender, PositionX), decimal.ToInt32(value));
    }
}
