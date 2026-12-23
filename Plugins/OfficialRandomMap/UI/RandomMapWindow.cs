using Avalonia;
using Ludork.Plugin.Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Layout;
using Avalonia.Media;
using Ludork.Plugin.Abstractions;
using Ludork.Plugins.OfficialRandomMap.Generation;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Security.Cryptography;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Plugins.OfficialRandomMap.UI;

internal sealed class RandomMapWindow : Window
{
    private readonly PluginMapContextMenuContext context;
    private readonly IMapEditorHost host;
    private readonly Button aiButton = new();
    private AiMapPage? aiPage;
    private readonly PluginLocalizer localizer;
    private readonly CancellationTokenSource cancellation;
    private readonly ListBox mapList = new();
    private readonly ComboBox layerSelector = new();
    private readonly Button tileButton = new();
    private readonly TilePreviewControl tilePreview;
    private readonly TextBlock tileButtonLabel = new()
    {
        VerticalAlignment = VerticalAlignment.Center,
    };
    private readonly StackPanel tileButtonContent = new()
    {
        Orientation = Orientation.Horizontal,
        HorizontalAlignment = HorizontalAlignment.Center,
        Spacing = 10,
    };
    private readonly StackPanel stepPanel = new();
    private readonly TextBlock statusText = new()
    {
        Foreground = PluginTheme.Brush("TextMuted"),
        TextWrapping = TextWrapping.Wrap,
    };
    private readonly ProgressBar generationProgress = new()
    {
        Height = 6,
        IsIndeterminate = true,
        IsVisible = false,
    };
    private readonly TextBlock passableWarning = new()
    {
        Foreground = PluginTheme.Brush("Warning"),
        TextWrapping = TextWrapping.Wrap,
        IsVisible = false,
    };
    private readonly RadioButton latticeButton = new();
    private readonly RadioButton roomsButton = new();
    private readonly Slider densitySlider = new()
    {
        TickFrequency = 1,
        IsSnapToTickEnabled = true,
        HorizontalAlignment = HorizontalAlignment.Stretch,
    };
    private readonly Grid densityHeader = new()
    {
        ColumnDefinitions = new ColumnDefinitions("*,Auto"),
    };
    private readonly TextBlock densityValueText = new();
    private readonly Button nextButton = new();
    private readonly Button backButton = new();
    private readonly Button clearMarkersButton = new();
    private readonly Button generateButton = new();
    private readonly Button closeButton = new();
    private readonly StackPanel tileActionPanel = new()
    {
        Orientation = Orientation.Horizontal,
        HorizontalAlignment = HorizontalAlignment.Right,
        Spacing = 8,
    };
    private readonly StackPanel markerActionPanel = new()
    {
        Orientation = Orientation.Horizontal,
        HorizontalAlignment = HorizontalAlignment.Right,
        Spacing = 8,
    };
    private readonly TextBlock markerCountText = new();
    private readonly PluginMapCanvas mapCanvas;
    private readonly HashSet<(int X, int Y)> markers = [];
    private PluginMapSnapshot? currentMap;
    private PluginMapLayerSnapshot? currentLayer;
    private PluginTilesetSnapshot? currentTileset;
    private int? selectedTile;
    private bool refreshingSelections;
    private bool markerStep;
    private bool generating;
    private MapRegion region;
    private readonly RadioButton selectionModeButton = new();
    private readonly RadioButton markerModeButton = new();
    private readonly Button fullMapButton = new();
    private readonly TextBlock regionText = new() { TextWrapping = TextWrapping.Wrap };
    private readonly TextBlock regionWarning = new()
    {
        Foreground = PluginTheme.Brush("Warning"),
        TextWrapping = TextWrapping.Wrap,
    };

