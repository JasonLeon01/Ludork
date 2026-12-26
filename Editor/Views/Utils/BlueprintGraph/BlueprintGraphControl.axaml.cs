using Ludork.ViewModels.BlueprintGraph;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Markup.Xaml;
using Avalonia.Threading;
using Avalonia.VisualTree;
using Ludork.Models;
using Ludork.Plugin.Avalonia;
using Ludork.Services;
using Ludork.Views.Utils;
using NodifyM.Avalonia.Controls;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Views.Utils.BlueprintGraph;

public sealed partial class BlueprintGraphControl : UserControl, IDisposable
{
    private readonly BlueprintGraphEditorViewModel viewModel;
    private readonly DispatcherTimer changeTimer;
    private readonly NodifyEditor editor;
    private readonly EditorZoomInput zoomInput = new();
    private Point pointerViewportPoint;
    private bool hasPendingChange;
    private bool parameterFlushScheduled;
    private long parameterFlushVersion;
    private long graphPointerVersion;
    private bool viewportInitialized;
    private ViewState? pendingViewState;
    private bool pickerOpen;
    private bool disposed;
    private bool dropCanceled;
    private readonly BlueprintNodePickerIndexCache pickerIndexes;
    private readonly BlueprintNodeSearchService? nodeSearch;
    private readonly ProjectDataStore gameData;
    private CancellationTokenSource? pickerCancellation;

    public BlueprintGraphControl()
    {
        AvaloniaXamlLoader.Load(this);
        editor = this.FindControl<NodifyEditor>("Editor")
            ?? throw new InvalidOperationException("Blueprint graph editor was not created.");
        viewModel = null!;
        pickerIndexes = null!;
        gameData = null!;
        changeTimer = new DispatcherTimer
        {
            Interval = TimeSpan.FromMilliseconds(180),
        };
        changeTimer.Tick += onChangeTimer;
        Loaded += onLoaded;
        AddHandler(PointerPressedEvent, onPointerPressed, RoutingStrategies.Tunnel);
        AddHandler(ContextRequestedEvent, onContextRequested, RoutingStrategies.Tunnel);
        AddHandler(PointerReleasedEvent, onPointerReleased, RoutingStrategies.Tunnel);
        AddHandler(PointerCaptureLostEvent, onGraphPointerCaptureLost, RoutingStrategies.Bubble, true);
        AddHandler(PointerMovedEvent, onPointerMoved, RoutingStrategies.Tunnel);
        AddHandler(PointerWheelChangedEvent, onPointerWheelChanged, RoutingStrategies.Tunnel);
        editor.PointerTouchPadGestureMagnify += onPointerTouchPadGestureMagnify;
        EditorZoomInput.BindReset(this, () =>
        {
            editor.ZoomCenter = RelativePoint.Center;
            editor.Zoom = 1;
        });
        AddHandler(KeyDownEvent, onKeyDown, RoutingStrategies.Tunnel);
    }

    public BlueprintGraphControl(
        ProjectDataStore gameData,
        BlueprintGraphDocument document,
        IReadOnlyList<BlueprintGraphNodeDefinition> definitions,
        BlueprintVariableFieldBuilder fieldBuilder,
        BlueprintNodeParameterEditorFactory parameterEditorFactory,
        IGameVariableCatalog gameVariables,
        string assetsDirectory,
        int cellSize,
        bool isReadOnly,
        BlueprintNodePickerIndexCache pickerIndexes) : this()
    {
        this.gameData = gameData;
        this.pickerIndexes = pickerIndexes;
        nodeSearch = gameData.BlueprintNodeSearch;
        ParameterContext = new BlueprintGraphParameterContext(gameData, parameterEditorFactory, gameVariables, assetsDirectory, cellSize);
        viewModel = new BlueprintGraphEditorViewModel(
            document,
            definitions,
            fieldBuilder,
            isReadOnly,
            nodeSearch?.IsCurrent == true ? nodeSearch.Types : null);
        DataContext = viewModel;
        editor.IsEnabled = false;
        editor.PropertyChanged += onViewportPropertyChanged;
        SizeChanged += onGraphSizeChanged;
        document.Changed += onDocumentChanged;
        viewModel.ParameterEdited += onParameterEdited;
        viewModel.InputDraftChanged += onInputDraftChanged;
        viewModel.BlueprintPendingConnection.EmptyDropRequested += onEmptyDropRequested;
        if (nodeSearch is not null)
        {
            nodeSearch.Invalidated += onSearchInvalidated;
            nodeSearch.Changed += onSearchChanged;
        }
        LocaleService.LanguageChanged += onLanguageChanged;
        pickerIndexes.Get(definitions, nodeSearch);
        updateSearchError();
    }

