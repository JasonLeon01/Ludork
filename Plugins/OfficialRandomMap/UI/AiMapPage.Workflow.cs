using Avalonia.Controls;
using Avalonia.Platform.Storage;
using Ludork.Plugin.Abstractions;
using Ludork.Plugin.Avalonia;
using Ludork.Plugins.OfficialRandomMap.MapML;
using Ludork.Plugins.OfficialRandomMap.Mota;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Plugins.OfficialRandomMap.UI;

internal sealed partial class AiMapPage
{
    private void populateDirectories()
    {
        SortedSet<string> folders = new(StringComparer.Ordinal) { "Items", "Enemies" };
        foreach (PluginActorBlueprintSummary entry in host.ListActorBlueprints())
        {
            const string root = "Data.Blueprints.";
            if (!entry.Key.StartsWith(root, StringComparison.Ordinal))
                continue;
            string[] parts = entry.Key[root.Length..].Split('.');
            for (int i = 1; i < parts.Length; i++)
                folders.Add(string.Join('/', parts.Take(i)));
        }
        itemDirectory.ItemsSource = folders.ToArray();
        itemDirectory.SelectedItem = "Items";
    }

    private void wireEvents()
    {
        returnButton.Click += (_, _) => ReturnRequested?.Invoke(this, EventArgs.Empty);
        cancel.Click += (_, _) => operation?.Cancel();
        retry.Click += async (_, _) => await PrepareAsync();
        pythonButton.Click += async (_, _) => await runAsync(choosePythonAsync);
        preview.Click += async (_, _) => await runAsync(generateAsync);
        apply.Click += async (_, _) => await runAsync(applyAsync);
        wallButton.Click += async (_, _) => await runAsync(async ct =>
        {
            if (tileset is null)
                return;
            int? id = await TilesetSelectionDialog.ShowAsync(owner, host, tileset, wall, text);
            if (id is null || ct.IsCancellationRequested)
                return;
            wall = id;
            tile.SetTile(tileset, wall);
            invalidate();
        });
        maps.SelectionChanged += (_, _) =>
        {
            if (!loading)
                loadMap(null, null, default);
        };
        terrain.SelectionChanged += (_, _) =>
        {
            if (!loading)
                setTileset(null);
        };
        actors.SelectionChanged += (_, _) => invalidate();
        type.SelectionChanged += (_, _) =>
        {
            if (loading)
                return;
            move.IsChecked = true;
            up.IsVisible = down.IsVisible = !big;
            portal.IsVisible = big;
            markers.Clear();
            invalidate();
        };
        size.SelectionChanged += (_, _) =>
        {
            if (!loading)
                position(region.X, region.Y);
        };
        foreach (RadioButton button in new[] { move, up, down, portal })
            button.IsCheckedChanged += (_, _) => updateCanvas();
        canvas.RegionChanged += (_, e) => position(e.Region.X, e.Region.Y);
        canvas.MarkerToggled += (_, e) =>
        {
            (int, int) key = (e.X, e.Y);
            string label = big ? "P" : up.IsChecked == true ? "↑" : "↓";
            if (markers.TryGetValue(key, out string? existing) && existing == label)
                markers.Remove(key);
            else
                markers[key] = label;
            invalidate();
        };
        source.SelectionChanged += async (_, _) =>
        {
            if (loading)
                return;
            saved.IsVisible = source.SelectedIndex == 1;
            manual.IsVisible = source.SelectedIndex == 2;
            attributes.Text = "";
            invalidate();
            if (saved.IsVisible && !string.IsNullOrWhiteSpace(saveFile.Text))
                await runAsync(async ct => await evaluateAsync(ct));
        };
        players.SelectionChanged += async (_, _) =>
        {
            if (!loading && saved.IsVisible && players.SelectedItem is not null)
            {
                invalidate();
                await runAsync(async ct => await evaluateAsync(ct));
            }
        };
        foreach (NumericUpDown value in new[] { hp, attack, defense })
            value.ValueChanged += (_, _) =>
            {
                attributes.Text = "";
                invalidate();
            };
        itemDirectory.SelectionChanged += (_, _) => invalidate();
        blocker.IsCheckedChanged += (_, _) => invalidate();
    }

