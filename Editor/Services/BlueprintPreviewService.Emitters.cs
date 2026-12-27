using Avalonia;
using Ludork.Models;
using System.Collections.Generic;
using System.Text.Json.Nodes;

namespace Ludork.Services;

public sealed partial class BlueprintPreviewService
{
    internal IEnumerable<ActorEmitterDescriptor> ResolveActorEmitters(ResolvedBlueprintClass resolved)
    {
        foreach (ResolvedBlueprintField field in resolved.ComponentsOfType("Engine.EmitterComponent"))
            if (resolveEmitter(resolved, field) is ActorEmitterDescriptor emitter)
                yield return emitter;
    }

    private ActorEmitterDescriptor? resolveEmitter(ResolvedBlueprintClass resolved, ResolvedBlueprintField field)
    {
        if (field.Value is not JsonObject emitter)
            return null;
        JsonObject? defaults = field.BlueprintDefaultValue as JsonObject;
        string resource = (emitter["resource"] ?? defaults?["resource"])?.GetValue<string>() ?? string.Empty;
        if (resource.Length == 0)
            return null;
        (double x, double y) anchor = parseVec2(emitter["anchor"] ?? defaults?["anchor"], 0.5, 0.5);
        (double x, double y) offset = parseVec2(emitter["offset"] ?? defaults?["offset"], 0, 0);
        (double x, double y) scale = parseVec2(emitter["scale"] ?? defaults?["scale"], 1, 1);
        return new ActorEmitterDescriptor(
            field.Name, resource,
            new Vector(anchor.x, anchor.y),
            new Vector(offset.x, offset.y),
            JsonScalar.NumberFromText(emitter["rotation"] ?? defaults?["rotation"], 0),
            new Vector(scale.x, scale.y),
            JsonScalar.Bool(emitter["beforeActor"] ?? defaults?["beforeActor"], false),
            getActorBounds(resolved));
    }
}