    public RandomMapWindow(
        PluginMapContextMenuContext context,
        PluginLocalizer localizer)
    {
        this.context = context;
        host = context.MapEditorHost;
        this.localizer = localizer;
        tilePreview = new TilePreviewControl(host);
        cancellation = CancellationTokenSource.CreateLinkedTokenSource(
            context.CancellationToken);
        mapCanvas = new PluginMapCanvas(host);

        Title = localizer.Text("windowTitle");
        Width = 1280;
        Height = 800;
        MinWidth = 980;
        MinHeight = 600;
        WindowStartupLocation = WindowStartupLocation.CenterOwner;
        Background = PluginTheme.Brush("Background");

        configureControls();
        Content = createLayout();
        populateMaps(context.MapKey);
        Closed += (_, _) =>
        {
            cancellation.Cancel();
            aiPage?.Dispose();
            cancellation.Dispose();
            tilePreview.Dispose();
            mapCanvas.Dispose();
        };
    }

    private async Task enterAiAsync()
    {
        if (generating || aiPage is not null || Content is not Control previous)
            return;
        AiMapPage page = new(this, context, localizer, currentMap?.Key, currentLayer?.Name,
            selectedTile, region, cancellation.Token);
        aiPage = page;
        page.ReturnRequested += (_, _) =>
        {
            Content = previous;
            aiPage = null;
            page.Dispose();
            if (page.Saved)
                populateMaps(page.MapKey);
        };
        Content = page;
        await page.PrepareAsync();
    }

    private void configureControls()
    {
        mapList.SelectionChanged += (_, _) => onMapSelectionChanged();
        layerSelector.HorizontalAlignment = HorizontalAlignment.Stretch;
        layerSelector.SelectionChanged += (_, _) => onLayerSelectionChanged();
        mapCanvas.MarkerToggled += onMarkerToggled;
        mapCanvas.RegionChanged += (_, args) => setRegion(args.Region);
        selectionModeButton.Content = localizer.Text("selectRegion");
        markerModeButton.Content = localizer.Text("setMarkers");
        selectionModeButton.GroupName = "RandomMapInteraction";
        markerModeButton.GroupName = "RandomMapInteraction";
        selectionModeButton.IsChecked = true;
        selectionModeButton.IsCheckedChanged += (_, _) => updateCanvasInteraction();
        markerModeButton.IsCheckedChanged += (_, _) => updateCanvasInteraction();
        fullMapButton.Content = localizer.Text("fullMap");
        fullMapButton.Click += (_, _) => setRegion(fullMapRegion());
        latticeButton.IsCheckedChanged += (_, _) => onLayoutChanged(latticeButton);
        roomsButton.IsCheckedChanged += (_, _) => onLayoutChanged(roomsButton);

        tileButton.HorizontalAlignment = HorizontalAlignment.Stretch;
        tileButton.HorizontalContentAlignment = HorizontalAlignment.Center;
        tileButton.Click += async (_, _) => await chooseTileAsync();
        tileButtonContent.Children.Add(tilePreview);
        tileButtonContent.Children.Add(tileButtonLabel);
        tileButton.Content = tileButtonContent;
        nextButton.Content = localizer.Text("next");
        nextButton.HorizontalAlignment = HorizontalAlignment.Right;
        nextButton.Click += (_, _) => showMarkerStep();
        backButton.Content = localizer.Text("back");
        backButton.Click += (_, _) => showTileStep();
        clearMarkersButton.Content = localizer.Text("clearMarkers");
        clearMarkersButton.Click += (_, _) =>
        {
            markers.Clear();
            updateMarkerState();
        };
        generateButton.Content = localizer.Text("generate");
        generateButton.Click += async (_, _) =>
        {
            try
            {
                await generateAsync();
            }
            catch (OperationCanceledException) when (
                cancellation.IsCancellationRequested)
            {
            }
            catch (Exception)
            {
                statusText.Text = localizer.Text("unexpectedError");
            }
            finally
            {
                if (generating)
                    finishGeneration();
            }
        };
        closeButton.Content = localizer.Text("close");
        closeButton.Click += (_, _) => Close();
        tileActionPanel.Children.Add(closeButton);
        tileActionPanel.Children.Add(nextButton);
        markerActionPanel.Children.Add(backButton);
        markerActionPanel.Children.Add(generateButton);
        latticeButton.Content = localizer.Text("lattice");
        latticeButton.GroupName = "RandomMapLayout";
        latticeButton.IsChecked = true;
        roomsButton.Content = localizer.Text("rooms");
        roomsButton.GroupName = "RandomMapLayout";
        densityHeader.Children.Add(
            createFieldLabel(localizer.Text("density")));
        Grid.SetColumn(densityValueText, 1);
        densityHeader.Children.Add(densityValueText);
        densitySlider.ValueChanged += (_, _) => updateDensityValue();
        updateDensityValue();
        passableWarning.Text = localizer.Text("passableWarning");
    }