    internal BlueprintGraphParameterContext? ParameterContext { get; }
    internal EditorDocument? ResourceDocument { get; set; }

    public event EventHandler? GraphChanged;
    public event EventHandler? InputDraftChanged;

    public IReadOnlyList<string> GetInputErrors() => viewModel.GetInputErrors();

    public static IEnumerable<string> GetInputErrors(string graphName, ViewState state, JsonArray nodes)
    {
        return BlueprintNodeInputState.Match(state.InputStates, nodes).SelectMany(match => match.State.Drafts
            .Where(entry => entry.Value.Error is not null && entry.Value.ParameterIndex is int parameterIndex
                && JsonNode.DeepEquals(entry.Value.Value, (nodes[match.Index]?["params"] as JsonArray)?.ElementAtOrDefault(parameterIndex)))
            .Select(entry => $"{graphName} / {match.Index + 1}: {match.State.Node["nodeFunction"]} / {entry.Key}: {entry.Value.Error}"));
    }

    private void onInputDraftChanged(object? sender, EventArgs args) => InputDraftChanged?.Invoke(this, EventArgs.Empty);

    public BlueprintGraphDocument Document => viewModel.Document;

    public sealed record ViewState(double Zoom, double OffsetX, double OffsetY,
        IReadOnlyList<(int? Index, string NodeFunction, string? ExternalKey)> Selection)
    {
        public IReadOnlyList<BlueprintNodeInputState> InputStates { get; init; } = [];
    }

    public ViewState CaptureViewState()
    {
        if (pendingViewState is not null)
        {
            if (!visualsInitialized)
                return pendingViewState;
            return pendingViewState with { InputStates = viewModel.CaptureInputStates() };
        }
        Dictionary<Guid, int> indexes = viewModel.Document.Nodes.Where(node => !node.IsVirtual)
            .Select((node, index) => (node.Id, Index: index)).ToDictionary(entry => entry.Id, entry => entry.Index);
        return new ViewState(editor.Zoom, editor.OffsetX, editor.OffsetY,
            viewModel.SelectedNodes.OfType<BlueprintGraphNodeViewModel>()
                .Select(node => (indexes.TryGetValue(node.Model.Id, out int index) ? (int?)index : null,
                    node.Model.NodeFunction, node.Model.ExternalKey)).ToArray())
        {
            InputStates = viewModel.CaptureInputStates(),
        };
    }

    public void RestoreViewState(ViewState state)
    {
        if (!visualsInitialized)
        {
            pendingViewState = state;
            return;
        }
        viewModel.RestoreInputStates(state.InputStates);
        if (!viewportInitialized)
        {
            pendingViewState = state;
            return;
        }
        editor.Zoom = state.Zoom;
        editor.OffsetX = state.OffsetX;
        editor.OffsetY = state.OffsetY;
        editor.ViewTranslateTransform.X = state.OffsetX;
        editor.ViewTranslateTransform.Y = state.OffsetY;
        viewModel.SelectedNodes.Clear();
        HashSet<(int? Index, string NodeFunction, string? ExternalKey)> selection = state.Selection.ToHashSet();
        foreach (BlueprintGraphNodeViewModel node in viewModel.Nodes.OfType<BlueprintGraphNodeViewModel>())
        {
            if (selection.Contains((node.Model.OriginalIndex, node.Model.NodeFunction, node.Model.ExternalKey)))
                viewModel.SelectedNodes.Add(node);
        }
    }

    public void OrganizeLayout()
    {
        if (!visualsInitialized || viewModel.IsReadOnly)
            return;
        viewModel.OrganizeLayout();
        Dispatcher.UIThread.Post(refreshOrganizedLayout, DispatcherPriority.Loaded);
    }

    public void SetReadOnly(bool value)
    {
        if (value)
            pickerCancellation?.Cancel();
        viewModel.SetReadOnly(value);
    }

