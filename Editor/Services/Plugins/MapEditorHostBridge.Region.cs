using Avalonia.Threading;
using Ludork.Models;
using Ludork.Plugin.Abstractions;
using System;
using System.Collections.Generic;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services.Plugins;

internal sealed partial class MapEditorHostBridge
{
    public PluginMapWriteResult ValidateRegion(PluginMapRegionWriteRequest request)
    {
        ArgumentNullException.ThrowIfNull(request);
        return runOnUiThread(() => prepareRegion(request, out _));
    }

    public async Task<PluginMapWriteResult> ReplaceRegionAndSaveAsync(
        PluginMapRegionWriteRequest request, CancellationToken cancellationToken)
    {
        ArgumentNullException.ThrowIfNull(request);
        cancellationToken.ThrowIfCancellationRequested();
        if (Dispatcher.UIThread.CheckAccess())
            return replaceRegionAndSave(request, cancellationToken);
        return await Dispatcher.UIThread.InvokeAsync(() => replaceRegionAndSave(request, cancellationToken));
    }

    private PluginMapWriteResult replaceRegionAndSave(PluginMapRegionWriteRequest request, CancellationToken token)
    {
        token.ThrowIfCancellationRequested();
        PluginMapWriteResult prepared = prepareRegion(request, out JsonObject? candidate);
        if (!prepared.Success)
            return prepared;
        token.ThrowIfCancellationRequested();
        SaveResult saved = gameData.SaveMapCandidate(request.MapKey, candidate!);
        if (!saved.Success)
            return PluginMapWriteResult.Failed(saved.Details, prepared.CurrentRevision);
        refreshMap(request.MapKey, request.ActorLayerName, true);
        return PluginMapWriteResult.Completed(createRevision(candidate!));
    }

    private PluginMapWriteResult prepareRegion(PluginMapRegionWriteRequest request, out JsonObject? candidate)
    {
        return PrepareRegion(gameData, request, tileset => getTileCount(getTilesetAssetPath(tileset),
            Math.Max(1, CellSize), (tileset["passable"] as JsonArray)?.Count ?? 0), out candidate, canWriteLayer);
    }

    internal static PluginMapWriteResult PrepareRegion(ProjectDataStore store, PluginMapRegionWriteRequest request,
        Func<JsonObject, int> tileCount, out JsonObject? candidate, Func<string, string, bool>? canWrite = null)
    {
        candidate = store.Maps.ReadMapSnapshot(request.MapKey);
        if (candidate is null)
            return PluginMapWriteResult.Failed("The selected map no longer exists.", string.Empty);
        string revision = createRevision(candidate);
        if (request.BaseRevision != revision)
            return PluginMapWriteResult.Conflicted(revision);
        if (candidate["layers"] is not JsonObject layers
            || layers[request.TerrainLayerName] is not JsonObject layer || !JsonScalar.Bool(layer, "visible", true)
            || layers[request.ActorLayerName] is not JsonObject actors || !JsonScalar.Bool(actors, "visible", true)
            || canWrite is not null && (!canWrite(request.MapKey, request.TerrainLayerName)
                || !canWrite(request.MapKey, request.ActorLayerName)))
            return PluginMapWriteResult.Failed("A selected map layer is missing or hidden.", revision);
        if (JsonScalar.String(layer, "layerTileset", string.Empty) != request.ExpectedTilesetKey)
            return PluginMapWriteResult.Conflicted(revision);
        if (!store.GetReferenceSection("Tilesets").TryGetValue(request.ExpectedTilesetKey, out JsonObject? tileset))
            return PluginMapWriteResult.Failed("The layer tileset no longer exists.", revision);
        int width = JsonScalar.ParseInt32(candidate["width"], 0);
        int height = JsonScalar.ParseInt32(candidate["height"], 0);
        PluginMapRegion region = request.Region;
        if (region is null || region.X < 0 || region.Y < 0 || region.Width <= 0 || region.Height <= 0
            || (long)region.X + region.Width > width || (long)region.Y + region.Height > height)
            return PluginMapWriteResult.Failed("The selected region is outside the map.", revision);
        if (request.Placements is null || request.Placements.Count > (long)region.Width * region.Height)
            return PluginMapWriteResult.Failed("Invalid Actor placement list.", revision);
        string? error = validateTiles(request.Tiles, region.Width, region.Height, tileCount(tileset));
        if (error is not null)
            return PluginMapWriteResult.Failed(error, revision);
        JsonArray tiles = editableGrid(layer, "tiles", width, height);
        JsonArray autoTiles = editableGrid(layer, "autoTiles", width, height);
        for (int y = 0; y < region.Height; y++)
        {
            JsonArray row = tiles[y + region.Y]!.AsArray();
            JsonArray autoRow = autoTiles[y + region.Y]!.AsArray();
            for (int x = 0; x < region.Width; x++)
            {
                row[x + region.X] = request.Tiles[y][x];
                autoRow[x + region.X] = null;
            }
        }
        IReadOnlyList<IReadOnlyList<PluginMapPassage>> passage = readPassage(store, candidate, width, height);
        if (request.RequireOpenGround)
        {
            for (int y = 0; y < region.Height; y++)
            {
                for (int x = 0; x < region.Width; x++)
                {
                    PluginMapPassage cell = passage[y + region.Y][x + region.X];
                    bool open = request.Tiles[y][x] is null;
                    if (cell.Passable != open
                        || open && x > 0 && request.Tiles[y][x - 1] is null && !cell.Left
                        || open && y > 0 && request.Tiles[y - 1][x] is null && !cell.Up)
                        return PluginMapWriteResult.Failed(
                            $"Terrain or directional passage disagrees with the layout at ({x + region.X}, {y + region.Y}).", revision);
                }
            }
        }
        error = replaceActors(store, candidate, request.MapKey, request.ActorLayerName,
            region, request.Placements, null, passage);
        return error is null ? PluginMapWriteResult.Completed(revision) : PluginMapWriteResult.Failed(error, revision);
    }

    private static JsonArray editableGrid(JsonObject layer, string field, int width, int height)
    {
        if (layer[field] is not JsonArray grid)
        {
            grid = [];
            layer[field] = grid;
        }
        MapDataService.ensureGridSize(grid, width, height);
        return grid;
    }
}
