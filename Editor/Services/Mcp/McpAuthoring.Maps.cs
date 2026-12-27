using Ludork.Models;
using Ludork.Plugin.Abstractions;
using Ludork.Services.Plugins;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services.Mcp;

internal static partial class McpAuthoring
{
    private static IEnumerable<McpTool> mapTools()
    {
        JsonObject key = McpSchema.String("Map key, including the world prefix for child maps.");
        JsonObject layer = McpSchema.String("Layer name.");
        JsonObject x = McpSchema.Integer("Zero-based column.");
        JsonObject y = McpSchema.Integer("Zero-based row.");
        JsonObject cell = McpSchema.Object(("x", x, true), ("y", y, true),
            ("tile", McpSchema.Integer("Zero-based tileset index."), false), ("autoTile", McpSchema.String("AutoTile key."), false));
        yield return new McpTool("map_paint", "Paint cells on a visible map layer. Omit tile and autoTile to erase a cell.",
            McpAccess.Edit, McpSchema.Object(("key", key, true), ("layer", layer, true), ("cells", arraySchema(cell), true),
                ("tileset", McpSchema.String("Must match the bound tileset, or bind an unassigned layer."), false)),
            (context, args, token) => changeMapAsync(context, args, paint, token));
        JsonObject region = McpSchema.Object(("x", x, true), ("y", y, true),
            ("width", McpSchema.Integer("Positive region width."), true),
            ("height", McpSchema.Integer("Positive region height."), true));
        JsonObject placement = McpSchema.Object(("x", x, true), ("y", y, true),
            ("blueprint", McpSchema.String("Actor Blueprint key or class reference."), true));
        yield return new McpTool("map_replace_region",
            "Replace terrain and all Actors in a rectangle on two visible layers, which may be the same. "
            + "Clears AutoTiles, removes existing Actor tags and overrides, and places Actors at absolute map coordinates. "
            + "One unsaved edit. An empty placements array clears the region's Actors.",
            McpAccess.Edit, McpSchema.Object(("key", key, true), ("terrainLayer", layer, true), ("actorLayer", layer, true),
                ("tileset", McpSchema.String("Expected tileset bound to the terrain layer."), true),
                ("baseRevision", McpSchema.String("Optional map snapshot revision from a plug-in preview."), false),
                ("region", region, true),
                ("tiles", arraySchema(arraySchema(McpSchema.Integer("Region rows, then columns. Tile index or -1 to clear."))), true),
                ("placements", new JsonObject { ["type"] = "array", ["items"] = placement }, true),
                ("requireOpenGround", McpSchema.Boolean("Require cleared cells to be open and mutually traversable along shared edges, and painted cells blocked."), false)),
            (context, args, token) => changeMapAsync(context, args, replaceRegion, token));
        JsonObject actor = McpSchema.Object(
            ("op", McpSchema.String("Operation.", "add", "move", "rename", "override", "removeOverride", "remove"), true),
            ("layer", layer, true), ("tag", McpSchema.String("Required for existing Actors, optional desired tag for additions."), false),
            ("x", x, false), ("y", y, false), ("blueprint", McpSchema.String("Actor Blueprint key for add."), false),
            ("name", McpSchema.String("New tag for rename or field for removeOverride."), false),
            ("overrides", objectSchema("Actor attributes, including componentOverrides keyed by existing component name. Supply the complete override dictionary. Map instances cannot change component composition. " + InstancedSpriteGuidance), false));
        yield return new McpTool("map_actors", "Apply ordered Actor edits atomically. Add and move require x and y. Returns resulting tags.",
            McpAccess.Edit, McpSchema.Object(("key", key, true), ("edits", arraySchema(actor), true)),
            (context, args, token) => changeMapAsync(context, args, actors, token));
        JsonObject layerEdit = McpSchema.Object(
            ("op", McpSchema.String("Operation.", "add", "rename", "remove", "reorder", "visible", "tileset"), true),
            ("layer", layer, true), ("name", McpSchema.String("New name, reorder target or tileset key."), false),
            ("after", McpSchema.String("Optional insertion point for add."), false), ("visible", McpSchema.Boolean("Layer visibility."), false));
        yield return new McpTool("map_layers", "Apply ordered layer operations. Removing a layer also removes its tiles and Actors.",
            McpAccess.Edit, McpSchema.Object(("key", key, true), ("edits", arraySchema(layerEdit), true)),
            (context, args, token) => changeMapAsync(context, args, layers, token));
        yield return new McpTool("world_place", "Place or move a child map at x,y, or remove its placement while keeping the child.",
            McpAccess.Edit, McpSchema.Object(("key", McpSchema.String("World key."), true),
                ("child", McpSchema.String("Full child map key, e.g. World/Room."), true),
                ("x", x, false), ("y", y, false), ("remove", McpSchema.Boolean("Remove placement."), false)),
            (context, args, token) => context.Data.runResourceOperationAsync<object>(store =>
            {
                token.ThrowIfCancellationRequested();
                string world = text(args, "key");
                string child = text(args, "child");
                CheckKey(store, "WorldMaps", world);
                CheckKey(store, "Maps", child);
                bool remove = args["remove"]?.GetValue<bool>() == true;
                require(!remove || !args.ContainsKey("x") && !args.ContainsKey("y"), "Remove a placement without coordinates.");
                WorldMapMutationResult result = remove ? store.Worlds.RemoveWorldPlacement(world, child)
                    : store.Worlds.UpdateWorldPlacement(world, child, integer(args, "x"), integer(args, "y"));
                require(result.Success, result.Details);
                WorldMapValidationResult validation = store.Worlds.ValidateWorldMap(world);
                return new { key = world, child, removed = remove, issues = validation.Issues };
            }, _ => true, null));
    }