    private Control createLayout()
    {
        TextBlock mapListTitle = createPanelTitle(localizer.Text("mapList"));
        Grid leftPanel = new()
        {
            Margin = new Thickness(12),
            RowDefinitions = new RowDefinitions("Auto,Auto,*"),
            RowSpacing = 8,
        };
        aiButton.HorizontalAlignment = HorizontalAlignment.Stretch;
        aiButton.HorizontalContentAlignment = HorizontalAlignment.Center;
        aiButton.Content = AiMapPage.Heading(localizer);
        ToolTip.SetTip(aiButton, localizer.Text("aiTooltip"));
        aiButton.Click += async (_, _) => await enterAiAsync();
        leftPanel.Children.Add(aiButton);
        Grid.SetRow(mapListTitle, 1);
        leftPanel.Children.Add(mapListTitle);
        Grid.SetRow(mapList, 2);
        leftPanel.Children.Add(mapList);

        TextBlock previewTitle = createPanelTitle(
            localizer.Text("mapPreview"));
        ScrollViewer mapScroll = new()
        {
            Content = mapCanvas,
            HorizontalScrollBarVisibility = ScrollBarVisibility.Auto,
            VerticalScrollBarVisibility = ScrollBarVisibility.Auto,
        };
        Grid previewPanel = new()
        {
            Margin = new Thickness(12),
            RowDefinitions = new RowDefinitions("Auto,Auto,Auto,Auto,*"),
            RowSpacing = 8,
        };
        previewPanel.Children.Add(previewTitle);
        WrapPanel previewTools = new() { Orientation = Orientation.Horizontal };
        selectionModeButton.Margin = new Thickness(0, 0, 16, 0);
        markerModeButton.Margin = new Thickness(0, 0, 16, 0);
        previewTools.Children.Add(selectionModeButton);
        previewTools.Children.Add(markerModeButton);
        previewTools.Children.Add(fullMapButton);
        Grid.SetRow(previewTools, 1);
        previewPanel.Children.Add(previewTools);
        Grid.SetRow(regionText, 2);
        previewPanel.Children.Add(regionText);
        Grid.SetRow(regionWarning, 3);
        previewPanel.Children.Add(regionWarning);
        Grid.SetRow(mapScroll, 4);
        previewPanel.Children.Add(mapScroll);

        Grid rightPanel = new()
        {
            Margin = new Thickness(14),
            RowDefinitions = new RowDefinitions("*,Auto"),
            RowSpacing = 12,
        };
        rightPanel.Children.Add(new ScrollViewer
        {
            Content = stepPanel,
            HorizontalScrollBarVisibility = ScrollBarVisibility.Disabled,
            VerticalScrollBarVisibility = ScrollBarVisibility.Auto,
        });
        Border statusBorder = new()
        {
            Padding = new Thickness(12),
            Background = PluginTheme.Brush("Surface"),
            Child = new StackPanel
            {
                Spacing = 8,
                Children = { statusText, generationProgress },
            },
        };
        Grid.SetRow(statusBorder, 1);
        rightPanel.Children.Add(statusBorder);

        Grid root = new()
        {
            ColumnDefinitions = new ColumnDefinitions("240,5,*,5,310"),
        };
        root.Children.Add(leftPanel);
        GridSplitter leftSplitter = createSplitter();
        Grid.SetColumn(leftSplitter, 1);
        root.Children.Add(leftSplitter);
        Grid.SetColumn(previewPanel, 2);
        root.Children.Add(previewPanel);
        GridSplitter rightSplitter = createSplitter();
        Grid.SetColumn(rightSplitter, 3);
        root.Children.Add(rightSplitter);
        Grid.SetColumn(rightPanel, 4);
        root.Children.Add(rightPanel);
        return root;
    }