    public void FlushPendingChanges()
    {
        parameterFlushVersion++;
        parameterFlushScheduled = false;
        long gesture = graphGesture;
        graphGesture = 0;
        if (!hasPendingChange)
        {
            if (gesture != 0)
                gameData.EndHistoryGesture(gesture);
            return;
        }
        changeTimer.Stop();
        hasPendingChange = false;
        using IDisposable? mapping = debug?.TrackIndices(debugGraph, Document);
        GraphChanged?.Invoke(this, EventArgs.Empty);
        if (gesture != 0)
            gameData.EndHistoryGesture(gesture);
    }

    public void DiscardPendingChanges()
    {
        changeTimer.Stop();
        hasPendingChange = false;
        parameterFlushVersion++;
        parameterFlushScheduled = false;
        graphPointer = null;
        Document.AcceptChanges();
    }

    internal void SynchronizeParameters(JsonObject eventGraph, IReadOnlyList<int> nodeIndices)
    {
        foreach (int index in nodeIndices)
            if (eventGraph["nodes"] is JsonArray nodes && index >= 0 && index < nodes.Count
                && nodes[index]?["params"] is JsonArray parameters)
                viewModel.SynchronizeParameters(index, parameters);
    }

    public void Dispose()
    {
        if (disposed)
            return;
        disposed = true;
        releaseDebugger();
        visualLifetime.Cancel();
        pickerCancellation?.Cancel();
        viewModel.BlueprintPendingConnection.ClearPickerPreview();
        FlushPendingChanges();
        changeTimer.Stop();
        Loaded -= onLoaded;
        Document.Changed -= onDocumentChanged;
        viewModel.ParameterEdited -= onParameterEdited;
        viewModel.InputDraftChanged -= onInputDraftChanged;
        viewModel.BlueprintPendingConnection.EmptyDropRequested -= onEmptyDropRequested;
        if (nodeSearch is not null)
        {
            nodeSearch.Invalidated -= onSearchInvalidated;
            nodeSearch.Changed -= onSearchChanged;
        }
        LocaleService.LanguageChanged -= onLanguageChanged;
        RemoveHandler(PointerPressedEvent, onPointerPressed);
        RemoveHandler(ContextRequestedEvent, onContextRequested);
        RemoveHandler(PointerReleasedEvent, onPointerReleased);
        RemoveHandler(PointerCaptureLostEvent, onGraphPointerCaptureLost);
        RemoveHandler(PointerMovedEvent, onPointerMoved);
        RemoveHandler(PointerWheelChangedEvent, onPointerWheelChanged);
        editor.PointerTouchPadGestureMagnify -= onPointerTouchPadGestureMagnify;
        editor.PropertyChanged -= onViewportPropertyChanged;
        SizeChanged -= onGraphSizeChanged;
        if (graphWindow is not null)
            graphWindow.Deactivated -= onGraphDeactivated;
        RemoveHandler(KeyDownEvent, onKeyDown);
        foreach (BlueprintGraphNodeViewModel node in viewModel.Nodes.OfType<BlueprintGraphNodeViewModel>())
        {
            foreach (BlueprintGraphPortViewModel port in node.Input
                .Concat(node.Output)
                .OfType<BlueprintGraphPortViewModel>())
            {
                port.Dispose();
            }
            node.Dispose();
        }
        parameterEditors.Clear();
        pendingParameterEditors.Clear();
        visualLifetime.Dispose();
    }

    private void onDocumentChanged(object? sender, EventArgs args)
    {
        if (graphPointer is not null && !gameData.IsHistoryGestureActive(graphGesture))
            graphGesture = gameData.BeginHistoryGesture(FlushPendingChanges);
        hasPendingChange = true;
        changeTimer.Stop();
        if (graphGesture != 0 && ResourceDocument is EditorDocument resource)
            gameData.MarkHistoryGestureChanged(graphGesture, resource);
        if (graphGesture == 0)
            changeTimer.Start();
    }

    private void onParameterEdited(object? sender, EventArgs args)
    {
        long gesture = gameData.Documents.ActiveGestureId;
        if (gesture != 0)
        {
            gameData.SetHistoryGestureFlush(gesture, FlushPendingChanges);
            if (ResourceDocument is EditorDocument resource)
                gameData.MarkHistoryGestureChanged(gesture, resource);
        }
        if (parameterFlushScheduled)
            return;
        parameterFlushScheduled = true;
        long version = parameterFlushVersion;
        Dispatcher.UIThread.Post(() =>
        {
            if (!disposed && version == parameterFlushVersion)
                FlushPendingChanges();
        }, DispatcherPriority.Input);
    }

