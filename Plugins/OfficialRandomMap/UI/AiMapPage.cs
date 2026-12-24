using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Layout;
using Avalonia.Media;
using Ludork.Plugin.Abstractions;
using Ludork.Plugin.Avalonia;
using Ludork.Plugins.OfficialRandomMap.MapML;
using Ludork.Plugins.OfficialRandomMap.Mota;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Plugins.OfficialRandomMap.UI;

internal sealed partial class AiMapPage : UserControl, IDisposable
{
    private readonly Window owner;
    private readonly PluginMapContextMenuContext context;
    private readonly IMapEditorHost host;
    private readonly PluginLocalizer text;
    private readonly CancellationTokenSource lifetime;
    private CancellationTokenSource? operation;
    private readonly ModelCache cache;
    private readonly PluginMapCanvas canvas;
    private readonly TilePreviewControl tile;
    private readonly ListBox maps = new();
    private readonly StackPanel settings = new() { Spacing = 8 };
    private readonly StackPanel tools = new() { Spacing = 8 };
    private readonly ComboBox terrain = selector();
    private readonly ComboBox actors = selector();
    private readonly ComboBox type = selector();
    private readonly ComboBox size = selector();
    private readonly TextBox enemyDirectory = EditorInputs.CreateReadOnlyTextBox("Enemies");
    private readonly ComboBox itemDirectory = selector();
    private readonly ComboBox source = selector();
    private readonly ComboBox players = selector();
    private readonly CheckBox blocker = new();
    private readonly NumericUpDown hp = EditorInputs.CreateNumericUpDown(1000, 1, int.MaxValue, 1);
    private readonly NumericUpDown attack = EditorInputs.CreateNumericUpDown(10, 0, int.MaxValue, 1);
    private readonly NumericUpDown defense = EditorInputs.CreateNumericUpDown(10, 0, int.MaxValue, 1);
    private readonly TextBlock attributes = note();
    private readonly TextBlock regionText = note();
    private readonly TextBlock selectionText = note();
    private readonly TextBlock state = note();
    private readonly TextBlock modelText = note();
    private readonly TextBlock pythonText = note();
    private readonly TextBox saveFile = EditorInputs.CreateReadOnlyTextBox();
    private readonly RadioButton move = new();
    private readonly RadioButton up = new();
    private readonly RadioButton down = new();
    private readonly RadioButton portal = new();
    private readonly Grid manual = new() { ColumnDefinitions = new("*,*,*"), ColumnSpacing = 8 };
    private readonly StackPanel saved = new() { Spacing = 6 };
    private readonly Button returnButton = new();
    private readonly Button wallButton = new();
    private readonly Button preview = new();
    private readonly Button apply = new();
    private readonly Button cancel = new();
    private readonly Button retry = new();
    private readonly Button pythonButton = new();
    private readonly ProgressBar progress = new() { IsVisible = false, IsIndeterminate = true, Height = 5 };
    private readonly Dictionary<(int X, int Y), string> markers = [];
    private PluginMapSnapshot? map;
    private PluginTilesetSnapshot? tileset;
    private MapRegion region;
    private int? wall;
    private bool loading;
    private ModelRelease? model;
    private PythonRunner? python;
    private MapCandidate? candidate;
    public event EventHandler? ReturnRequested;
    public bool Saved { get; private set; }
    public string MapKey => map?.Key ?? context.MapKey;
    private bool big => type.SelectedIndex == 1;
    private int side => size.SelectedIndex == 0 ? 11 : 13;

    public AiMapPage(Window owner, PluginMapContextMenuContext context, PluginLocalizer localizer,
        string? key, string? layer, int? selectedTile, MapRegion initial, CancellationToken token)
    {
        this.owner = owner;
        this.context = context;
        host = context.MapEditorHost;
        text = localizer;
        lifetime = CancellationTokenSource.CreateLinkedTokenSource(token);
        cache = new(context.PluginDataDirectory);
        canvas = new(host);
        tile = new(host) { Width = 38, Height = 38 };
        type.ItemsSource = new[] { text.Text("regular"), text.Text("bigmap") };
        type.SelectedIndex = 0;
        size.ItemsSource = new[] { "11 × 11", "13 × 13" };
        size.SelectedIndex = initial.Width == 11 && initial.Height == 11 ? 0 : 1;
        source.ItemsSource = new[] { text.Text("initial"), text.Text("fromSave"), text.Text("manual") };
        source.SelectedIndex = 0;
        populateDirectories();
        Content = layout();
        wireEvents();
        loading = true;
        foreach (PluginMapSummary entry in host.ListMaps())
            maps.Items.Add(new ListBoxItem { Content = entry.DisplayName, Tag = entry });
        maps.SelectedItem = maps.Items.OfType<ListBoxItem>().FirstOrDefault(i =>
            ((PluginMapSummary)i.Tag!).Key == key) ?? maps.Items.OfType<ListBoxItem>().FirstOrDefault();
        loading = false;
        loadMap(layer, selectedTile, initial);
    }