    private void loadMap(string? layer, int? selectedTile, MapRegion initial)
    {
        loading = true;
        try
        {
            map = maps.SelectedItem is ListBoxItem { Tag: PluginMapSummary selected }
                ? host.ReadMap(selected.Key) : null;
            PluginMapLayerSnapshot[] layers = map?.Layers.Where(l => l.Visible).ToArray() ?? [];
            string[] choices = layers.Select(l => l.Name).ToArray();
            string? main = choices.FirstOrDefault(n => n == "default") ?? layers.MaxBy(l => l.Actors.Count)?.Name;
            terrain.ItemsSource = choices;
            actors.ItemsSource = choices;
            actors.SelectedItem = main;
            terrain.SelectedItem = selectedTile.HasValue && layer is not null && choices.Contains(layer) ? layer : main;
            if (map is not null && (map.Width < 13 || map.Height < 13))
                size.SelectedIndex = 0;
            move.IsChecked = true;
            markers.Clear();
        }
        finally
        {
            loading = false;
        }
        setTileset(terrain.SelectedItem as string == layer ? selectedTile : null);
        position(initial.X, initial.Y);
    }

    private void setTileset(int? id)
    {
        string? key = map?.Layers.FirstOrDefault(l => l.Name == terrain.SelectedItem as string)?.TilesetKey;
        wall = id;
        tileset = null;
        if (!string.IsNullOrWhiteSpace(key))
        {
            try
            {
                tileset = host.ReadTileset(key);
            }
            catch (KeyNotFoundException)
            {
                wall = null;
            }
        }
        tile.SetTile(tileset, wall);
        invalidate();
    }

    private void position(int x, int y)
    {
        region = map is null || map.Width < side || map.Height < side
            ? default
            : new(Math.Clamp(x, 0, map.Width - side), Math.Clamp(y, 0, map.Height - side), side, side);
        foreach ((int X, int Y) key in markers.Keys.Where(k => !region.Contains(k.X, k.Y)).ToArray())
            markers.Remove(key);
        invalidate();
    }

    private void invalidate()
    {
        if (loading)
            return;
        candidate = null;
        canvas.SetMap(map, terrain.SelectedItem as string, markers.Keys, false);
        state.Text = instructions();
        updateButtons();
    }

    private string instructions() => text.Text(
        python is null ? "chooseInterpreter"
        : model is null ? "modelRequired"
        : region.Width == 0 ? "smallMap"
        : tileset is null ? "missingTileset"
        : wall is null ? "chooseTileFirst"
        : !validWall ? "solidWall"
        : saved.IsVisible && string.IsNullOrWhiteSpace(saveFile.Text) ? "chooseSave"
        : "aiReady");

    private bool validWall => tileset is not null && wall is int id && id >= 0
        && id < tileset.Passable.Count && !tileset.Passable[id];

    private void updateCanvas()
    {
        if (loading)
            return;
        bool selecting = move.IsChecked == true;
        IReadOnlyDictionary<(int X, int Y), string> points = candidate?.Markers ?? markers;
        canvas.SetRegion(region, selecting && operation is null);
        canvas.SetMarkerLabels(points);
        canvas.SetMarkers(points.Keys, !selecting && operation is null);
        regionText.Text = region.Width == 0 ? text.Text("smallMap")
            : text.Format("region", region.X, region.Y, side, side);
        selectionText.Text = points.Count == 0 ? text.Text(big ? "portalHint" : "stairHint")
            : string.Join("  ", points.Select(p => $"{p.Value} ({p.Key.X}, {p.Key.Y})"));
    }