    private void onLoaded(object? sender, RoutedEventArgs args)
    {
        initializeLoadedGraph();
        if (graphWindow is null && TopLevel.GetTopLevel(this) is Window window)
        {
            graphWindow = window;
            window.Deactivated += onGraphDeactivated;
        }
        if (viewportInitialized)
            return;
        Dispatcher.UIThread.Post(initializeViewport);
    }

    private void initializeViewport()
    {
        if (disposed || viewportInitialized)
            return;
        viewportInitialized = true;
        if (pendingViewState is ViewState state)
        {
            editor.Zoom = state.Zoom;
            editor.OffsetX = state.OffsetX;
            editor.OffsetY = state.OffsetY;
            editor.ViewTranslateTransform.X = state.OffsetX;
            editor.ViewTranslateTransform.Y = state.OffsetY;
            return;
        }
        editor.Zoom = 1;
        editor.OffsetX = 0;
        editor.OffsetY = 0;
        editor.ViewTranslateTransform.X = 0;
        editor.ViewTranslateTransform.Y = 0;
    }

    private void refreshOrganizedLayout()
    {
        if (disposed)
            return;
        editor.InvalidateMeasure();
        editor.InvalidateArrange();
        editor.UpdateLayout();
        foreach (Connector connector in editor.GetVisualDescendants().OfType<Connector>())
            connector.UpdateAnchor();
        fitOrganizedLayout();
    }

    private void fitOrganizedLayout()
    {
        BlueprintGraphNodeViewModel[] nodes = viewModel.Nodes
            .OfType<BlueprintGraphNodeViewModel>()
            .ToArray();
        if (nodes.Length == 0 || Bounds.Width <= 0 || Bounds.Height <= 0)
            return;
        double left = nodes.Min(node => node.Location.X);
        double top = nodes.Min(node => node.Location.Y - (node.Model.IsEntry ? 110 : 0));
        double right = nodes.Max(node => node.Location.X + 320);
        double bottom = nodes.Max(node => node.Location.Y + estimateNodeHeight(node.Model));
        const double padding = 48;
        double contentWidth = Math.Max(1, right - left);
        double contentHeight = Math.Max(1, bottom - top);
        double zoom = Math.Min(
            1,
            Math.Min(
                Math.Max(0.1, (Bounds.Width - padding * 2) / contentWidth),
                Math.Max(0.1, (Bounds.Height - padding * 2) / contentHeight)));
        editor.Zoom = zoom;
        editor.OffsetX = -left + padding / zoom;
        editor.OffsetY = -top + padding / zoom;
        editor.ViewTranslateTransform.X = editor.OffsetX;
        editor.ViewTranslateTransform.Y = editor.OffsetY;
    }

    private static double estimateNodeHeight(BlueprintGraphNode node)
    {
        return 120 + Math.Max(Math.Max(node.Inputs.Count, node.Outputs.Count), 1) * 34;
    }

    private void onChangeTimer(object? sender, EventArgs args)
    {
        FlushPendingChanges();
    }

    private void onPointerPressed(object? sender, PointerPressedEventArgs args)
    {
        followNode = null;
        if (!visualsInitialized)
            return;
        dropCanceled = false;
        Focus();
        pointerViewportPoint = args.GetPosition(this);
        if (args.GetCurrentPoint(this).Properties.IsLeftButtonPressed
            && findContextNode(args.Source) is BlueprintGraphNodeViewModel node)
        {
            if (viewModel.IsReadOnly)
            {
                selectContextNode(node);
                args.Handled = true;
                return;
            }
            if (node.Model.IsVirtual || isInputControl(args.Source))
                return;
            FlushPendingChanges();
            graphGesture = gameData.BeginHistoryGesture(FlushPendingChanges);
            graphPointer = args.Pointer;
            graphPointerVersion++;
        }
        if (args.GetCurrentPoint(this).Properties.IsRightButtonPressed)
            args.Handled = true;
    }

    private void onContextRequested(object? sender, ContextRequestedEventArgs args)
    {
        if (!visualsInitialized)
            return;
        Focus();
        if (args.TryGetPosition(this, out Point position))
            pointerViewportPoint = position;
        BlueprintGraphNodeViewModel? contextNode = findContextNode(args.Source);
        selectContextNode(contextNode);
        args.Handled = true;
        showContextMenu(contextNode, findContextPort(args.Source), getInsertionTarget());
    }

