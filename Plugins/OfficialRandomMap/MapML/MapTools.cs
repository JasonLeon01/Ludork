using Ludork.Plugin.Abstractions;
using Ludork.Plugins.OfficialRandomMap.Mota;
using System;
using System.Collections.Concurrent;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Plugins.OfficialRandomMap.MapML;

internal sealed class MapTools(string pluginDirectory, string dataDirectory)
{
    private sealed record Pending(string Id, string Revision, JsonObject Arguments);
    private readonly ConcurrentDictionary<string, Pending> previews = new();

    public PluginToolset Create()
    {
        JsonObject fields = new()
        {
            ["key"] = field("string", "Existing map key."),
            ["terrainLayer"] = field("string", "Visible layer to paint."),
            ["actorLayer"] = field("string", "Visible layer whose Actors inside the region will all be replaced."),
            ["wall"] = field("integer", "Impassable wall tile index in the terrain layer's tileset."),
            ["x"] = field("integer", "Region origin column, zero-based. Default 0."),
            ["y"] = field("integer", "Region origin row, zero-based. Default 0."),
            ["size"] = new JsonObject { ["type"] = "integer", ["enum"] = new JsonArray(11, 13) },
            ["bigmap"] = field("boolean", "Reserve portals instead of stairs. Default false."),
            ["blocker"] = field("boolean", "Include one temporary blocker. Default false."),
            ["seed"] = field("integer", "Positive seed. Random if omitted."),
            ["up"] = points("Upstairs"),
            ["down"] = points("Downstairs"),
            ["portals"] = points("Open portal positions"),
            ["player"] = new JsonObject { ["type"] = "string", ["enum"] = new JsonArray("initial", "manual", "save") },
            ["hp"] = field("integer", "Manual HP, positive."),
            ["attack"] = field("integer", "Manual ATK, nonnegative."),
            ["defense"] = field("integer", "Manual DEF, nonnegative."),
            ["save"] = field("string", "File name of a .json or .ldc save in the project's save directory."),
            ["playerKey"] = field("string", "Saved player key. Defaults to the first player."),
            ["enemies"] = field("string", "Enemy folder under Data/Blueprints, including its subfolders. Use a relative path without links, e.g. Enemies/Area1. Default Enemies."),
            ["items"] = field("string", "Item folder relative to Data/Blueprints. Default Items includes Consumables.")
        };
        return new("ai",
        [
            new("preview", "Generate a local MapML candidate without writing. Configure Python and weights in the Random Map Designer first. Poll task_status for the preview ID and replacement details.",
                PluginToolAccess.Run, schema(fields, "key", "terrainLayer", "actorLayer", "wall", "size"), previewAsync),
            new("apply", "Replace terrain and all Actors in the reviewed region with the latest preview in this project. One unsaved edit.",
                PluginToolAccess.Edit, schema(new JsonObject { ["previewId"] = field("string", "ID from the preview task output.") }, "previewId"), applyAsync)
        ]);
    }

    private static JsonObject field(string type, string description) =>
        new() { ["type"] = type, ["description"] = description };

    private static JsonObject schema(JsonObject fields, params string[] required) => new()
    {
        ["type"] = "object", ["additionalProperties"] = false, ["properties"] = fields,
        ["required"] = JsonSerializer.SerializeToNode(required)
    };

    private static JsonObject points(string name) => new()
    {
        ["type"] = "array", ["description"] = name + ". Region-relative cells. Omit for random positions.",
        ["items"] = schema(new JsonObject { ["x"] = field("integer", "Column"), ["y"] = field("integer", "Row") }, "x", "y")
    };