    private void updateButtons()
    {
        bool idle = operation is null;
        preview.IsVisible = apply.IsVisible = idle;
        cancel.IsVisible = progress.IsVisible = !idle;
        preview.IsEnabled = idle && model is not null && python is not null && validWall
            && region.Width > 0 && actors.SelectedItem is string
            && (!saved.IsVisible || !string.IsNullOrEmpty(saveFile.Text));
        apply.IsEnabled = idle && candidate is not null;
        preview.Content = text.Text(candidate is null ? "preview" : "regeneratePreview");
        settings.IsEnabled = maps.IsEnabled = tools.IsEnabled = canvas.IsEnabled = idle;
        returnButton.IsEnabled = retry.IsEnabled = pythonButton.IsEnabled = idle;
        wallButton.IsEnabled = tileset is not null;
        updateCanvas();
    }

    private async Task runAsync(Func<CancellationToken, Task> action)
    {
        if (operation is not null || lifetime.IsCancellationRequested)
            return;
        using CancellationTokenSource work = CancellationTokenSource.CreateLinkedTokenSource(lifetime.Token);
        operation = work;
        updateButtons();
        try
        {
            await action(work.Token);
        }
        catch (OperationCanceledException) when (work.IsCancellationRequested)
        {
            state.Text = text.Text("cancelled");
        }
        catch (Exception e)
        {
            if (python is null && pythonText.Text == text.Text("testing"))
                pythonText.Text = text.Text("chooseInterpreter");
            state.Text = text.Format("operationError", e.Message);
        }
        finally
        {
            operation = null;
            if (!lifetime.IsCancellationRequested)
                updateButtons();
        }
    }

    private async Task chooseEnemiesAsync(CancellationToken token)
    {
        string root = Path.Combine(host.ProjectPath, "Data", "Blueprints");
        using IStorageFolder? start = await owner.StorageProvider.TryGetFolderFromPathAsync(root);
        token.ThrowIfCancellationRequested();
        IReadOnlyList<IStorageFolder> folders = await owner.StorageProvider.OpenFolderPickerAsync(new()
        {
            Title = text.Text("enemies"),
            SuggestedStartLocation = start,
            AllowMultiple = false
        });
        using IStorageFolder? folder = folders.FirstOrDefault();
        if (folder is null || token.IsCancellationRequested)
            return;
        if (folder.TryGetLocalPath() is not string path
            || !FileSystemPaths.TryGetRelativePath(root, path, out string relative)
            || !MotaCatalog.TryGetEnemyPrefix(host.ProjectPath, relative, out _))
        {
            state.Text = text.Text("invalidEnemyDirectory");
            return;
        }
        string selected = relative.Replace(Path.DirectorySeparatorChar, '/');
        if (selected == enemyDirectory.Text)
            return;
        enemyDirectory.Text = selected;
        ToolTip.SetTip(enemyDirectory, selected);
        invalidate();
    }

    private async Task chooseSaveAsync(CancellationToken token)
    {
        string? directory = string.IsNullOrEmpty(saveFile.Text)
            ? await host.GetSaveDirectoryAsync(token) : Path.GetDirectoryName(saveFile.Text);
        IStorageFolder? start = null;
        while (!string.IsNullOrEmpty(directory) && start is null)
        {
            start = await owner.StorageProvider.TryGetFolderFromPathAsync(directory);
            directory = Path.GetDirectoryName(Path.TrimEndingDirectorySeparator(directory));
        }
        token.ThrowIfCancellationRequested();
        IReadOnlyList<IStorageFile> files = await owner.StorageProvider.OpenFilePickerAsync(new()
        {
            Title = text.Text("chooseSave"),
            SuggestedStartLocation = start,
            FileTypeFilter = [new FilePickerFileType(text.Text("fromSave")) { Patterns = ["*.json", "*.ldc"] }]
        });
        if (files.FirstOrDefault()?.TryGetLocalPath() is not string path)
            return;
        saveFile.Text = path;
        players.Items.Clear();
        invalidate();
        await evaluateAsync(token);
    }

