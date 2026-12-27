using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Controls.Templates;
using Avalonia.Data;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.VisualTree;
using CommunityToolkit.Mvvm.ComponentModel;
using Ludork.Models;
using Ludork.Services;
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Controls;

internal sealed class SpriteInstanceListEditor : Grid, IDisposable
{
    private readonly BlueprintVariableField field;
    private readonly BlueprintVariableForm detail;
    private readonly ObservableCollection<Row> rows = [];
    private readonly ListBox list = new();
    private readonly TextBlock count = new() { VerticalAlignment = VerticalAlignment.Center };
    private readonly TextBlock empty = new()
    {
        Text = LocaleService.Get("SPRITE_INSTANCES_EMPTY"),
        TextWrapping = TextWrapping.Wrap,
        VerticalAlignment = VerticalAlignment.Center,
        Foreground = EditorTheme.Brush("TextMuted"),
    };

    public SpriteInstanceListEditor(BlueprintVariableField field, BlueprintVariableForm component, JsonNode? texture)
    {
        this.field = field;
        detail = new BlueprintVariableForm
        {
            AssetsDirectory = component.AssetsDirectory,
            ProjectDirectory = component.ProjectDirectory,
            CellSize = component.CellSize,
            IsReadOnly = component.IsReadOnly,
            ResourcePreviews = component.ResourcePreviews,
            UseWholeTextureDefault = true,
        };
        SetTexture(texture);
        detail.ValueChanged += (_, args) =>
        {
            if (list.SelectedItem is not Row { Value: JsonObject record } row)
                return;
            record[args.Name] = args.Value?.DeepClone();
            row.Refresh();
            HasChanges = true;
        };

        if (field.Value is JsonArray instances)
            foreach (JsonNode? instance in instances)
                rows.Add(new Row(rows.Count, instance));
        list.ItemsSource = rows;
        list.ItemTemplate = new FuncDataTemplate<Row>((row, _) =>
        {
            TextBlock text = new() { TextTrimming = TextTrimming.CharacterEllipsis };
            text.Bind(TextBlock.TextProperty, new Binding(nameof(Row.Label)) { Source = row });
            return text;
        });
        list.SelectionChanged += (_, _) => showSelection();
        if (!component.IsReadOnly)
        {
            list.AddHandler(ContextRequestedEvent, onContextRequested, RoutingStrategies.Tunnel);
            list.KeyDown += onListKeyDown;
        }
        Button add = new()
        {
            Content = LocaleService.Get("SPRITE_INSTANCE_ADD"),
            HorizontalAlignment = HorizontalAlignment.Right,
            IsEnabled = !component.IsReadOnly,
        };
        add.Click += (_, _) => insert(rows.Count);
        Grid header = new() { ColumnDefinitions = new ColumnDefinitions("*,Auto"), Children = { count, add } };
        SetColumn(add, 1);
        Grid body = new()
        {
            ColumnDefinitions = new ColumnDefinitions("200,*"),
            ColumnSpacing = 12,
            Children = { list, detail, empty },
        };
        SetColumn(detail, 1);
        SetColumn(empty, 1);
        RowDefinitions = new RowDefinitions("Auto,*");
        RowSpacing = 6;
        Height = 334;
        Children.Add(header);
        Children.Add(body);
        SetRow(body, 1);
        refreshOrder(0, 0);
    }

    public bool HasChanges { get; private set; }
    public JsonArray Snapshot() => new(rows.Select(row => row.Value?.DeepClone()).ToArray());
    public void SetTexture(JsonNode? texture) => detail.SetDependencyValue("texture", texture);
    public void Dispose() => detail.Dispose();

    private void showSelection()
    {
        if (list.SelectedItem is not Row { Value: JsonObject record })
        {
            detail.SetFields([]);
            empty.Text = list.SelectedItem is Row row ? row.Value?.ToJsonString() ?? "null"
                : LocaleService.Get("SPRITE_INSTANCES_EMPTY");
            empty.IsVisible = true;
            return;
        }
        empty.IsVisible = false;
        detail.SetFields(field.Fields.Select(definition =>
        {
            BlueprintVariableField child = definition.Clone();
            if (record.TryGetPropertyValue(child.Name, out JsonNode? value))
                child.Value = value?.DeepClone();
            child.DisplayValue = null;
            if (child.Name == "textureRect" && detail.ResourcePreviews?.IsNode != true)
                child.Meta["RectRangeVars"] = "texture";
            return child;
        }));
    }

