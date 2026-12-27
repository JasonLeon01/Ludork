using Avalonia;
using Avalonia.Media.Imaging;
using Ludork.Services;
using Ludork.Models;
using System;
using System.Collections.Generic;
using System.Text.Json.Nodes;

namespace Ludork.Controls;

public sealed partial class MapPanel
{
    private void reconcileRuntimeActorSelection()
    {
        if (movingRuntimeActorId is not null)
        {
            (string Layer, int Index)? moving = findRuntimeActor(movingRuntimeActorId);
            if (moving is { } candidate && getActorList(candidate.Layer)?[candidate.Index].ParentRuntimeId is not null)
            {
                moving = null;
                capturedPointer?.Capture(null);
            }
            actorMoveLayer = moving?.Layer;
            actorMoveIndex = moving?.Index;
            if (moving is null)
                movingRuntimeActorId = null;
        }
        if (selectedRuntimeActorId is null)
            return;
        (string Layer, int Index)? selected = findRuntimeActor(selectedRuntimeActorId);
        setSelectedActor(selected?.Layer, selected?.Index, true, true);
    }

    private (string Layer, int Index)? findRuntimeActor(string actorId)
    {
        if (CurrentMapDocument?.Actors is not IReadOnlyDictionary<string, IReadOnlyList<MapActorSnapshot>> groups)
            return null;
        foreach (KeyValuePair<string, IReadOnlyList<MapActorSnapshot>> group in groups)
        {
            IReadOnlyList<MapActorSnapshot> actors = group.Value;
            for (int index = 0; index < actors.Count; index++)
                if (string.Equals(actors[index].RuntimeId, actorId, StringComparison.Ordinal))
                    return (group.Key, index);
        }
        return null;
    }

    private (string Layer, int Index)? resolveMapActorHit(string layerName, int? index)
    {
        if (index is not int actorIndex)
            return null;
        (string Layer, int Index) target = (layerName, actorIndex);
        if (!IsRuntimeEditing)
            return target;
        HashSet<string> ancestors = new(StringComparer.Ordinal);
        while (getActorList(target.Layer)?[target.Index].ParentRuntimeId is string parentId)
        {
            if (!ancestors.Add(parentId) || findRuntimeActor(parentId) is not { } parent)
                return null;
            target = parent;
        }
        return target;
    }

    private ActorVisualDescriptor? resolveRuntimeActorVisual(MapActorSnapshot actor)
    {
        if (actor.ReadVisual() is not JsonObject visual
            || visual["texturePath"]?.GetValue<string>() is not string path
            || visual["textureRect"] is not JsonArray rectangle || rectangle.Count != 4)
            return null;
        Bitmap? texture = getActorBitmap(path);
        InstancedSpriteVisual? instances = InstancedSpriteVisual.FromRuntime(visual);
        if (texture is null && instances is null)
            return null;
        PixelRect rect = new(JsonScalar.ParseInt32(rectangle[0]), JsonScalar.ParseInt32(rectangle[1]),
            JsonScalar.ParseInt32(rectangle[2]), JsonScalar.ParseInt32(rectangle[3]));
        return new ActorVisualDescriptor(
            string.IsNullOrEmpty(actor.Blueprint) ? actor.Type : actor.Blueprint,
            path,
            texture?.PixelSize ?? default,
            rect,
            visual["material"]?.GetValue<string>() ?? string.Empty,
            visual["materialParameters"]?.DeepClone() as JsonObject ?? new JsonObject(),
            readRuntimeVector(visual["translation"], default),
            readRuntimeVector(visual["scale"], new Vector(1, 1)),
            readRuntimeVector(visual["origin"], default),
            JsonScalar.NumberFromText(visual["rotation"], 0),
            visual["visible"]?.GetValue<bool>() ?? true,
            false,
            false,
            0.2,
            1)
        {
            SurfaceProperties = SurfacePropertyFields.Read(visual[SurfacePropertyFields.Name]),
            InstancedSprites = instances,
        };
    }

    private static Vector readRuntimeVector(JsonNode? value, Vector fallback)
        => value is JsonArray entries && entries.Count == 2
            ? new Vector(JsonScalar.NumberFromText(entries[0], fallback.X), JsonScalar.NumberFromText(entries[1], fallback.Y))
            : fallback;
}