    private async Task<MotaEvaluation> evaluateAsync(CancellationToken token)
    {
        state.Text = text.Text("evaluating");
        attributes.Text = "";
        MotaOptions options = new(source.SelectedIndex switch { 1 => "save", 2 => "manual", _ => "initial" },
            saveFile.Text ?? "", (players.SelectedItem as ComboBoxItem)?.Tag as string ?? "",
            (int)(hp.Value ?? 0), (int)(attack.Value ?? -1), (int)(defense.Value ?? -1),
            enemyDirectory.Text!, (string)itemDirectory.SelectedItem!);
        MotaEvaluation result = await new MotaCatalog(host, context.PluginDirectory).EvaluateAsync(options, token);
        loading = true;
        try
        {
            if (saved.IsVisible)
            {
                players.Items.Clear();
                foreach (MotaPlayer player in result.Players)
                    players.Items.Add(new ComboBoxItem { Content = player.Name + " (" + player.Key + ")", Tag = player.Key });
                players.SelectedItem = players.Items.OfType<ComboBoxItem>().First(i => Equals(i.Tag, result.Player.Key));
            }
            MotaPlayer p = result.Player;
            attributes.Text = $"{p.Name} · HP {p.Hp}   ATK {p.Attack}   DEF {p.Defense}";
            state.Text = instructions();
        }
        finally
        {
            loading = false;
        }
        return result;
    }

    private async Task generateAsync(CancellationToken token)
    {
        if (map is null || wall is not int id || model is null || python is null)
            return;
        invalidate();
        MotaEvaluation catalog = await evaluateAsync(token);
        int[][] points(string label) => markers.Where(p => p.Value == label)
            .Select(p => new[] { p.Key.X - region.X, p.Key.Y - region.Y }).ToArray();
        MapInput input = new(map, (string)terrain.SelectedItem!, (string)actors.SelectedItem!,
            new(region.X, region.Y, side, side), id, big, blocker.IsChecked == true,
            RandomNumberGenerator.GetInt32(1, int.MaxValue), points("↑"), points("↓"), points("P"));
        state.Text = text.Text("inferring");
        MapCandidate result = await MapGeneration.GenerateAsync(host, python, cache.Runs(model), input, catalog, token);
        token.ThrowIfCancellationRequested();
        PluginMapSnapshot next = MapGeneration.Preview(host, map, result.Request);
        candidate = result;
        canvas.SetMap(next, null, result.Markers.Keys, false);
        state.Text = text.Format("previewResult", result.Seed, result.Passed, result.Request.Placements.Count, removedCount(result));
    }

    private int removedCount(MapCandidate result) => map!.Layers.First(l => l.Name == result.Request.ActorLayerName)
        .Actors.Count(a => MapGeneration.Contains(result.Request.Region, a));

    private async Task applyAsync(CancellationToken token)
    {
        if (candidate is not MapCandidate result)
            return;
        PluginMapRegionWriteRequest request = result.Request;
        if (!await confirmAsync("apply", text.Format("replaceWarning", request.MapKey, request.TerrainLayerName,
                request.ActorLayerName, region.X, region.Y, side, removedCount(result), request.Placements.Count)))
            return;
        token.ThrowIfCancellationRequested();
        PluginMapWriteResult write = await host.ReplaceRegionAndSaveAsync(request, token);
        if (write.Conflict)
        {
            loadMap(null, null, default);
            state.Text = text.Text("conflict");
            return;
        }
        if (!write.Success)
            throw new InvalidDataException(write.Error);
        Saved = true;
        map = host.ReadMap(request.MapKey);
        invalidate();
        state.Text = text.Format("aiSaved", result.Seed);
    }
}
