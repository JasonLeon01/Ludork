using Avalonia;
using Ludork.Controls;
using Ludork.Models;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Services;

public sealed partial class MapPreviewSceneBuilder
{
    private void appendChildActors(string region, int offsetX, int offsetY, string layer, JsonObject map, JsonObject actor,
        JsonArray sprites, JsonArray lights, ResolvedBlueprintClass resolved, HashSet<string>? ancestors)
    {
        foreach (ResolvedBlueprintField component in resolved.ComponentsOfType(BlueprintClassResolver.ChildActorType))
        {
            if (component.Value is not JsonObject fields
                || JsonScalar.String(fields["className"])?.Trim() is not { Length: > 0 } path)
                continue;
            ancestors ??= new(StringComparer.Ordinal) { resolved.ClassReference };
            if (ancestors.Contains(path) || BlueprintReference.IsReference(path)
                && !gameData.Blueprints.ContainsReference(path))
                continue;
            ResolvedBlueprintClass child = preview.resolveActorClass(path, null);
            if (!ancestors.Add(child.ClassReference))
                continue;
            double size = gameData.Configs.getCellSize();
            JsonArray? relative = fields["relativePosition"] as JsonArray;
            JsonArray position = actor["position"]!.AsArray();
            JsonObject instance = new()
            {
                ["bp"] = path,
                ["tag"] = actor["tag"] + "/child/" + component.Name.Replace("%", "%25").Replace("/", "%2F"),
                ["position"] = new JsonArray(JsonScalar.FiniteNumber(position[0]) + JsonScalar.FiniteNumber(relative?[0]) / size,
                    JsonScalar.FiniteNumber(position[1]) + JsonScalar.FiniteNumber(relative?[1]) / size)
            };
            appendActor(region, offsetX, offsetY, layer, map, instance, sprites, lights, child, ancestors);
            ancestors.Remove(child.ClassReference);
        }
    }

    internal (JsonObject Scene, Rect View) BuildComponentPreview(ResolvedBlueprintClass resolved)
    {
        using IDisposable batch = preview.BeginResolutionBatch();
        int size = gameData.Configs.getCellSize();
        JsonArray sprites = [];
        JsonArray lights = [];
        JsonObject map = new()
        {
            ["width"] = 3, ["height"] = 3, ["layers"] = new JsonObject { ["default"] = new JsonObject() },
        };
        JsonObject actor = new()
        {
            ["tag"] = "Preview", ["bp"] = resolved.ClassReference, ["position"] = new JsonArray(1, 1)
        };
        appendActor("Preview", 0, 0, "default", map, actor, sprites, lights, resolved);
        JsonObject scene = new()
        {
            ["world"] = false, ["width"] = 3, ["height"] = 3, ["cellSize"] = size,
            ["layerOrder"] = new JsonArray("default"),
            ["regions"] = new JsonArray(new JsonObject { ["id"] = "Preview", ["map"] = map }),
            ["sprites"] = sprites, ["lights"] = lights, ["particles"] = captureParticles(sprites),
            ["tilesets"] = new JsonObject(), ["autoTiles"] = new JsonObject(),
            ["ambientLight"] = new JsonArray(144, 144, 144, 255),
        };
        Rect bounds = default;
        foreach (JsonObject sprite in sprites.OfType<JsonObject>())
        {
            JsonArray rect = sprite["textureRect"]!.AsArray();
            JsonArray position = sprite["position"]!.AsArray();
            JsonArray scale = sprite["scale"]!.AsArray();
            JsonArray origin = sprite["origin"]!.AsArray();
            JsonArray translation = sprite["translation"]!.AsArray();
            double sx = JsonScalar.FiniteNumber(scale[0]);
            double sy = JsonScalar.FiniteNumber(scale[1]);
            double width = JsonScalar.FiniteNumber(rect[2]);
            double height = JsonScalar.FiniteNumber(rect[3]);
            Matrix transform = Matrix.CreateTranslation(-JsonScalar.FiniteNumber(origin[0]), -JsonScalar.FiniteNumber(origin[1]))
                * Matrix.CreateScale(sx, sy)
                * Matrix.CreateRotation(JsonScalar.FiniteNumber(sprite["rotation"]) * Math.PI / 180)
                * Matrix.CreateTranslation(JsonScalar.FiniteNumber(position[0]) + JsonScalar.FiniteNumber(translation[0]),
                    JsonScalar.FiniteNumber(position[1]) + JsonScalar.FiniteNumber(translation[1]));
            Rect area = width > 0 && height > 0 && JsonScalar.String(sprite["texturePath"]) is { Length: > 0 }
                ? new Rect(0, 0, width, height).TransformToAABB(transform) : default;
            if (InstancedSpriteVisual.FromRuntime(sprite) is InstancedSpriteVisual group)
            {
                InstancedSpriteBounds instances = new(group, preview.GetAtlasSize(group.Texture));
                if (instances.Bounds != default)
                    area = area.Union(instances.Bounds.TransformToAABB(transform));
            }
            if (sprite["emitters"] is JsonArray emitters)
            {
                foreach (JsonObject emitter in emitters.OfType<JsonObject>())
                {
                    JsonArray anchor = emitter["anchor"]!.AsArray();
                    JsonArray offset = emitter["offset"]!.AsArray();
                    JsonArray emitterBounds = emitter["bounds"]!.AsArray();
                    Point centre = transform.Transform(new Point(
                        JsonScalar.FiniteNumber(emitterBounds[0]) * JsonScalar.FiniteNumber(anchor[0]) + JsonScalar.FiniteNumber(offset[0]),
                        JsonScalar.FiniteNumber(emitterBounds[1]) * JsonScalar.FiniteNumber(anchor[1]) + JsonScalar.FiniteNumber(offset[1])));
                    area = area.Union(new Rect(centre.X - size / 2.0, centre.Y - size / 2.0, size, size));
                }
            }
            bounds = bounds == default ? area : bounds.Union(area);
        }
        double side = Math.Max(size, Math.Max(bounds.Width, bounds.Height)) * 1.45;
        return (scene, new Rect(bounds.Center.X - side / 2, bounds.Center.Y - side / 2, side, side));
    }
}