    private void populateMaps(string suggestedMapKey)
    {
        refreshingSelections = true;
        mapList.Items.Clear();
        ListBoxItem? selected = null;
        foreach (PluginMapSummary map in host.ListMaps())
        {
            ListBoxItem item = new()
            {
                Content = new TextBlock
                {
                    Text = map.DisplayName,
                    TextTrimming = TextTrimming.CharacterEllipsis,
                },
                Tag = map,
            };
            ToolTip.SetTip(item, map.Key);
            mapList.Items.Add(item);
            if (string.Equals(
                    map.Key,
                    suggestedMapKey,
                    StringComparison.Ordinal))
            {
                selected = item;
            }
        }
        mapList.SelectedItem =
            selected ?? mapList.Items.OfType<ListBoxItem>().FirstOrDefault();
        refreshingSelections = false;
        onMapSelectionChanged();
    }

    private void onMapSelectionChanged()
    {
        if (refreshingSelections)
            return;
        if (mapList.SelectedItem is not ListBoxItem item
            || item.Tag is not PluginMapSummary map)
        {
            currentMap = null;
            resetWorkflow();
            statusText.Text = localizer.Text("chooseMap");
            return;
        }
        try
        {
            currentMap = host.ReadMap(map.Key);
        }
        catch (KeyNotFoundException)
        {
            currentMap = null;
            resetWorkflow();
            statusText.Text = localizer.Text("mapUnavailable");
            return;
        }
        resetWorkflow();
        populateLayers();
    }

    private void populateLayers()
    {
        refreshingSelections = true;
        layerSelector.Items.Clear();
        if (currentMap is not null)
        {
            foreach (PluginMapLayerSnapshot layer in currentMap.Layers)
            {
                ComboBoxItem item = new()
                {
                    Content = layer.Name,
                    Tag = layer,
                };
                layerSelector.Items.Add(item);
            }
        }
        layerSelector.SelectedItem =
            layerSelector.Items.OfType<ComboBoxItem>().FirstOrDefault();
        refreshingSelections = false;
        onLayerSelectionChanged();
    }

    private void onLayerSelectionChanged()
    {
        if (refreshingSelections)
            return;
        currentLayer =
            (layerSelector.SelectedItem as ComboBoxItem)?.Tag
            as PluginMapLayerSnapshot;
        selectedTile = null;
        currentTileset = null;
        if (currentLayer is not null
            && !string.IsNullOrWhiteSpace(currentLayer.TilesetKey))
        {
            try
            {
                currentTileset = host.ReadTileset(currentLayer.TilesetKey);
            }
            catch (KeyNotFoundException)
            {
                currentTileset = null;
            }
        }
        tilePreview.SetTile(currentTileset, null);
        updateTileButtonContent();
        passableWarning.IsVisible = false;
        nextButton.IsEnabled = false;
        mapCanvas.SetMap(
            currentMap,
            currentLayer?.Name,
            markers,
            markerStep);
        updateCanvasInteraction();
        updateRegionState();
        statusText.Text = currentLayer is null
            ? localizer.Text("chooseLayer")
            : currentTileset is null
                ? localizer.Text("missingTileset")
                : localizer.Text("ready");
    }

