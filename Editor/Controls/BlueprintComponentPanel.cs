using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.VisualTree;
using Ludork.Models;
using Ludork.Plugin.Abstractions;
using Ludork.Services;
using Ludork.Views.Utils;
using System;
using System.Collections.Generic;
using System.Linq;

namespace Ludork.Controls;

public sealed class BlueprintComponentPanel : UserControl
{
    internal const double ComponentLabelWidth = 220;
    private readonly ListBox list = new()
    {
        MaxHeight = EditorInputs.FieldMinHeight * 6,
        SelectionMode = SelectionMode.Single,
        HorizontalAlignment = HorizontalAlignment.Stretch,
    };
    private bool updating;
    private string? selection;
    private (string Name, string Type)[] items = [];

    public BlueprintComponentPanel()
    {
        TextBlock label = BlueprintFieldGroup.Title(LocaleService.Get("COMPONENTS"));
        label.VerticalAlignment = VerticalAlignment.Center;
        Grid header = new()
        {
            ColumnDefinitions = new ColumnDefinitions("*,Auto"),
            ColumnSpacing = 8,
            Children = { label, AddButton },
        };
        Grid.SetColumn(AddButton, 1);
        Content = BlueprintFieldGroup.Create(header, list);
        Background = Brushes.Transparent;
        list.SelectionChanged += onSelectionChanged;
        AddHandler(PointerPressedEvent, onPointerPressed, RoutingStrategies.Tunnel);
    }

    internal Button AddButton { get; } = new()
    {
        Content = LocaleService.Get("ADD_COMPONENT"),
        Height = EditorInputs.FieldMinHeight,
        Padding = new Thickness(10, 0),
        IsVisible = false,
    };

    internal bool IsListFocused => list.IsKeyboardFocusWithin;
    internal Func<bool>? CanChangeSelection { get; set; }
    internal event Action<string?>? SelectionChanged;

    internal void SetComponents(IReadOnlyList<ResolvedBlueprintField> components, string? selectedName, string projectPath)
    {
        updating = true;
        selection = selectedName;
        if (list.ItemCount == 0 || !items.SequenceEqual(components.Select(field => (field.Name, field.Type.QualifiedName))))
        {
            items = components.Select(field => (field.Name, field.Type.QualifiedName)).ToArray();
            List<ListBoxItem> rows = [new() { Content = "Actor" }];
            foreach (ResolvedBlueprintField component in components)
            {
                TextBlock name = new()
                {
                    Text = component.Name,
                    MaxWidth = ComponentLabelWidth,
                    HorizontalAlignment = HorizontalAlignment.Left,
                    TextTrimming = TextTrimming.CharacterEllipsis,
                };
                TextBlock type = BlueprintFieldGroup.Title(DisplayName(component.Type, projectPath));
                type.VerticalAlignment = VerticalAlignment.Center;
                type.MaxWidth = ComponentLabelWidth;
                Grid.SetColumn(type, 1);
                Grid row = new()
                {
                    Margin = new Thickness(18, 0, 0, 0),
                    ColumnDefinitions = new ColumnDefinitions("*,Auto"),
                    ColumnSpacing = 12,
                    Children = { name, type },
                };
                ListBoxItem item = new() { Content = row, Tag = component.Name, HorizontalContentAlignment = HorizontalAlignment.Stretch };
                ToolTip.SetTip(item, $"{component.Name} ({component.Type.QualifiedName})");
                rows.Add(item);
            }
            list.ItemsSource = rows;
        }
        list.SelectedIndex = Array.FindIndex(items, item => item.Name == selection) + 1;
        updating = false;
    }

    internal static string DisplayName(LuaTypeReference type, string projectPath)
        => DisplayNameService.Resolve(DisplayNameKind.Label, type.TypeName, projectPath, EditorDisplayName.Format(type.TypeName));

    internal void FocusSelection()
    {
        list.ScrollIntoView(list.SelectedIndex);
        (list.ContainerFromIndex(list.SelectedIndex) ?? list).Focus();
    }

    internal string? ContextTarget(ContextRequestedEventArgs args)
    {
        if (!args.TryGetPosition(list, out _))
            return selection;
        ListBoxItem? target = args.Source as ListBoxItem ?? (args.Source as Visual)?.FindAncestorOfType<ListBoxItem>();
        if (target is null || !list.Items.Contains(target))
            return null;
        list.SelectedItem = target;
        return target.Tag as string;
    }

    private void onPointerPressed(object? sender, PointerPressedEventArgs args)
    {
        if (CanChangeSelection?.Invoke() == false)
            args.Handled = true;
    }

    private void onSelectionChanged(object? sender, SelectionChangedEventArgs args)
    {
        if (updating || list.SelectedItem is not ListBoxItem item || selection == (item.Tag as string))
            return;
        if (CanChangeSelection?.Invoke() == false)
        {
            list.SelectedIndex = Array.FindIndex(items, row => row.Name == selection) + 1;
            return;
        }
        selection = item.Tag as string;
        SelectionChanged?.Invoke(selection);
    }
}