    public static Control Heading(PluginLocalizer localizer)
    {
        Grid icon = new() { Width = 22, Height = 22, VerticalAlignment = VerticalAlignment.Center };
        icon.Children.Add(new Avalonia.Controls.Shapes.Path
        {
            Data = Geometry.Parse("M2,5 L8,2 L13,5 M2,5 V20 L8,17 L14,20 L20,17 V12 M8,2 V17 M14,13 V20"),
            Stroke = PluginTheme.Brush("Text"), StrokeThickness = 1.5, StrokeJoin = PenLineJoin.Round
        });
        icon.Children.Add(new Avalonia.Controls.Shapes.Path
        {
            Data = Geometry.Parse("M16,0 L17.7,5.2 L23,7 L17.7,8.7 L16,14 L14.2,8.7 L9,7 L14.2,5.2 Z"),
            Fill = PluginTheme.Brush("Warning")
        });
        return line(icon, heading(localizer.Text("aiTitle")), new Border
        {
            Background = PluginTheme.Brush("AccentMuted"), CornerRadius = new CornerRadius(4),
            Padding = new Thickness(5, 1), VerticalAlignment = VerticalAlignment.Center,
            Child = new TextBlock { Text = "Beta", FontWeight = FontWeight.SemiBold, FontSize = 11 }
        });
    }

    private static ComboBox selector() => new() { HorizontalAlignment = HorizontalAlignment.Stretch };
    private static TextBlock heading(string label) => new()
    {
        Text = label, FontWeight = FontWeight.SemiBold, VerticalAlignment = VerticalAlignment.Center
    };
    private static TextBlock note() => new() { TextWrapping = TextWrapping.Wrap, Foreground = PluginTheme.Brush("TextMuted") };
    private static StackPanel line(params Control[] controls)
    {
        StackPanel panel = new() { Orientation = Orientation.Horizontal, Spacing = 8 };
        foreach (Control control in controls)
            panel.Children.Add(control);
        return panel;
    }

    private static Grid pair(Control first, Control second, string columns = "*,*")
    {
        Grid grid = new() { ColumnDefinitions = new(columns), ColumnSpacing = 8 };
        grid.Children.Add(first);
        Grid.SetColumn(second, 1);
        grid.Children.Add(second);
        return grid;
    }

    private static StackPanel field(string label, Control input) =>
        new() { Spacing = 4, Children = { heading(label), input } };