    private static Task<object> changeMapAsync(McpContext context, JsonObject args,
        Func<ProjectDataStore, string, JsonObject, object> run, CancellationToken token)
    {
        string key = text(args, "key");
        return context.Data.runResourceOperationAsync(store =>
        {
            token.ThrowIfCancellationRequested();
            CheckKey(store, "Maps", key);
            if (store.Maps.getMap(key) is null)
                throw new McpException("not_found", $"Map {key} not found.");
            object result = run(store, key, args);
            JsonObject map = store.Maps.getMap(key)!;
            checkErrors(store.getLoadedMapBlueprintErrors([(key, map)], new InstancedSpriteValidation(store)).Values);
            checkErrors(ProjectDataStore.validateGameAssetPaths("Maps", key, map, store.GetReferenceSection("Materials")));
            token.ThrowIfCancellationRequested();
            return result;
        }, _ => true, null);
    }

    private static void editMap(ProjectDataStore store, string section, string key, JsonObject fields, bool create)
    {
        if (fields.ContainsKey("fog"))
        {
            List<WorldMapValidationIssue> issues = [];
            WorldMapValidationService.validateFog(fields, issues);
            checkErrors(issues.Select(issue => issue.Message));
        }
        onlyResourceFields(fields, section);
        if (section == "WorldMaps")
        {
            WorldMapInfo world = create ? new WorldMapInfo { DirectoryName = key, WorldName = key } : store.Worlds.getWorldMapInfo(key)!;
            if (fields.ContainsKey("name")) world.WorldName = text(fields, "name");
            if (fields.ContainsKey("width")) world.Width = integer(fields, "width");
            if (fields.ContainsKey("height")) world.Height = integer(fields, "height");
            if (fields.ContainsKey("fog")) world.Fog = objectField(fields, "fog");
            if (fields.ContainsKey("panorama")) world.Panorama = stringField(fields, "panorama");
            if (create)
                require(store.Worlds.CreateWorldMap(key, world), $"Cannot create world {key}.");
            else
            {
                WorldMapMutationResult result = store.Worlds.UpdateWorldMap(key, world);
                require(result.Success, result.Details);
            }
            return;
        }
        MapInfo info = create ? new MapInfo { FileName = Path.GetFileName(key), MapName = Path.GetFileName(key) } : store.Maps.getMapInfo(key)!;
        if (fields.ContainsKey("name")) info.MapName = text(fields, "name");
        if (fields.ContainsKey("width")) info.Width = integer(fields, "width");
        if (fields.ContainsKey("height")) info.Height = integer(fields, "height");
        if (fields.ContainsKey("fog")) info.Fog = objectField(fields, "fog");
        if (fields.ContainsKey("panorama")) info.Panorama = stringField(fields, "panorama");
        if (fields.ContainsKey("bgm")) info.Bgm = stringField(fields, "bgm");
        if (fields.ContainsKey("bgs")) info.Bgs = stringField(fields, "bgs");
        if (fields.ContainsKey("bgmFilter")) info.BgmFilter = objectField(fields, "bgmFilter");
        if (fields.ContainsKey("bgsFilter")) info.BgsFilter = objectField(fields, "bgsFilter");
        if (fields.ContainsKey("ambientLight"))
        {
            if (fields["ambientLight"] is not JsonArray { Count: 4 } colour
                || colour.Any(item => item is not JsonValue value || !value.TryGetValue(out int channel) || channel is < 0 or > 255))
                throw invalid("ambientLight requires [red,green,blue,alpha] with values from 0 to 255.");
            info.AmbientLight = colour;
        }
        require(MapDataService.isValidMapSize(info.Width, info.Height), "Map dimensions must be in the range 1 to 32768.");
        if (create || fields.ContainsKey("width") || fields.ContainsKey("height"))
        {
            int layers = create ? 2 : store.Maps.getLayerNames(key).Count;
            long gridBytes = (long)info.Width * info.Height * layers * 2 * IntPtr.Size;
            require(gridBytes <= GC.GetGCMemoryInfo().TotalAvailableMemoryBytes - GC.GetTotalMemory(false),
                "The map's tile grids exceed available memory.");
        }
        if (!create && store.Maps.GetMapResizeRemovals(key, info.Width, info.Height).Count > 0)
            throw invalid("Move or remove Actors outside the new bounds before resizing this map.");
        bool success = !create ? store.Maps.UpdateMap(key, info) : key.Contains('/')
            ? key.Count(c => c == '/') == 1 && store.Worlds.CreateWorldChildMap(key.Split('/')[0], info)
            : store.Maps.CreateMap(info);
        require(success, $"Cannot {(create ? "create" : "update")} map {key}. Check the key, size and world composition.");
    }