    private void refreshOrder(int first, int selected)
    {
        for (int index = first; index < rows.Count; index++)
            rows[index].SetIndex(index);
        count.Text = string.Format(LocaleService.Get("SPRITE_INSTANCES_COUNT"), rows.Count);
        int target = Math.Min(selected, rows.Count - 1);
        if (list.SelectedIndex != target)
            list.SelectedIndex = target;
        else
            showSelection();
        if (target >= 0)
            list.ScrollIntoView(target);
    }

    private void insert(int index, Row? source = null)
    {
        JsonNode? instance = source is not null ? source.Value?.DeepClone() : new JsonObject(field.Fields.Select(child =>
            new KeyValuePair<string, JsonNode?>(child.Name,
                (child.Value ?? child.DefaultValue)?.DeepClone())));
        rows.Insert(index, new Row(index, instance));
        HasChanges = true;
        refreshOrder(index, index);
    }

    private void remove(int index)
    {
        rows.RemoveAt(index);
        HasChanges = true;
        refreshOrder(index, index);
    }

    private void move(int index, int offset)
    {
        rows.Move(index, index + offset);
        HasChanges = true;
        refreshOrder(Math.Min(index, index + offset), index + offset);
    }

    private void onListKeyDown(object? sender, KeyEventArgs args)
    {
        int index = list.SelectedIndex;
        if (args.Key == Key.Insert && args.KeyModifiers == KeyModifiers.None)
            insert(rows.Count);
        else if (index >= 0 && args.Key == Key.Delete && args.KeyModifiers == KeyModifiers.None)
            remove(index);
        else if (index >= 0 && args.Key == Key.D && args.KeyModifiers is KeyModifiers.Control or KeyModifiers.Meta)
            insert(index + 1, rows[index]);
        else
            return;
        args.Handled = true;
    }

    private void onContextRequested(object? sender, ContextRequestedEventArgs args)
    {
        bool pointer = args.TryGetPosition(list, out Point point);
        int index = list.SelectedIndex;
        if (pointer)
        {
            Visual? hit = list.InputHitTest(point) as Visual;
            while (hit is not null && hit != list && hit is not ListBoxItem)
                hit = hit.GetVisualParent();
            index = hit is ListBoxItem item ? list.IndexFromContainer(item) : -1;
        }
        if (index >= 0)
            list.SelectedIndex = index;
        MenuItem command(string key, bool enabled, Action action)
        {
            MenuItem item = new() { Header = LocaleService.Get(key), IsEnabled = enabled };
            item.Click += (_, _) => action();
            return item;
        }
        ContextMenu menu = new()
        {
            ItemsSource = new[]
            {
                command("SPRITE_INSTANCE_ADD", true, () => insert(rows.Count)),
                command("DUPLICATE", index >= 0, () => insert(index + 1, rows[index])),
                command("MOVE_UP", index > 0, () => move(index, -1)),
                command("MOVE_DOWN", index >= 0 && index + 1 < rows.Count, () => move(index, 1)),
                command("DELETE", index >= 0, () => remove(index)),
            },
            Placement = pointer ? PlacementMode.Pointer : PlacementMode.Bottom,
        };
        list.ContextMenu = menu;
        menu.Open(!pointer && index >= 0 ? list.ContainerFromIndex(index) ?? list : list);
        args.Handled = true;
    }

    private sealed class Row(int index, JsonNode? value) : ObservableObject
    {
        private int order = index;
        public JsonNode? Value { get; } = value;
        public string Label => Value is not JsonObject record
            ? $"#{order + 1}    {Value?.ToJsonString() ?? "null"}"
            : record["position"] is JsonArray { Count: 2 } position
                ? $"#{order + 1}    ({position[0]}, {position[1]})"
                : $"#{order + 1}    (0, 0)";

        public void Refresh() => OnPropertyChanged(nameof(Label));

        public void SetIndex(int next)
        {
            if (order == next)
                return;
            order = next;
            Refresh();
        }
    }
}