    private async Task<JsonNode?> previewAsync(PluginToolContext context, JsonObject args, CancellationToken token)
    {
        IMapEditorHost host = context.MapEditorHost;
        string project = host.ProjectPath;
        previews.TryRemove(project, out _);
        PythonSettings settings = PythonSettings.Read(dataDirectory);
        ModelCache cache = new(dataDirectory);
        ModelRelease? model = await cache.CachedAsync(token);
        if (model is null || !File.Exists(settings.Interpreter))
        {
            context.WriteLine("Open AI Map Generation to configure local Python and download the model.");
            throw new InvalidOperationException();
        }
        string read(string key, string fallback = "") => args[key]?.GetValue<string>() ?? fallback;
        int number(string key, int fallback = 0) => args[key]?.GetValue<int>() ?? fallback;
        int[][] coordinates(string key) => (args[key]?.AsArray() ?? []).Select(p =>
            new[] { p!["x"]!.GetValue<int>(), p["y"]!.GetValue<int>() }).ToArray();
        string mode = read("player", "initial");
        string path = "";
        if (mode == "save")
        {
            string name = read("save");
            if (name.Length == 0 || name.IndexOfAny(['/', '\\', ':']) >= 0 || Path.GetFileName(name) != name)
                throw new InvalidDataException("Invalid save name.");
            string directory = await host.GetSaveDirectoryAsync(token);
            path = Path.Combine(directory, name);
            if (!File.Exists(path) || new FileInfo(path).LinkTarget is not null
                || new DirectoryInfo(directory).LinkTarget is not null)
                throw new InvalidDataException("Invalid save file.");
        }
        MotaOptions options = new(mode, path, read("playerKey"), number("hp", -1), number("attack", -1),
            number("defense", -1), read("enemies", "Enemies"), read("items", "Items"));
        int size = number("size");
        PluginMapSnapshot map = host.ReadMap(read("key"));
        MapInput input = new(map, read("terrainLayer"), read("actorLayer"),
            new(number("x"), number("y"), size, size), number("wall"), args["bigmap"]?.GetValue<bool>() ?? false,
            args["blocker"]?.GetValue<bool>() ?? false, number("seed", RandomNumberGenerator.GetInt32(1, int.MaxValue)),
            coordinates("up"), coordinates("down"), coordinates("portals"));
        context.WriteLine("Evaluating project Blueprints and the reference player.");
        MotaEvaluation catalog = await new MotaCatalog(host, pluginDirectory).EvaluateAsync(options, token);
        context.WriteLine($"Generating with {model.Tag}.");
        MapCandidate candidate = await MapGeneration.GenerateAsync(host, new PythonRunner(pluginDirectory, settings.Interpreter),
            cache.Runs(model), input, catalog, token);
        PluginMapRegionWriteRequest request = candidate.Request;
        JsonObject edit = JsonSerializer.SerializeToNode(new
        {
            key = map.Key, terrainLayer = input.Terrain, actorLayer = input.Actors,
            tileset = request.ExpectedTilesetKey, baseRevision = request.BaseRevision,
            region = new { x = input.Region.X, y = input.Region.Y, width = size, height = size },
            tiles = request.Tiles.Select(row => row.Select(tile => tile ?? -1)),
            placements = request.Placements.Select(p => new { blueprint = p.BlueprintReference, x = p.X, y = p.Y }),
            requireOpenGround = true
        })!.AsObject();
        string previewId = Guid.NewGuid().ToString("N");
        token.ThrowIfCancellationRequested();
        previews[project] = new(previewId, context.Revision, edit);
        return new JsonObject
        {
            ["previewId"] = previewId,
            ["model"] = model.Tag,
            ["seed"] = candidate.Seed,
            ["removed"] = map.Layers.Single(l => l.Name == input.Actors).Actors.Count(a => MapGeneration.Contains(input.Region, a)),
            ["markers"] = JsonSerializer.SerializeToNode(candidate.Markers.Select(p => new { x = p.Key.X, y = p.Key.Y, kind = p.Value })),
            ["replacement"] = edit.DeepClone()
        };
    }

    private Task<JsonNode?> applyAsync(PluginToolContext context, JsonObject args, CancellationToken token)
    {
        token.ThrowIfCancellationRequested();
        string key = context.MapEditorHost.ProjectPath;
        if (!previews.TryGetValue(key, out Pending? pending) || pending.Id != args["previewId"]?.GetValue<string>()
            || pending.Revision != context.Revision || !previews.TryRemove(new(key, pending)))
            throw new InvalidOperationException("Preview expired. Generate a new preview.");
        return Task.FromResult<JsonNode?>(new JsonObject
        {
            ["operation"] = "map_replace_region", ["arguments"] = pending.Arguments
        });
    }
}
