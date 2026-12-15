using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Media;
using Ludork.Controls;
using Ludork.Services;
using Ludork.Views.Utils;
using System.Text.Json.Nodes;

namespace Ludork.Views;

internal sealed class TileMaterialWindow : Window
{
    private readonly ProjectDataStore gameData;
    private readonly JsonObject instance;
    private readonly TextBox path = EditorInputs.CreateReadOnlyTextBox();
    private readonly Button clear = new() { Content = LocaleService.Get("CLEAR") };
    private readonly ContentControl parameters = new() { HorizontalContentAlignment = HorizontalAlignment.Stretch };

    public TileMaterialWindow(ProjectDataStore gameData, JsonObject instance)
    {
        this.gameData = gameData;
        this.instance = instance;
        Title = LocaleService.Get("EDIT_TILE_MATERIAL");
        Width = 520;
        Height = 530;
        MinWidth = 420;
        MinHeight = 310;
        WindowStartupLocation = WindowStartupLocation.CenterOwner;
        Background = EditorTheme.Brush("Background");
        EditorWindowIcon.Apply(this);

        Grid layout = new() { RowDefinitions = new RowDefinitions("*,Auto"), RowSpacing = 16, Margin = new Thickness(16) };
        StackPanel body = new() { Spacing = 12, Margin = new Thickness(0, 0, 12, 0) };
        body.Children.Add(new TextBlock { Text = LocaleService.Get("SURFACE_PROPERTIES"), FontWeight = FontWeight.SemiBold });
        SurfacePropertiesEditor fields = new(gameData, instance[SurfacePropertyFields.Name],
            next => instance[SurfacePropertyFields.Name] = next);
        body.Children.Add(fields);
        body.Children.Add(new TextBlock { Text = LocaleService.Get("MATERIAL"), FontWeight = FontWeight.SemiBold });
        Grid picker = new() { ColumnDefinitions = new ColumnDefinitions("*,Auto,Auto"), ColumnSpacing = 6 };
        Button browse = new() { Content = LocaleService.Get("BROWSE") };
        browse.Click += async (_, _) =>
        {
            string? selected = await FileSelectorDialog.SelectMaterialAsync(this, gameData, Material);
            if (selected is not null && selected != Material)
                setMaterial(selected);
        };
        clear.Click += (_, _) => setMaterial(string.Empty);
        Grid.SetColumn(browse, 1);
        Grid.SetColumn(clear, 2);
        picker.Children.Add(path);
        picker.Children.Add(browse);
        picker.Children.Add(clear);
        body.Children.Add(picker);
        body.Children.Add(parameters);
        layout.Children.Add(new ScrollViewer { Content = body });

        Grid actions = new() { ColumnDefinitions = new ColumnDefinitions("*,Auto,Auto"), ColumnSpacing = 8 };
        Button reset = new() { Content = LocaleService.Get("RESET_ALL_OVERRIDES") };
        reset.Click += (_, _) =>
        {
            fields.Reset();
            setMaterial(string.Empty);
        };
        Button confirm = new() { Content = LocaleService.Get("CONFIRM"), IsDefault = true };
        confirm.Click += (_, _) => Close(instance);
        Button cancel = new() { Content = LocaleService.Get("CANCEL"), IsCancel = true };
        cancel.Click += (_, _) => Close();
        Grid.SetColumn(confirm, 1);
        Grid.SetColumn(cancel, 2);
        actions.Children.Add(reset);
        actions.Children.Add(confirm);
        actions.Children.Add(cancel);
        Grid.SetRow(actions, 1);
        layout.Children.Add(actions);
        Content = layout;
        updateParameters();
    }

    private string Material => instance["material"]!.GetValue<string>();

    private void setMaterial(string selected)
    {
        instance["material"] = selected;
        instance["materialParameters"] = new JsonObject();
        updateParameters();
    }

    private void updateParameters()
    {
        string selected = Material;
        path.Text = selected.Length == 0 ? LocaleService.Get("REFERENCE_NONE") : selected;
        clear.IsEnabled = selected.Length != 0;
        parameters.Content = selected.Length == 0 ? null
            : new MaterialInstanceParameterEditor(gameData, selected, instance["materialParameters"],
                (next, _) => instance["materialParameters"] = next, new ResourcePreviewContext(gameData));
    }
}
