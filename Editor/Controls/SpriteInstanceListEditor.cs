using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Controls.Templates;
using Avalonia.Data;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Threading;
using Avalonia.VisualTree;
using CommunityToolkit.Mvvm.ComponentModel;
using Ludork.Models;
using Ludork.Services;
using Ludork.Views.Utils;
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
    private readonly Action<JsonArray>? commit;
    private readonly ObservableCollection<Row> rows = [];
    private readonly ListBox list = new() { Focusable = true };
    private readonly TextBlock count = new() { VerticalAlignment = VerticalAlignment.Center };
    private readonly TextBlock empty = new()
    {
        Text = LocaleService.Get("SPRITE_INSTANCES_EMPTY"),
        TextWrapping = TextWrapping.Wrap,
        VerticalAlignment = VerticalAlignment.Center,
        Foreground = EditorTheme.Brush("TextMuted"),
    };

    public SpriteInstanceListEditor(BlueprintVariableField field, BlueprintVariableForm component, JsonNode? texture,
        Action<JsonArray>? commit = null)
    {
        this.field = field;
        this.commit = commit;
        detail = new BlueprintVariableForm
        {
            AssetsDirectory = component.AssetsDirectory,
            ProjectDirectory = component.ProjectDirectory,
            CellSize = component.CellSize,
            IsReadOnly = component.IsReadOnly || field.IsReadOnly,
            ResourcePreviews = component.ResourcePreviews,
            HistoryGameData = component.HistoryGameData,
            UseWholeTextureDefault = true,
        };
        SetTexture(texture);
        detail.ValueChanged += (_, args) =>
        {
            if (list.SelectedItem is not Row { Value: JsonObject record } row)
                return;
            record[args.Name] = args.Value?.DeepClone();
            row.Refresh();
            changed();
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
        AddHandler(PointerPressedEvent, (_, args) =>
        {
            if (args.Source is Visual source && !detail.IsVisualAncestorOf(source) && !detail.CanSwitchFields())
                args.Handled = true;
        }, RoutingStrategies.Tunnel);
        if (!detail.IsReadOnly)
        {
            list.AddHandler(ContextRequestedEvent, onContextRequested, RoutingStrategies.Tunnel);
            list.KeyDown += onListKeyDown;
            list.DetachedFromVisualTree += (_, _) =>
            {
                list.ContextMenu?.Close();
                list.ContextMenu = null;
            };
        }
        Button add = new()
        {
            Content = LocaleService.Get("SPRITE_INSTANCE_ADD"),
            HorizontalAlignment = HorizontalAlignment.Right,
            IsEnabled = !detail.IsReadOnly,
        };
        add.Click += (_, _) =>
        {
            if (canEditList())
                insert(rows.Count);
        };
        Grid header = new() { ColumnDefinitions = new ColumnDefinitions("*,Auto"), Children = { count, add } };
        SetColumn(add, 1);
        Grid body = new() { Children = { list, detail, empty } };
        if (commit is null)
        {
            body.ColumnDefinitions = new ColumnDefinitions("200,*");
            body.ColumnSpacing = 12;
            SetColumn(detail, 1);
            SetColumn(empty, 1);
            Height = 334;
        }
        else
        {
            list.MinHeight = EditorInputs.FieldMinHeight;
            list.MaxHeight = EditorInputs.FieldMinHeight * 5;
            body.RowDefinitions = new RowDefinitions("Auto,Auto");
            body.RowSpacing = 6;
            SetRow(detail, 1);
            SetRow(empty, 1);
        }
        RowDefinitions = new RowDefinitions("Auto,*");
        RowSpacing = 6;
        Children.Add(header);
        Children.Add(body);
        SetRow(body, 1);
        refreshOrder(0, 0, false);
    }

    public bool HasChanges { get; private set; }
    internal BlueprintVariableForm Detail => detail;
    public JsonArray Snapshot() => new(rows.Select(row => row.Value?.DeepClone()).ToArray());
    public void SetTexture(JsonNode? texture) => detail.SetDependencyValue("texture", texture);
    public void Dispose() => detail.Dispose();

    private void changed()
    {
        HasChanges = true;
        commit?.Invoke(Snapshot());
    }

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
        detail.SetFields(ItemFields(field, record, detail.ResourcePreviews?.IsNode != true));
    }

    internal static BlueprintVariableField[] ItemFields(BlueprintVariableField field, JsonObject record, bool useAtlas)
        => field.Fields.Select(definition =>
        {
            BlueprintVariableField child = definition.Clone();
            if (record.TryGetPropertyValue(child.Name, out JsonNode? value))
                child.Value = value?.DeepClone();
            child.DisplayValue = null;
            if (child.Name == "textureRect" && useAtlas)
                child.Meta["RectRangeVars"] = "texture";
            return child;
        }).ToArray();

    private void refreshOrder(int first, int selected, bool restoreFocus = true)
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
        if (restoreFocus)
        {
            list.Focus();
            Dispatcher.UIThread.Post(() =>
            {
                if (list.SelectedIndex >= 0 && TopLevel.GetTopLevel(list) is TopLevel host
                    && (list.IsKeyboardFocusWithin || host.FocusManager?.GetFocusedElement() is null))
                    list.ContainerFromIndex(list.SelectedIndex)?.Focus();
            }, DispatcherPriority.Loaded);
        }
    }

    private void insert(int index, Row? source = null)
    {
        JsonNode? instance = source is not null ? source.Value?.DeepClone() : new JsonObject(field.Fields.Select(child =>
            new KeyValuePair<string, JsonNode?>(child.Name,
                (child.Value ?? child.DefaultValue)?.DeepClone())));
        rows.Insert(index, new Row(index, instance));
        refreshOrder(index, index);
        changed();
    }

    private void remove(int index)
    {
        rows.RemoveAt(index);
        refreshOrder(index, index);
        changed();
    }

    private void move(int index, int offset)
    {
        rows.Move(index, index + offset);
        refreshOrder(Math.Min(index, index + offset), index + offset);
        changed();
    }

    private bool canEditList() => IsEffectivelyEnabled && !field.IsReadOnly && !detail.IsReadOnly
        && TopLevel.GetTopLevel(list) is not null && detail.CanSwitchFields();

    private void onListKeyDown(object? sender, KeyEventArgs args)
    {
        if (!list.IsKeyboardFocusWithin || !canEditList())
            return;
        int index = list.SelectedIndex;
        if (args.Key == Key.Insert && args.KeyModifiers == KeyModifiers.None)
            insert(rows.Count);
        else if (index >= 0 && args.Key is Key.Delete or Key.Back && args.KeyModifiers == KeyModifiers.None)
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
        args.Handled = true;
        if (!pointer && !list.IsKeyboardFocusWithin || !canEditList())
            return;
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
            item.Click += (_, _) =>
            {
                if (canEditList())
                    action();
            };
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
            PlacementTarget = !pointer && index >= 0 ? list.ContainerFromIndex(index) ?? list : list,
        };
        list.ContextMenu = menu;
        menu.Open(list);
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