    private Grid layout()
    {
        returnButton.Content = "‹  " + text.Text("backToRandom");
        returnButton.HorizontalAlignment = HorizontalAlignment.Stretch;
        Grid left = new() { RowDefinitions = new("Auto,Auto,*,Auto"), RowSpacing = 10, Margin = new(12) };
        left.Children.Add(returnButton);
        TextBlock title = heading(text.Text("mapList"));
        Grid.SetRow(title, 1);
        left.Children.Add(title);
        Grid.SetRow(maps, 2);
        left.Children.Add(maps);
        pythonButton.Content = text.Text("pythonPicker");
        retry.Content = text.Text("retry");
        Button help = new() { Content = "?", MinWidth = 30, HorizontalAlignment = HorizontalAlignment.Right };
        ToolTip.SetTip(help, text.Text("aiHelpTitle"));
        help.Click += async (_, _) => await showHelpAsync();
        StackPanel environment = new() { Spacing = 8 };
        environment.Children.Add(pair(heading(text.Text("environment")), help, "*,Auto"));
        environment.Children.Add(pythonText);
        environment.Children.Add(pythonButton);
        environment.Children.Add(modelText);
        environment.Children.Add(retry);
        Grid.SetRow(environment, 3);
        left.Children.Add(environment);

        move.Content = text.Text("selectRegion");
        move.IsChecked = true;
        up.Content = "↑ " + text.Text("up");
        down.Content = "↓ " + text.Text("down");
        portal.Content = "P " + text.Text("portal");
        portal.IsVisible = false;
        Button clear = new() { Content = text.Text("clearMarkers") };
        clear.Click += (_, _) =>
        {
            markers.Clear();
            invalidate();
        };
        WrapPanel actions = new();
        foreach (Control button in new Control[] { move, up, down, portal, clear })
        {
            button.Margin = new Thickness(0, 0, 10, 3);
            if (button is RadioButton radio)
                radio.GroupName = "MapMLMarker";
            actions.Children.Add(button);
        }
        tools.Children.Add(Heading(text));
        tools.Children.Add(actions);
        tools.Children.Add(regionText);
        tools.Children.Add(new ScrollViewer { Content = selectionText, MaxHeight = 70 });
        Grid center = new() { RowDefinitions = new("Auto,*"), RowSpacing = 8, Margin = new(12) };
        center.Children.Add(tools);
        ScrollViewer mapScroll = new() { Content = canvas, HorizontalScrollBarVisibility = ScrollBarVisibility.Auto };
        Grid.SetRow(mapScroll, 1);
        center.Children.Add(mapScroll);

        settings.Children.Add(pair(field(text.Text("mapKind"), type), field(text.Text("boardSize"), size)));
        settings.Children.Add(pair(field(text.Text("terrain"), terrain), field(text.Text("actors"), actors)));
        wallButton.Content = line(tile, heading(text.Text("selectTile")));
        wallButton.HorizontalAlignment = HorizontalAlignment.Stretch;
        settings.Children.Add(wallButton);
        settings.Children.Add(new Separator());
        settings.Children.Add(field(text.Text("playerSource"), source));
        Button chooseSave = new() { Content = "…" };
        ToolTip.SetTip(chooseSave, text.Text("chooseSave"));
        chooseSave.Click += async (_, _) => await runAsync(chooseSaveAsync);
        saveFile.PlaceholderText = text.Text("chooseSave");
        saved.Children.Add(pair(saveFile, chooseSave, "*,Auto"));
        saved.Children.Add(players);
        saved.IsVisible = false;
        settings.Children.Add(saved);
        manual.Children.Add(field("HP", hp));
        StackPanel attackField = field("ATK", attack);
        Grid.SetColumn(attackField, 1);
        manual.Children.Add(attackField);
        StackPanel defenseField = field("DEF", defense);
        Grid.SetColumn(defenseField, 2);
        manual.Children.Add(defenseField);
        manual.IsVisible = false;
        settings.Children.Add(manual);
        settings.Children.Add(attributes);
        settings.Children.Add(new Separator());
        Button chooseEnemies = new() { Content = "…" };
        ToolTip.SetTip(chooseEnemies, text.Text("enemies"));
        chooseEnemies.Click += async (_, _) => await runAsync(chooseEnemiesAsync);
        settings.Children.Add(field(text.Text("enemies"), pair(enemyDirectory, chooseEnemies, "*,Auto")));
        settings.Children.Add(field(text.Text("items"), itemDirectory));
        TextBlock hint = note();
        hint.Text = text.Text("directoryHint");
        settings.Children.Add(hint);
        blocker.Content = text.Text("blocker");
        settings.Children.Add(blocker);
        Grid right = new() { Margin = new(12), RowDefinitions = new("*,Auto,Auto,Auto"), RowSpacing = 9 };
        right.Children.Add(new ScrollViewer { Content = settings });
        Grid.SetRow(progress, 1);
        right.Children.Add(progress);
        ScrollViewer status = new() { MaxHeight = 108, Content = state };
        Grid.SetRow(status, 2);
        right.Children.Add(status);
        preview.Content = text.Text("preview");
        apply.Content = text.Text("apply");
        cancel.Content = text.Text("cancel");
        foreach (Button action in new[] { preview, apply, cancel })
            action.HorizontalAlignment = HorizontalAlignment.Stretch;
        apply.Classes.Add("accent");
        Grid footer = pair(preview, apply);
        footer.Children.Add(cancel);
        Grid.SetColumnSpan(cancel, 2);
        Grid.SetRow(footer, 3);
        right.Children.Add(footer);
        Grid root = new() { ColumnDefinitions = new("222,1,*,1,332") };
        root.Children.Add(left);
        Grid.SetColumn(center, 2);
        root.Children.Add(center);
        Grid.SetColumn(right, 4);
        root.Children.Add(right);
        foreach (int index in new[] { 1, 3 })
        {
            Border border = new() { Background = PluginTheme.Brush("Border") };
            Grid.SetColumn(border, index);
            root.Children.Add(border);
        }
        return root;
    }

    public void Dispose()
    {
        lifetime.Cancel();
        lifetime.Dispose();
        canvas.Dispose();
        tile.Dispose();
    }
}