    private static string stringField(JsonObject fields, string name) =>
        JsonScalar.String(fields[name]) ?? throw invalid($"{name} must be a string.");

    private static object paint(ProjectDataStore store, string key, JsonObject args)
    {
        string layer = text(args, "layer");
        JsonObject map = store.Maps.getMap(key)!;
        if (map["layers"]?[layer] is not JsonObject target || target["visible"]?.GetValue<bool>() == false)
            throw invalid($"Missing or hidden layer {layer}.");
        string bound = store.Maps.getLayerTilesetKey(key, layer) ?? string.Empty;
        string tileset = args.ContainsKey("tileset") ? text(args, "tileset") : bound;
        require(bound.Length == 0 || tileset == bound, $"Layer {layer} is bound to {bound}.");
        List<MapTileEdit> cells = [];
        int? count = null;
        foreach (JsonObject cell in items(args, "cells"))
        {
            int x = integer(cell, "x");
            int y = integer(cell, "y");
            require(MapDataService.isMapPositionValid(map, x, y), $"Cell ({x},{y}) is outside {key}.");
            int? tile = cell["tile"]?.GetValue<int>();
            string? auto = cell["autoTile"]?.GetValue<string>();
            if (tile.HasValue)
            {
                if (!store.GetReferenceSection("Tilesets").TryGetValue(tileset, out JsonObject? data))
                    throw invalid($"Missing tileset {tileset}.");
                count ??= tileCount(store, data);
                require(tile >= 0 && tile < count, $"Tile {tile} is outside tileset {tileset}.");
            }
            if (auto is not null && !store.Assets.AutoTileData.ContainsKey(auto))
                throw invalid($"Missing AutoTile {auto}.");
            cells.Add(new MapTileEdit(x, y, tile, auto));
        }
        bool changed = store.Maps.PaintMapCells(key, layer, cells, tileset);
        return new { key, layer, cells = cells.Count, changed };
    }

    private static object replaceRegion(ProjectDataStore store, string key, JsonObject args)
    {
        JsonObject bounds = objectField(args, "region");
        PluginMapRegion region = new(integer(bounds, "x"), integer(bounds, "y"),
            integer(bounds, "width"), integer(bounds, "height"));
        string tileset = text(args, "tileset");
        CheckKey(store, "Tilesets", tileset);
        List<IReadOnlyList<int?>> tiles = [];
        foreach (JsonArray row in args["tiles"]!.AsArray().Cast<JsonArray>())
            tiles.Add(row.Select(cell => cell!.GetValue<int>()).Select(tile => tile == -1 ? (int?)null : tile).ToArray());
        List<PluginMapActorPlacement> placements = [];
        foreach (JsonObject placement in args["placements"]!.AsArray().Cast<JsonObject>())
        {
            string reference = text(placement, "blueprint");
            CheckKey(store, "Blueprints", BlueprintReference.NormalizeKey(reference));
            placements.Add(new PluginMapActorPlacement(reference, integer(placement, "x"), integer(placement, "y")));
        }
        string revision = args.ContainsKey("baseRevision") ? text(args, "baseRevision")
            : MapEditorHostBridge.createRevision(store.Maps.getMap(key)!);
        PluginMapRegionWriteRequest request = new(key, text(args, "terrainLayer"), text(args, "actorLayer"),
            revision, tileset, region, tiles, placements)
        {
            RequireOpenGround = args["requireOpenGround"]?.GetValue<bool>() == true,
        };
        PluginMapWriteResult result = MapEditorHostBridge.PrepareRegion(store, request,
            data => tileCount(store, data), out JsonObject? candidate);
        if (result.Conflict)
            throw new McpException("revision_conflict", "The map or terrain tileset changed. Refresh the preview.");
        require(result.Success, result.Error);
        store.Maps.ApplyMapCandidate(key, candidate!);
        return new { key, region, placed = placements.Count };
    }