    private void onPointerReleased(object? sender, PointerReleasedEventArgs args)
    {
        pointerViewportPoint = args.GetPosition(this);
        if (ReferenceEquals(graphPointer, args.Pointer))
            scheduleFinishGraphGesture();
    }

    private void onPointerMoved(object? sender, PointerEventArgs args)
    {
        pointerViewportPoint = args.GetPosition(this);
    }

    private void onPointerWheelChanged(object? sender, PointerWheelEventArgs args)
    {
        followNode = null;
        pointerViewportPoint = args.GetPosition(this);
        if (!EditorZoomInput.IsMacOS)
            return;
        if (zoomInput.ShouldSuppressWheel())
        {
            args.Handled = true;
            return;
        }
        if (!EditorZoomInput.HasPrimaryModifier(args.KeyModifiers))
        {
            Vector screenTranslation =
                EditorZoomInput.GetPannedTranslation(default, args.Delta);
            double zoom = Math.Max(0.0001, editor.Zoom);
            Vector translation = new(
                editor.OffsetX + screenTranslation.X / zoom,
                editor.OffsetY + screenTranslation.Y / zoom);
            editor.OffsetX = translation.X;
            editor.OffsetY = translation.Y;
            editor.ViewTranslateTransform.X = translation.X;
            editor.ViewTranslateTransform.Y = translation.Y;
            args.Handled = true;
            return;
        }
        if (args.Delta.Y == 0)
        {
            args.Handled = true;
            return;
        }
        Point position = args.GetPosition(editor);
        double factor = args.Delta.Y > 0 ? 1.1 : 0.9;
        applyZoom(position, factor);
        args.Handled = true;
    }

    private void onPointerTouchPadGestureMagnify(
        object? sender,
        PointerDeltaEventArgs args)
    {
        followNode = null;
        if (!EditorZoomInput.IsMacOS)
            return;
        pointerViewportPoint = args.GetPosition(this);
        zoomInput.MarkMagnify();
        applyZoom(
            args.GetPosition(editor),
            EditorZoomInput.GetMagnifyFactor(args.Delta.Y));
        args.Handled = true;
    }

    private void applyZoom(Point position, double factor)
    {
        editor.ZoomCenter = new RelativePoint(position, RelativeUnit.Absolute);
        editor.Zoom = EditorZoomInput.ScaleByFactor(
            editor.Zoom,
            factor,
            0.1,
            10);
    }

    private static BlueprintGraphNodeViewModel? findContextNode(object? source)
    {
        Control? sourceControl = source as Control;
        NodifyM.Avalonia.Controls.Node? nodeControl = sourceControl as NodifyM.Avalonia.Controls.Node
            ?? sourceControl?.GetVisualAncestors()
                .OfType<NodifyM.Avalonia.Controls.Node>()
                .FirstOrDefault();
        return nodeControl?.DataContext as BlueprintGraphNodeViewModel;
    }

    private void selectContextNode(BlueprintGraphNodeViewModel? node)
    {
        if (node is null || viewModel.SelectedNodes.Contains(node))
            return;
        viewModel.SelectedNodes.Clear();
        viewModel.SelectedNodes.Add(node);
    }

    private async void onKeyDown(object? sender, KeyEventArgs args)
    {
        if (!visualsInitialized)
            return;
        if (args.Key == Key.Escape && viewModel.BlueprintPendingConnection.Source is not null)
            dropCanceled = true;
        if (isInputControl(args.Source))
            return;
        if (args.Key == Key.F9 && args.KeyModifiers == KeyModifiers.None && toggleSelectedBreakpoint())
        {
            args.Handled = true;
            return;
        }
        if (args.KeyModifiers == KeyModifiers.None
            && args.Key is Key.Left or Key.Right or Key.Up or Key.Down)
        {
            if (viewModel.IsReadOnly)
                return;
            Vector delta = args.Key switch
            {
                Key.Left => new Vector(-1, 0),
                Key.Right => new Vector(1, 0),
                Key.Up => new Vector(0, -1),
                _ => new Vector(0, 1),
            };
            if (!viewModel.NudgeSelected(delta))
                return;
            args.Handled = true;
            return;
        }
        if (args.Key == Key.Delete)
        {
            if (viewModel.IsReadOnly)
                return;
            viewModel.DeleteSelected();
            args.Handled = true;
            return;
        }
        if (!EditorShortcuts.HasPrimaryModifier(args.KeyModifiers))
            return;
        if (args.Key == Key.N)
        {
            if (viewModel.IsReadOnly)
                return;
            await addNodeAsync(getInsertionTarget());
        }
        else if (args.Key == Key.A)
        {
            viewModel.SelectAllNodes();
        }
        else if (args.Key == Key.C)
        {
            viewModel.CopySelected();
        }
        else if (args.Key == Key.V)
        {
            if (viewModel.IsReadOnly)
                return;
            viewModel.Paste(getInsertionTarget().GraphPoint);
        }
        else if (args.Key == Key.D)
        {
            if (viewModel.IsReadOnly)
                return;
            viewModel.DuplicateSelected(getInsertionTarget().GraphPoint);
        }
        else
        {
            return;
        }
        args.Handled = true;
    }

