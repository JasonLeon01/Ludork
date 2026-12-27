using Ludork.Models;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Services;

public sealed partial class BlueprintDataService
{
    private LuaMetadataService? attributeMetadata;

    public bool AddBlueprintAttribute(string key, string name, JsonObject? definition, JsonNode? value)
    {
        key = ProjectDataStore.normalizeJsonKey(key);
        if (!blueprintDocuments.TryGetValue(key, out JsonObject? current))
            return false;
        JsonObject next = (JsonObject)current.DeepClone();
        JsonObject attrs = next["attrs"] as JsonObject ?? [];
        if (attrs.ContainsKey(name))
            return false;
        attrs[name] = value?.DeepClone();
        next["attrs"] = attrs;
        if (definition is not null)
        {
            JsonObject definitions = next["attrDefs"] as JsonObject ?? [];
            if (definitions.ContainsKey(name))
                return false;
            definitions[name] = definition.DeepClone();
            next["attrDefs"] = definitions;
        }
        return UpdateBlueprint(key, next);
    }

    public bool RemoveBlueprintAttribute(string key, string name)
    {
        key = ProjectDataStore.normalizeJsonKey(key);
        if (!blueprintDocuments.TryGetValue(key, out JsonObject? current))
            return false;
        JsonObject next = (JsonObject)current.DeepClone();
        bool changed = next["attrs"] is JsonObject attrs && attrs.Remove(name);
        if (changed && name == "material" && ActorMaterialChanges(current["parent"], current["attrs"]?[name], null))
            next["attrs"]!.AsObject().Remove("materialParameters");
        if (next["attrDefs"] is JsonObject definitions)
        {
            changed |= definitions.Remove(name);
            if (definitions.Count == 0)
                next.Remove("attrDefs");
        }
        return changed && UpdateBlueprint(key, next);
    }

    private static IEnumerable<(string? Name, string? Type)> componentStructure(JsonObject data)
        => (data["components"] as JsonArray ?? []).OfType<JsonObject>()
            .Select(item => (JsonScalar.String(item["name"]), JsonScalar.String(item["type"])));

    private static IEnumerable<(string Name, string? Class)> childActors(ResolvedBlueprintClass resolved)
        => resolved.ComponentsOfType(BlueprintClassResolver.ChildActorType)
            .Select(item => (item.Name, JsonScalar.String(item.Value?["className"])?.Trim()));

    private void validateAttributeChange(string key, JsonObject candidate)
    {
        attributeMetadata ??= new LuaMetadataService(store.ProjectPath, strictReads: true, enums: store.Enums);
        using BlueprintClassResolver resolver = new(attributeMetadata, reference => reference == key
            ? candidate : blueprintDocuments.TryGetValue(reference, out JsonObject? document) ? document : null);
        InstancedSpriteValidation? sprites = null;
        void validate(ResolvedBlueprintClass resolved)
        {
            resolver.ValidateChildActors(resolved);
            if (!resolved.ComponentsOfType(InstancedSpriteFields.ComponentType).Any())
                return;
            sprites ??= new InstancedSpriteValidation(store);
            IReadOnlyList<string> errors = sprites.Validate(resolved, resolved.ClassReference + ".");
            if (errors.Count != 0)
                throw new InvalidDataException(string.Join(Environment.NewLine, errors));
        }

        ResolvedBlueprintClass current = resolver.ResolveBlueprint(candidate, key);
        validate(current);
        HashSet<string> affected = store.blueprintFamily(key);
        foreach (string dependent in affected.Where(reference => reference != key))
            validate(resolver.Resolve(BlueprintReference.ToReference(dependent)));
        if (!blueprintDocuments.TryGetValue(key, out JsonObject? previous))
            return;
        ResolvedBlueprintClass? before = null;
        ResolvedBlueprintClass original() => before ??= store.BlueprintClasses.Resolve(BlueprintReference.ToReference(key));
        bool parentChanged = !JsonNode.DeepEquals(previous["parent"], candidate["parent"]);
        bool lostActorBase = parentChanged && !current.SupportsComponents && original().SupportsComponents;
        bool childLinksChanged = current.ComponentsOfType(BlueprintClassResolver.ChildActorType).Any()
            && !childActors(current).SequenceEqual(childActors(original()));
        if (parentChanged || childLinksChanged || !JsonNode.DeepEquals(previous["attrDefs"], candidate["attrDefs"])
            || !componentStructure(previous).SequenceEqual(componentStructure(candidate))
            || !JsonNode.DeepEquals(previous["attrs"]?["scriptPath"], candidate["attrs"]?["scriptPath"])
            || !JsonNode.DeepEquals(previous["attrs"]?["scriptMixin"], candidate["attrs"]?["scriptMixin"])
            || current.ComponentsOfType(InstancedSpriteFields.ComponentType).Any()
                && InstancedSpriteValidation.CanInvalidateMapOverrides(original(), current))
            store.ValidateBlueprintDependents(key, candidate, childLinksChanged || lostActorBase ? null : affected, sprites, lostActorBase);
    }
}