    private async Task chooseTileAsync()
    {
        if (currentTileset is null
            || currentTileset.TileCount <= 0
            || string.IsNullOrWhiteSpace(currentTileset.AssetPath)
            || host.ResolveAssetFile(currentTileset.AssetPath).Length == 0)
        {
            statusText.Text = localizer.Text("missingTileset");
            return;
        }
        int? result;
        try
        {
            result = await TilesetSelectionDialog.ShowAsync(
                this,
                host,
                currentTileset,
                selectedTile,
                localizer);
        }
        catch (Exception)
        {
            statusText.Text = localizer.Text("missingTileset");
            return;
        }
        if (result is not int tile)
            return;
        selectedTile = tile;
        tilePreview.SetTile(currentTileset, selectedTile);
        updateTileButtonContent();
        passableWarning.IsVisible =
            tile >= 0
            && tile < currentTileset.Passable.Count
            && currentTileset.Passable[tile];
        nextButton.IsEnabled = true;
        statusText.Text = localizer.Text("ready");
    }

    private void showTileStep()
    {
        markerStep = false;
        selectionModeButton.IsChecked = true;
        updateCanvasInteraction();
        rebuildTileStep();
    }

    private void showMarkerStep()
    {
        if (selectedTile is null)
        {
            statusText.Text = localizer.Text("chooseTileFirst");
            return;
        }
        markerStep = true;
        markerModeButton.IsChecked = true;
        updateCanvasInteraction();
        rebuildMarkerStep();
    }

    private void rebuildTileStep()
    {
        stepPanel.Children.Clear();
        stepPanel.Spacing = 12;
        stepPanel.Children.Add(createFieldLabel(localizer.Text("selectLayer")));
        stepPanel.Children.Add(layerSelector);
        stepPanel.Children.Add(createFieldLabel(localizer.Text("selectTile")));
        stepPanel.Children.Add(tileButton);
        stepPanel.Children.Add(passableWarning);
        stepPanel.Children.Add(tileActionPanel);
    }

    private void rebuildMarkerStep()
    {
        stepPanel.Children.Clear();
        stepPanel.Spacing = 12;
        TextBlock hint = new()
        {
            Text = localizer.Text("markerHint"),
            Foreground = PluginTheme.Brush("TextMuted"),
            TextWrapping = TextWrapping.Wrap,
        };
        stepPanel.Children.Add(hint);
        stepPanel.Children.Add(markerCountText);
        stepPanel.Children.Add(clearMarkersButton);
        stepPanel.Children.Add(createFieldLabel(localizer.Text("layout")));
        stepPanel.Children.Add(latticeButton);
        stepPanel.Children.Add(roomsButton);
        stepPanel.Children.Add(densityHeader);
        stepPanel.Children.Add(densitySlider);
        TextBlock densityHint = new()
        {
            Text = localizer.Text("densityHint"),
            Foreground = PluginTheme.Brush("TextMuted"),
            TextWrapping = TextWrapping.Wrap,
        };
        stepPanel.Children.Add(densityHint);
        stepPanel.Children.Add(markerActionPanel);
        updateMarkerState();
        updateRegionState();
    }