    private void showContextMenu(
        BlueprintGraphNodeViewModel? contextNode,
        BlueprintGraphPortViewModel? contextPort,
        (Point GraphPoint, PixelPoint ScreenPoint) insertionTarget)
    {
        bool isBlank = contextNode is null;
        bool isRegularNode = contextNode is not null && !contextNode.Model.IsVirtual;
        ContextMenu menu = new();
        addDebugMenuItems(menu, contextNode, contextPort);
        if (viewModel.IsReadOnly)
        {
            if (menu.ItemCount > 0)
                menu.Open(editor);
            return;
        }
        if (menu.ItemCount > 0)
            menu.Items.Add(new Separator());
        MenuItem add = new()
        {
            Header = LocaleService.Get("ADD_NODE"),
            IsEnabled = !viewModel.IsReadOnly && isBlank && viewModel.Definitions.Count != 0,
        };
        add.Click += async (_, _) => await addNodeAsync(insertionTarget);
        menu.Items.Add(add);

        if (isRegularNode)
        {
            MenuItem plainInputs = new()
            {
                Header = LocaleService.Get(contextNode!.UsePlainTextInputs ? "BLUEPRINT_TYPED_INPUTS" : "BLUEPRINT_PLAIN_INPUTS"),
                IsEnabled = viewModel.CanTogglePlainTextInputs(contextNode),
            };
            plainInputs.Click += (_, _) => viewModel.TogglePlainTextInputs(contextNode);
            menu.Items.Add(plainInputs);
        }

        MenuItem disconnectInputs = new()
        {
            Header = LocaleService.Get("DISCONNECT_ALL_INPUTS"),
            IsEnabled = viewModel.CanDisconnectNode(contextNode, BlueprintGraphPortDirection.Input),
        };
        disconnectInputs.Click += (_, _) =>
        {
            if (contextNode is not null)
                viewModel.DisconnectNode(contextNode, BlueprintGraphPortDirection.Input);
        };
        menu.Items.Add(disconnectInputs);

        MenuItem disconnectOutputs = new()
        {
            Header = LocaleService.Get("DISCONNECT_ALL_OUTPUTS"),
            IsEnabled = viewModel.CanDisconnectNode(contextNode, BlueprintGraphPortDirection.Output),
        };
        disconnectOutputs.Click += (_, _) =>
        {
            if (contextNode is not null)
                viewModel.DisconnectNode(contextNode, BlueprintGraphPortDirection.Output);
        };
        menu.Items.Add(disconnectOutputs);

        MenuItem organize = new()
        {
            Header = LocaleService.Get("ORGANIZE_GRAPH"),
            IsEnabled = !viewModel.IsReadOnly,
        };
        organize.Click += (_, _) => OrganizeLayout();
        menu.Items.Add(organize);

        menu.Items.Add(new Separator());
        MenuItem copy = new()
        {
            Header = LocaleService.Get("COPY"),
            IsEnabled = isRegularNode && viewModel.CanCopySelected,
        };
        copy.Click += (_, _) => viewModel.CopySelected();
        menu.Items.Add(copy);
        MenuItem paste = new()
        {
            Header = LocaleService.Get("PASTE"),
            IsEnabled = !viewModel.IsReadOnly && isBlank && viewModel.CanPaste,
        };
        paste.Click += (_, _) => viewModel.Paste(insertionTarget.GraphPoint);
        menu.Items.Add(paste);
        MenuItem delete = new()
        {
            Header = LocaleService.Get("DELETE"),
            IsEnabled = !viewModel.IsReadOnly && isRegularNode && viewModel.CanDeleteSelected,
        };
        delete.Click += (_, _) => viewModel.DeleteSelected();
        menu.Items.Add(delete);
        menu.Open(editor);
    }