    private static object layers(ProjectDataStore store, string key, JsonObject args)
    {
        MapDataService maps = store.Maps;
        foreach (JsonObject edit in items(args, "edits"))
        {
            string op = text(edit, "op");
            string layer = text(edit, "layer");
            if (op == "remove")
                only(edit, "op", "layer");
            else
                only(edit, "op", "layer", op switch { "add" => "after", "visible" => "visible", _ => "name" });
            if (edit.ContainsKey("after"))
                require(maps.getLayerNames(key).Contains(text(edit, "after")), "The layer insertion target does not exist.");
            bool changed = op switch
            {
                "add" => maps.addEmptyLayer(key, layer, JsonScalar.String(edit["after"])),
                "rename" => maps.renameLayer(key, layer, text(edit, "name")),
                "remove" => maps.removeLayer(key, layer),
                "reorder" => maps.reorderLayers(key, layer, text(edit, "name")),
                "tileset" => maps.setLayerTilesetKey(key, layer, text(edit, "name")),
                "visible" => maps.SetLayerVisible(key, layer, edit["visible"]?.GetValue<bool>() ?? throw invalid("visible is required.")),
                _ => throw invalid($"Unknown layer operation: {op}.")
            };
            require(changed, $"Layer operation {op} did not change {key}/{layer}.");
        }
        return new { key, layers = maps.getLayerNames(key) };
    }

    private static object actors(ProjectDataStore store, string key, JsonObject args)
    {
        MapDataService maps = store.Maps;
        List<string> tags = [];
        long gesture = store.BeginHistoryGesture();
        try
        {
            foreach (JsonObject edit in items(args, "edits"))
            {
                string op = text(edit, "op");
                string layer = text(edit, "layer");
                string? tag = JsonScalar.String(edit["tag"]);
                JsonObject map = maps.getMap(key)!;
                if (op == "add")
                {
                    only(edit, "op", "layer", "tag", "blueprint", "x", "y", "overrides");
                    string blueprint = text(edit, "blueprint");
                    CheckKey(store, "Blueprints", blueprint);
                    string reference = BlueprintReference.ToReference(blueprint);
                    require(store.Blueprints.ContainsReference(reference) && store.BlueprintClasses.IsDerivedFrom(reference, "Engine.Actor"),
                        $"Expected an Actor Blueprint, got {reference}.");
                    int index = maps.AddMapActor(key, layer, MapDocumentCodec.CreateActor(reference), integer(edit, "x"), integer(edit, "y"),
                        edit["overrides"] as JsonObject) ?? throw invalid($"Cannot add Actor to {layer}. Check the layer and position.");
                    string generated = map["actors"]![layer]![index]!["tag"]!.GetValue<string>();
                    tag = tag is null ? generated : maps.RenameMapActorTag(key, layer, index, generated, text(edit, "tag"));
                }
                else
                {
                    tag = text(edit, "tag");
                    MapActorReference actor = new(layer, tag);
                    JsonArray? entries = map["actors"]?[layer] as JsonArray;
                    int index = entries?.ToList().FindIndex(item => JsonScalar.String(item?["tag"]) == tag) ?? -1;
                    require(index >= 0, $"Missing Actor {layer}/{tag}.");
                    switch (op)
                    {
                        case "move":
                            only(edit, "op", "layer", "tag", "x", "y");
                            require(maps.MoveMapActors(key, [new MapActorPositionEdit(actor, integer(edit, "x"), integer(edit, "y"))]),
                                $"Cannot move {tag}.");
                            break;
                        case "rename":
                            only(edit, "op", "layer", "tag", "name");
                            tag = maps.RenameMapActorTag(key, layer, index, tag, text(edit, "name"));
                            break;
                        case "override":
                            only(edit, "op", "layer", "tag", "overrides");
                            MapActorOverrideEdit[] overrides = objectField(edit, "overrides")
                                .Select(pair => new MapActorOverrideEdit(actor, pair.Key, pair.Value)).ToArray();
                            require(maps.ApplyMapActorOverrides(key, overrides), $"Cannot override fields of {tag}.");
                            break;
                        case "removeOverride":
                            only(edit, "op", "layer", "tag", "name");
                            require(maps.RemoveMapActorOverrides(key, layer, index, tag, text(edit, "name")), $"Cannot remove override on {tag}.");
                            break;
                        case "remove":
                            only(edit, "op", "layer", "tag");
                            require(maps.DeleteMapActors(key, [actor]), $"Cannot remove {tag}.");
                            continue;
                        default:
                            throw invalid($"Unknown Actor operation: {op}.");
                    }
                }
                tags.Add(tag ?? throw invalid("Cannot assign Actor tag."));
            }
        }
        finally
        {
            store.EndHistoryGesture(gesture);
        }
        return new { key, tags };
    }
}
