using Avalonia;
using Ludork.Services;
using System;
using System.Collections.Generic;
using System.Text.Json.Nodes;

namespace Ludork.Controls;

internal sealed class InstancedSpriteBounds
{
    private readonly List<Rect> instances = [];

    public InstancedSpriteBounds(InstancedSpriteVisual visual, PixelSize textureSize)
    {
        foreach (JsonNode? item in visual.Instances)
        {
            if (item is not JsonObject instance || !JsonScalar.Bool(instance["visible"], true))
                continue;
            Vector scale = vector(instance["scale"], new Vector(1, 1));
            if (scale.X == 0 || scale.Y == 0)
                continue;
            Vector position = vector(instance["position"], default);
            Vector origin = vector(instance["origin"], default);
            double rotation = JsonScalar.NumberFromText(instance["rotation"], 0);
            JsonArray? frame = instance["textureRect"] as JsonArray;
            double width = frame?.Count == 4 ? Math.Abs(JsonScalar.NumberFromText(frame[2], 0)) : 0;
            double height = frame?.Count == 4 ? Math.Abs(JsonScalar.NumberFromText(frame[3], 0)) : 0;
            if (width == 0 && height == 0)
            {
                width = textureSize.Width;
                height = textureSize.Height;
            }
            Matrix transform = Matrix.CreateScale(scale.X, scale.Y)
                * Matrix.CreateRotation(rotation * Math.PI / 180)
                * Matrix.CreateTranslation(position.X, position.Y);
            Rect bounds = new Rect(-origin.X, -origin.Y, width, height).TransformToAABB(transform);
            Bounds = instances.Count == 0 ? bounds : Bounds.Union(bounds);
            instances.Add(bounds);
        }
    }

    public Rect Bounds { get; }

    public bool Contains(Point point)
    {
        if (Bounds.Contains(point))
            foreach (Rect bounds in instances)
                if (bounds.Contains(point))
                    return true;
        return false;
    }

    private static Vector vector(JsonNode? value, Vector fallback) =>
        value is JsonArray { Count: 2 } point
            ? new Vector(JsonScalar.NumberFromText(point[0], fallback.X), JsonScalar.NumberFromText(point[1], fallback.Y))
            : fallback;
}