    private async Task addNodeAsync(
        (Point GraphPoint, PixelPoint ScreenPoint) insertionTarget,
        BlueprintGraphPortViewModel? source = null)
    {
        Window? owner = TopLevel.GetTopLevel(this) as Window;
        if (disposed || viewModel.IsReadOnly || owner is null || pickerOpen || nodeSearch?.IsCurrent != true
            || source is not null && !viewModel.ContainsPort(source))
            return;
        BlueprintNodePickerIndex? index = pickerIndexes.Get(viewModel.Definitions, nodeSearch);
        if (index is null)
            return;
        BlueprintNodePickerCandidates candidates = source is null ? index.All : index.QueryOutput(source.Model.Kind, source.Model.TypeName);
        if (candidates.Count == 0)
            return;
        FlushPendingChanges();
        pickerOpen = true;
        using CancellationTokenSource cancellation = new();
        pickerCancellation = cancellation;
        try
        {
            if (source is not null)
                viewModel.BlueprintPendingConnection.ShowPickerPreview(source, insertionTarget.GraphPoint);
            BlueprintNodePickerSelection? selected = await BlueprintNodePickerWindow.ShowAsync(
                owner, candidates, insertionTarget.ScreenPoint, source is null, cancellation.Token);
            if (disposed || cancellation.IsCancellationRequested || selected is null || viewModel.IsReadOnly)
                return;
            FlushPendingChanges();
            gameData.BreakHistoryGesture();
            if (source is null)
                viewModel.AddNode(selected.Definition, insertionTarget.GraphPoint);
            else
                viewModel.AddNodeAndConnect(selected, source, insertionTarget.GraphPoint);
            FlushPendingChanges();
            gameData.BreakHistoryGesture();
        }
        finally
        {
            viewModel.BlueprintPendingConnection.ClearPickerPreview();
            pickerCancellation = null;
            pickerOpen = false;
        }
    }

    private async void onEmptyDropRequested(BlueprintGraphPortViewModel source)
    {
        if (dropCanceled || !new Rect(Bounds.Size).Contains(pointerViewportPoint)
            || findContextNode(this.InputHitTest(pointerViewportPoint)) is not null)
            return;
        await addNodeAsync(getInsertionTarget(pointerViewportPoint), source);
    }

    private void onSearchInvalidated(object? sender, EventArgs args) => pickerCancellation?.Cancel();

    private void onLanguageChanged(object? sender, EventArgs args)
    {
        if (disposed)
            return;
        pickerCancellation?.Cancel();
        pickerIndexes.Get(viewModel.Definitions, nodeSearch);
        foreach (BlueprintGraphParameterEditor parameter in parameterEditors)
            parameter.InvalidateMeasuredSize();
    }

    private void onSearchChanged(object? sender, EventArgs args)
    {
        if (disposed)
            return;
        pickerCancellation?.Cancel();
        updateSearchError();
    }

    private void updateSearchError()
    {
        TextBlock error = this.FindControl<TextBlock>("SearchError")!;
        error.Text = nodeSearch?.Error;
        error.IsVisible = !string.IsNullOrEmpty(error.Text);
    }

    private (Point GraphPoint, PixelPoint ScreenPoint) getInsertionTarget(Point? dropPoint = null)
    {
        Point point = dropPoint ?? (editor.IsPointerOver ? pointerViewportPoint : new Rect(Bounds.Size).Center);
        return (GraphCoordinates.ToGraphPoint(this, editor, point), this.PointToScreen(point));
    }

    private static bool isInputControl(object? source)
    {
        for (Visual? current = source as Visual; current is not null && current is not NodifyEditor;
            current = current.GetVisualParent())
        {
            if (current is Control control && isInputControlType(control))
                return true;
        }
        return false;
    }

    private static bool isInputControlType(Control? control)
    {
        return control is TextBox
            or NumericUpDown
            or ComboBox
            or CheckBox
            or Slider
            or SearchableListPicker
            or SelectingItemsControl;
    }
}
