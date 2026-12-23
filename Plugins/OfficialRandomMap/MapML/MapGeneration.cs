using Ludork.Plugin.Abstractions;
using Ludork.Plugins.OfficialRandomMap.Mota;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Plugins.OfficialRandomMap.MapML;

internal sealed record MapInput(
    PluginMapSnapshot Map, string Terrain, string Actors, PluginMapRegion Region, int Wall,
    bool BigMap, bool Blocker, int Seed, int[][] Up, int[][] Down, int[][] Portals);

internal sealed record MapCandidate(
    PluginMapRegionWriteRequest Request, int Seed, int Passed,
    IReadOnlyDictionary<(int X, int Y), string> Markers);

internal static class MapGeneration
{
    public static async Task<MapCandidate> GenerateAsync(IMapEditorHost host, PythonRunner runner, string runs,
        MapInput input, MotaEvaluation catalog, CancellationToken token)
    {
        PluginMapRegion region = input.Region;
        int size = region.Width;
        if (size is not (11 or 13) || region.Height != size || region.X < 0 || region.Y < 0
            || region.X > input.Map.Width - size || region.Y > input.Map.Height - size)
            throw new InvalidDataException("Select an 11×11 or 13×13 region inside the map.");
        PluginMapLayerSnapshot terrain = input.Map.Layers.First(l => l.Name == input.Terrain && l.Visible);
        PluginTilesetSnapshot set = host.ReadTileset(terrain.TilesetKey);
        if (input.Wall < 0 || input.Wall >= set.Passable.Count || set.Passable[input.Wall])
            throw new InvalidDataException("Choose an impassable wall tile.");
        if (!catalog.HasEnemies)
            throw new InvalidDataException("No enemies in the selected directory can be defeated.");
        if (input.Blocker && !catalog.HasBlockers)
            throw new InvalidDataException("No enemy qualifies as a temporary blocker.");
        List<int[]> reserved = [];
        int startX = catalog.StartX - region.X;
        int startY = catalog.StartY - region.Y;
        if (input.Map.Key == catalog.StartMapKey && startX >= 0 && startX < size && startY >= 0 && startY < size
            && !input.Up.Concat(input.Down).Concat(input.Portals).Any(p => p[0] == startX && p[1] == startY))
            reserved.Add([startX, startY]);
        List<int[]> lockedWalls = [];
        List<int[]> lockedGround = [];
        PluginMapLayerSnapshot[] overlays = input.Map.Layers.SkipWhile(layer => layer != terrain)
            .Skip(1).Where(layer => layer.Visible).ToArray();
        if (input.Map.Passage.Count == input.Map.Height)
        {
            for (int y = region.Y; y < region.Y + size; y++)
                for (int x = region.X; x < region.X + size; x++)
                {
                    if (!overlays.Any(layer => layer.Tiles[y][x] is not null || !string.IsNullOrEmpty(layer.AutoTiles[y][x])))
                        continue;
                    List<int[]> locks = input.Map.Passage[y][x].Passable ? lockedGround : lockedWalls;
                    locks.Add([x - region.X, y - region.Y]);
                }
        }
        string group = (input.BigMap ? "bigmap_" : "regular_") + size;
        JsonObject response = await runner.RunAsync(new
        {
            operation = "generate",
            runs,
            group,
            seed = input.Seed,
            up = input.Up,
            down = input.Down,
            portals = input.Portals,
            blocker = input.Blocker,
            lockedWalls,
            lockedGround,
            reserved
        }, token);
        token.ThrowIfCancellationRequested();
        int[][][] grid = response["grid"]?.Deserialize<int[][][]>()
            ?? throw new InvalidDataException("Missing map grid.");
        if (grid.Length != 3 || grid.Any(plane => plane.Length != size || plane.Any(row => row.Length != size)))
            throw new InvalidDataException("Generated map dimensions do not match the selection.");
        IReadOnlyList<PluginMapActorPlacement> actors = catalog.Place(grid, region.X, region.Y, input.Seed);
        Dictionary<(int, int), string> markers = [];
        IReadOnlyList<int?>[] rows = new IReadOnlyList<int?>[size];
        for (int y = 0; y < size; y++)
        {
            int?[] row = new int?[size];
            for (int x = 0; x < size; x++)
            {
                int label = grid[0][y][x];
                if (label == 1)
                    row[x] = input.Wall;
                if (label is 17 or 18 or 19)
                    markers.Add((region.X + x, region.Y + y), label == 17 ? "↑" : label == 18 ? "↓" : "P");
            }
            rows[y] = row;
        }
        if (input.BigMap && input.Map.Layers.Where(l => l.Name != input.Actors)
            .SelectMany(l => l.Actors).Any(a => markers.ContainsKey((a.X, a.Y))))
            throw new InvalidDataException("An Actor on another layer occupies a reserved portal.");
        PluginMapRegionWriteRequest request = new(input.Map.Key, input.Terrain, input.Actors,
            input.Map.Revision, terrain.TilesetKey, region, rows, actors) { RequireOpenGround = true };
        PluginMapWriteResult check = host.ValidateRegion(request);
        if (check.Conflict)
            throw new InvalidDataException("Map changed during generation. Reselect the map and try again.");
        if (!check.Success)
            throw new InvalidDataException(check.Error);
        return new(request, input.Seed, response["passed"]!.GetValue<int>(), markers);
    }

    public static PluginMapSnapshot Preview(IMapEditorHost host, PluginMapSnapshot map, PluginMapRegionWriteRequest request)
    {
        PluginMapRegion r = request.Region;
        List<PluginMapLayerSnapshot> layers = [];
        Dictionary<string, PluginMapActorSnapshot> templates = new(StringComparer.Ordinal);
        foreach (PluginMapLayerSnapshot original in map.Layers)
        {
            PluginMapLayerSnapshot layer = original;
            if (layer.Name == request.TerrainLayerName)
            {
                PluginMapLayerWriteRequest patch = UI.RandomMapLayerPatch.Create(
                    map, layer, new(r.X, r.Y, r.Width, r.Height), request.Tiles);
                layer = layer with { Tiles = patch.Tiles, AutoTiles = patch.AutoTiles };
            }
            if (layer.Name == request.ActorLayerName)
            {
                List<PluginMapActorSnapshot> actors = layer.Actors.Where(a => !Contains(r, a)).ToList();
                foreach (PluginMapActorPlacement p in request.Placements)
                {
                    if (!templates.TryGetValue(p.BlueprintReference, out PluginMapActorSnapshot? template))
                    {
                        template = host.ReadActorBlueprintPreview(p.BlueprintReference);
                        templates.Add(p.BlueprintReference, template);
                    }
                    actors.Add(template with { X = p.X, Y = p.Y });
                }
                layer = layer with { Actors = actors };
            }
            layers.Add(layer);
        }
        return map with { Layers = layers };
    }

    public static bool Contains(PluginMapRegion r, PluginMapActorSnapshot a) =>
        a.X >= r.X && a.X < r.X + r.Width && a.Y >= r.Y && a.Y < r.Y + r.Height;
}
