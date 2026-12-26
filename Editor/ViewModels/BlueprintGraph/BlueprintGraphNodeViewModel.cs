using Avalonia;
using Avalonia.Media;
using Ludork.Models;
using Ludork.Services;
using NodifyM.Avalonia.ViewModelBase;
using System;
using System.ComponentModel;
using System.Linq;

namespace Ludork.ViewModels.BlueprintGraph;

public sealed class BlueprintGraphNodeViewModel : NodeViewModelBase, IDisposable
{
    private readonly BlueprintGraphDocument document;
    private readonly Func<bool> isReadOnly;
    private bool restoringLocation;
    private int traceIntensity;

    public BlueprintGraphNodeViewModel(
        BlueprintGraphNode model,
        BlueprintGraphDocument document,
        Func<bool> isReadOnly)
    {
        Model = model;
        this.document = document;
        this.isReadOnly = isReadOnly;
        Title = model.Title;
        if (!model.IsVirtual)
        {
            (string key, string prefix, string? explicitName) = BlueprintNodeDisplayText.GetGraphParts(
                model.NodeFunction,
                model.ExplicitDisplayName);
            DisplayKey = key;
            DisplayPrefix = prefix;
            ExplicitDisplayName = explicitName;
        }
        Location = new Point(model.X, model.Y);
        PropertyChanged += onViewModelPropertyChanged;
        if (model.IsEntry)
            document.EntryConnectionChanged += onDocumentChanged;
    }

    public BlueprintGraphNode Model { get; }
    public string? DisplayKey { get; }
    public string? DisplayPrefix { get; }
    public string? ExplicitDisplayName { get; }
    public bool UsePlainTextInputs { get; internal set; }
    public bool IsInactiveEntry => Model.IsEntry && !document.HasEntryConnection;
    public double NodeOpacity => IsInactiveEntry ? 0.5 : 1;
    public string EntryNotice => LocaleService.Get(document.InheritsEvents
        ? "BLUEPRINT_EVENT_INACTIVE_INHERITED" : "BLUEPRINT_EVENT_INACTIVE");
    public bool IsUnresolved => !Model.IsResolved;
    public bool HasBreakpoint { get; private set; }
    public bool IsBreakpointEnabled { get; private set; }
    public string? BreakpointHint => HasBreakpoint
        ? LocaleService.Get(IsBreakpointEnabled ? "BP_DEBUG_BREAKPOINT" : "BP_DEBUG_DISABLED") : null;
    public bool IsCurrentNode { get; private set; }
    public bool IsDebugPosition { get; private set; }
    public IBrush DebugArrow => EditorTheme.Brush(IsCurrentNode ? "Warning" : "AccentHover");

    internal void SetBreakpoint(BlueprintBreakpoint? breakpoint)
    {
        bool visible = breakpoint?.Bound == true;
        bool enabled = visible && breakpoint?.Enabled == true;
        if (HasBreakpoint == visible && IsBreakpointEnabled == enabled)
            return;
        HasBreakpoint = visible;
        IsBreakpointEnabled = enabled;
        OnPropertyChanged(nameof(HasBreakpoint));
        OnPropertyChanged(nameof(IsBreakpointEnabled));
        OnPropertyChanged(nameof(BreakpointHint));
    }

    internal void SetDebugPosition(bool current, bool selected)
    {
        IsCurrentNode = current;
        IsDebugPosition = current || selected;
        OnPropertyChanged(nameof(IsCurrentNode));
        OnPropertyChanged(nameof(IsDebugPosition));
        OnPropertyChanged(nameof(DebugArrow));
        OnPropertyChanged(nameof(HeaderBrush));
    }

    internal void Highlight(int intensity)
    {
        if (traceIntensity == intensity)
            return;
        traceIntensity = intensity;
        if (!IsDebugPosition)
            OnPropertyChanged(nameof(HeaderBrush));
    }

    public string ToolTip => Model.IsResolved
        ? string.IsNullOrWhiteSpace(Model.Description)
            ? Model.NodeFunction
            : $"{Model.NodeFunction}\n\n{Model.Description}"
        : string.IsNullOrWhiteSpace(Model.Description)
            ? $"{Model.NodeFunction}\n{LocaleService.Get("NODE_UNRESOLVED")}"
            : $"{Model.NodeFunction}\n\n{Model.Description}\n\n{LocaleService.Get("NODE_UNRESOLVED")}";
    public IBrush HeaderBrush => IsDebugPosition
        ? EditorTheme.Brush(IsCurrentNode ? "WarningMuted" : "AccentMuted")
        : BlueprintGraphBrushes.TraceHeader(header, traceIntensity);
    private IBrush header => Model.IsEntry
        ? BlueprintGraphBrushes.EventHeader
        : Model.IsResolved && Model.NodeFunction.StartsWith("super.", StringComparison.Ordinal)
            ? BlueprintGraphBrushes.ParentHeader
        : Model.IsVirtual
        ? BlueprintGraphBrushes.VirtualHeader
        : Model.IsResolved
            ? BlueprintGraphBrushes.ResolvedHeader
            : BlueprintGraphBrushes.UnresolvedHeader;

    public void Dispose()
    {
        PropertyChanged -= onViewModelPropertyChanged;
        if (Model.IsEntry)
            document.EntryConnectionChanged -= onDocumentChanged;
    }

    public void RefreshReadOnly()
    {
        if (isReadOnly() || Model.IsVirtual)
            restoreLocation();
    }

    internal void SetLayoutLocation(Point location)
    {
        Model.X = location.X;
        Model.Y = location.Y;
        Location = location;
    }

    private void onViewModelPropertyChanged(object? sender, PropertyChangedEventArgs args)
    {
        if (!string.Equals(args.PropertyName, nameof(Location), StringComparison.Ordinal))
            return;
        if (isReadOnly() || Model.IsVirtual)
        {
            restoreLocation();
            return;
        }
        if (Location.X.Equals(Model.X) && Location.Y.Equals(Model.Y))
            return;
        Model.X = Location.X;
        Model.Y = Location.Y;
        document.NotifyChanged();
    }

    private void restoreLocation()
    {
        if (restoringLocation
            || Math.Abs(Location.X - Model.X) < double.Epsilon
                && Math.Abs(Location.Y - Model.Y) < double.Epsilon)
        {
            return;
        }
        restoringLocation = true;
        Location = new Point(Model.X, Model.Y);
        restoringLocation = false;
    }

    private void onDocumentChanged(object? sender, EventArgs args)
    {
        if (!Model.IsEntry)
            return;
        OnPropertyChanged(nameof(IsInactiveEntry));
        OnPropertyChanged(nameof(NodeOpacity));
    }
}
