using Ludork.Services;
using Avalonia.Media;
using Ludork.Models;
using NodifyM.Avalonia.ViewModelBase;

namespace Ludork.ViewModels.BlueprintGraph;

public sealed class BlueprintGraphConnectionViewModel : ConnectionViewModelBase
{
    private readonly BlueprintGraphEditorViewModel editor;
    private int traceIntensity;

    public BlueprintGraphConnectionViewModel(
        BlueprintGraphEditorViewModel editor,
        BlueprintGraphConnection model,
        BlueprintGraphPortViewModel source,
        BlueprintGraphPortViewModel target) : base(editor, source, target)
    {
        this.editor = editor;
        Model = model;
        IsTypeCompatible = editor.Document.ArePortTypesCompatible(source.Model, target.Model);
        Diagnostic = IsTypeCompatible ? null : $"Cannot connect {source.Model.TypeName} to {target.Model.TypeName}";
    }

    public BlueprintGraphConnection Model { get; }
    public bool IsTypeCompatible { get; }
    public string? Diagnostic { get; }
    public IBrush Stroke => !IsTypeCompatible ? Ludork.Services.EditorTheme.Brush("Error") : Model.Kind == BlueprintGraphPortKind.Exec
        ? BlueprintGraphBrushes.Trace(traceIntensity)
        : BlueprintGraphBrushes.Parameter;
    public double StrokeWidth => 3 + 3d * traceIntensity / BlueprintGraphBrushes.FadeSteps;

    internal void Highlight(int intensity)
    {
        if (traceIntensity == intensity)
            return;
        traceIntensity = intensity;
        OnPropertyChanged(nameof(Stroke));
        OnPropertyChanged(nameof(StrokeWidth));
    }

    public override void DisconnectConnection(ConnectionViewModelBase connection)
    {
        editor.RemoveConnection(this);
    }
}