    private async Task generateAsync()
    {
        if (currentMap is null
            || currentLayer is null
            || currentTileset is null
            || selectedTile is not int wallTile)
        {
            statusText.Text = localizer.Text("chooseTileFirst");
            return;
        }
        if (wallTile < 0 || wallTile >= currentTileset.TileCount)
        {
            statusText.Text = localizer.Text("invalidTile");
            return;
        }

        string? regionError = getRegionError();
        if (regionError is not null)
        {
            statusText.Text = localizer.Text(regionError);
            return;
        }
        MapRegion generationRegion = region;
        PluginMapSnapshot generationMap = currentMap;
        PluginMapLayerSnapshot generationLayer = currentLayer;
        generating = true;
        generationProgress.IsVisible = true;
        updateRegionState();
        generateButton.IsEnabled = false;
        backButton.IsEnabled = false;
        mapList.IsEnabled = false;
        mapCanvas.IsEnabled = false;
        clearMarkersButton.IsEnabled = false;
        latticeButton.IsEnabled = false;
        roomsButton.IsEnabled = false;
        densitySlider.IsEnabled = false;
        statusText.Text = localizer.Text("generating");
        int seed = RandomNumberGenerator.GetInt32(int.MaxValue);
        int densityPercent = (int)densitySlider.Value;
        RandomMapMode mode = roomsButton.IsChecked == true
            ? RandomMapMode.Rooms
            : RandomMapMode.Lattice;
        RandomMapPoint[] points = markers
            .Select(marker => new RandomMapPoint(marker.X - generationRegion.X, marker.Y - generationRegion.Y))
            .ToArray();
        RandomMapGenerationResult generated = await Task.Run(
            () => RandomMapGenerator.Generate(
                generationRegion.Width,
                generationRegion.Height,
                wallTile,
                points,
                mode,
                densityPercent,
                seed,
                cancellation.Token),
            cancellation.Token);
        if (!generated.Success)
        {
            finishGeneration();
            statusText.Text = string.IsNullOrWhiteSpace(generated.Error)
                ? localizer.Text("noValidLayout")
                : localizer.Text(generated.Error);
            return;
        }

        PluginMapLayerWriteRequest request = RandomMapLayerPatch.Create(
            generationMap, generationLayer, generationRegion, generated.Tiles);
        PluginMapWriteResult result = await host.ReplaceLayerAndSaveAsync(
            request,
            cancellation.Token);
        if (result.Conflict)
        {
            string mapKey = currentMap.Key;
            currentMap = host.ReadMap(mapKey);
            resetWorkflow();
            populateLayers();
            statusText.Text = localizer.Text("conflict");
            return;
        }
        if (!result.Success)
        {
            finishGeneration();
            statusText.Text = localizer.Text("saveFailed");
            return;
        }

        int generatedCellCount = generated.Tiles.Sum(row => row.Count);
        int generatedWallCount = generated.Tiles.Sum(
            row => row.Count(tile => tile is not null));
        double actualDensity = generatedCellCount == 0
            ? 0
            : generatedWallCount * 100.0 / generatedCellCount;
        string layerName = currentLayer.Name;
        int retainedTile = wallTile;
        currentMap = host.ReadMap(currentMap.Key);
        currentLayer = currentMap.Layers.First(layer =>
            string.Equals(layer.Name, layerName, StringComparison.Ordinal));
        currentTileset = host.ReadTileset(currentLayer.TilesetKey);
        selectedTile = retainedTile;
        mapCanvas.SetMap(
            currentMap,
            currentLayer.Name,
            markers,
            true);
        updateCanvasInteraction();
        generateButton.Content = localizer.Text("regenerate");
        statusText.Text = localizer.Format(
            "saved",
            generated.Seed,
            actualDensity);
        finishGeneration();
    }

    private void finishGeneration()
    {
        generating = false;
        generationProgress.IsVisible = false;
        updateRegionState();
        backButton.IsEnabled = true;
        mapList.IsEnabled = true;
        mapCanvas.IsEnabled = true;
        clearMarkersButton.IsEnabled = markers.Count != 0;
        latticeButton.IsEnabled = true;
        roomsButton.IsEnabled = true;
        densitySlider.IsEnabled = true;
    }

    private void onMarkerToggled(
        object? sender,
        MapMarkerEventArgs args)
    {
        if (!region.Contains(args.X, args.Y) || generating)
            return;
        (int X, int Y) marker = (args.X, args.Y);
        if (!markers.Add(marker))
            markers.Remove(marker);
        updateMarkerState();
    }

    private void updateMarkerState()
    {
        markerCountText.Text = localizer.Format(
            "markers",
            markers.Count);
        clearMarkersButton.IsEnabled = markers.Count != 0;
        updateCanvasInteraction();
    }

