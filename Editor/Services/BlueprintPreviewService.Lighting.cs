using Avalonia;
using Avalonia.Media;
using Ludork.Models;
using System;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Services;

public sealed partial class BlueprintPreviewService
{
    public ActorLightDescriptor? tryResolveActorLight(string blueprintReference, JsonObject? overrides = null)
    {
        if (BlueprintReference.IsReference(blueprintReference)
            && !gameData.Blueprints.BlueprintsData.ContainsKey(BlueprintReference.NormalizeKey(blueprintReference)))
            return null;
        return tryResolveActorLight(resolveActorClass(blueprintReference, overrides));
    }

    internal ActorLightDescriptor? tryResolveActorLight(ResolvedBlueprintClass resolved)
    {
        ResolvedBlueprintField? field = resolved.ComponentsOfType("Engine.LightComponent").FirstOrDefault();
        if (field?.Value is not JsonObject light || !JsonScalar.Bool(getResolvedValue(resolved, "visible"), true))
            return null;
        JsonObject? defaults = field.BlueprintDefaultValue as JsonObject;
        double radius = JsonScalar.NumberFromText(light["lightRadius"] ?? defaults?["lightRadius"], 16);
        if (!double.IsFinite(radius) || radius <= 0)
            return null;
        (double x, double y) offset = parseVec2(light["lightOffset"] ?? defaults?["lightOffset"], 0, 0);
        (double x, double y) origin = parseVec2(getResolvedValue(resolved, "defaultOrigin"), 0, 0);
        (double x, double y) translation = parseVec2(getResolvedValue(resolved, "defaultTranslation"), 0, 0);
        (double x, double y) scale = parseVec2(getResolvedValue(resolved, "defaultScale"), 1, 1);
        Size bounds = getActorBounds(resolved);
        JsonArray? colour = (light["lightColour"] ?? defaults?["lightColour"]) as JsonArray;
        return new ActorLightDescriptor(
            new Point(bounds.Width * 0.5 + offset.x - origin.x, bounds.Height * 0.5 + offset.y - origin.y),
            new Vector(translation.x, translation.y),
            new Vector(scale.x, scale.y),
            JsonScalar.NumberFromText(getResolvedValue(resolved, "defaultRotation"), 0),
            radius,
            Color.FromArgb(getLightChannel(colour, 3), getLightChannel(colour, 0),
                getLightChannel(colour, 1), getLightChannel(colour, 2)));
    }

    private static byte getLightChannel(JsonArray? colour, int index)
    {
        return colour is not null && index < colour.Count
            ? (byte)Math.Clamp(JsonScalar.NumberFromText(colour[index], 255), 0, 255)
            : (byte)255;
    }
}
