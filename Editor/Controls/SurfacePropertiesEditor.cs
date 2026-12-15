using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Media;
using Ludork.Models;
using Ludork.Services;
using System;
using System.Text.Json.Nodes;

namespace Ludork.Controls;

internal sealed class SurfacePropertiesEditor : StackPanel
{
    private readonly ProjectDataStore gameData;
    private readonly Action<JsonObject> changed;

    public SurfacePropertiesEditor(ProjectDataStore gameData, JsonNode? value, Action<JsonObject> changed)
    {
        this.gameData = gameData;
        this.changed = changed;
        Spacing = 8;
        populate(value as JsonObject);
    }

    public void Reset()
    {
        JsonObject defaults = new();
        populate(defaults);
        changed(defaults);
    }

    private void populate(JsonObject? surface)
    {
        Children.Clear();
        foreach ((string id, double initial, BlueprintVariableRange range) in SurfacePropertyFields.Fields)
        {
            Grid row = new() { ColumnDefinitions = new ColumnDefinitions("128,*"), ColumnSpacing = 12 };
            row.Children.Add(new TextBlock
            {
                Text = MaterialDisplayNames.Label(id, gameData.ProjectPath),
                TextWrapping = TextWrapping.Wrap,
                VerticalAlignment = VerticalAlignment.Center,
            });
            JsonObject descriptor = new()
            {
                ["type"] = "float",
                ["min"] = range.Minimum,
                ["max"] = range.Maximum,
                ["step"] = range.Step,
            };
            MaterialNumericEditor editor = new(gameData, descriptor, surface?[id] ?? JsonValue.Create(initial), (next, _) =>
            {
                surface = SurfacePropertyFields.EditOverride(surface, id, JsonScalar.Number(next) == initial ? null : next) ?? [];
                changed(surface);
            });
            Grid.SetColumn(editor, 1);
            row.Children.Add(editor);
            Children.Add(row);
        }
    }
}