    private void resetWorkflow()
    {
        markers.Clear();
        region = fullMapRegion();
        generating = false;
        generationProgress.IsVisible = false;
        selectionModeButton.IsChecked = true;
        selectedTile = null;
        currentLayer = null;
        currentTileset = null;
        markerStep = false;
        generateButton.Content = localizer.Text("generate");
        generateButton.IsEnabled = true;
        backButton.IsEnabled = true;
        mapList.IsEnabled = true;
        mapCanvas.IsEnabled = true;
        latticeButton.IsEnabled = true;
        roomsButton.IsEnabled = true;
        densitySlider.IsEnabled = true;
        tilePreview.SetTile(null, null);
        rebuildTileStep();
        mapCanvas.SetMap(currentMap, null, markers, false);
        updateCanvasInteraction();
        updateRegionState();
    }

    private MapRegion fullMapRegion()
    {
        return currentMap is null ? default : new MapRegion(0, 0, currentMap.Width, currentMap.Height);
    }

    private void setRegion(MapRegion nextRegion)
    {
        if (generating)
            return;
        region = nextRegion;
        markers.RemoveWhere(marker => !region.Contains(marker.X, marker.Y));
        updateMarkerState();
        updateRegionState();
    }

    private void updateCanvasInteraction()
    {
        mapCanvas.SetRegion(region, selectionModeButton.IsChecked == true);
        mapCanvas.SetMarkers(markers, markerStep && markerModeButton.IsChecked == true);
        markerModeButton.IsEnabled = markerStep && !generating;
    }

    private string? getRegionError()
    {
        if (roomsButton.IsChecked == true)
            return Math.Min(region.Width, region.Height) < 7 || (long)region.Width * region.Height < 81
                ? "roomsTooSmall" : null;
        return region.Width < 7 || region.Height < 7 ? "latticeTooSmall" : null;
    }

    private void updateRegionState()
    {
        aiButton.IsEnabled = !generating;
        string? error = getRegionError();
        regionText.Text = localizer.Format("region", region.X, region.Y, region.Width, region.Height);
        regionWarning.Text = currentMap is not null && error is not null ? localizer.Text(error) : string.Empty;
        regionWarning.IsVisible = currentMap is not null && error is not null;
        generateButton.IsEnabled = !generating && currentLayer is not null && selectedTile is not null && error is null;
        selectionModeButton.IsEnabled = currentMap is not null && !generating;
        markerModeButton.IsEnabled = currentMap is not null && markerStep && !generating;
        fullMapButton.IsEnabled = currentMap is not null && !generating;
    }

    private void updateTileButtonContent()
    {
        tileButtonLabel.Text = selectedTile is null
            ? localizer.Text("selectTile")
            : localizer.Text("changeTile");
    }

    private void updateDensityValue()
    {
        densityValueText.Text = localizer.Format(
            "densityValue",
            (int)densitySlider.Value);
    }

    private void onLayoutChanged(RadioButton selection)
    {
        if (selection.IsChecked != true)
            return;

        RandomMapMode mode = selection == roomsButton
            ? RandomMapMode.Rooms
            : RandomMapMode.Lattice;
        RandomMapDensityProfile profile = RandomMapGenerator.GetDensityProfile(mode);
        densitySlider.Minimum = profile.Minimum;
        densitySlider.Maximum = profile.Maximum;
        densitySlider.Value = profile.Default;
        updateDensityValue();
        updateRegionState();
    }

    private static TextBlock createPanelTitle(string text)
    {
        return new TextBlock
        {
            Text = text,
            FontSize = 14,
            FontWeight = FontWeight.SemiBold,
        };
    }

    private static TextBlock createFieldLabel(string text)
    {
        return new TextBlock
        {
            Text = text,
            FontWeight = FontWeight.SemiBold,
        };
    }

    private static GridSplitter createSplitter()
    {
        return new GridSplitter
        {
            Width = 5,
            ResizeDirection = GridResizeDirection.Columns,
            Background = PluginTheme.Brush("Input"),
        };
    }
}
