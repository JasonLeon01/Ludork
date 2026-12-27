using Ludork.Models;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Services;

public sealed partial class BlueprintClassResolver
{
    internal const string ChildActorType = "Source.Components.ChildActorComponent.ChildActorComponent";

    internal void ValidateMapComponents(ResolvedBlueprintClass resolved, JsonObject? overrides, InstancedSpriteValidation? sprites)
    {
        ValidateChildActors(resolved);
        if (sprites?.Validate(resolved, overrides: overrides) is { Count: > 0 } errors)
            throw new InvalidDataException(string.Join(Environment.NewLine, errors));
    }

    internal void ValidateChildActors(ResolvedBlueprintClass owner)
    {
        if (owner.Components.Count == 0)
            return;
        HashSet<string> path = new(StringComparer.Ordinal);
        HashSet<string> validated = new(StringComparer.Ordinal);
        visit(owner);

        void visit(ResolvedBlueprintClass current)
        {
            if (validated.Contains(current.ClassReference))
                return;
            if (!path.Add(current.ClassReference))
                throw BlueprintAttributeSchema.Error(owner.ClassReference, $"cyclic child Actor reference '{current.ClassReference}'");
            foreach (ResolvedBlueprintField component in current.ComponentsOfType(ChildActorType))
            {
                if (JsonScalar.String(component.Value?["className"])?.Trim() is not { Length: > 0 } child)
                    continue;
                ResolvedBlueprintClass target = Resolve(child);
                if (!target.SupportsComponents)
                    throw BlueprintAttributeSchema.Error(current.ClassReference, $"component '{component.Name}' requires an Actor class: {child}");
                visit(target);
            }
            path.Remove(current.ClassReference);
            validated.Add(current.ClassReference);
        }
    }

    private IReadOnlyList<BlueprintFieldMetadata>? componentTypes;
    private long componentTypesRevision = -1;

    private IReadOnlyList<BlueprintFieldMetadata> getComponentTypes()
    {
        using IDisposable read = metadataService.BeginRead();
        if (componentTypes is not null && componentTypesRevision == metadataService.CacheRevision)
            return componentTypes;
        List<BlueprintFieldMetadata> types = [];
        foreach (LuaTypeMetadata item in metadataService.EnumerateTypes())
        {
            if (item.Bases.Count == 0 || item.Type.QualifiedName == "Engine.Component")
                continue;
            IReadOnlyList<LuaTypeMetadata> mro = metadataService.ResolveMro(item.Type);
            if (mro.Any(parent => parent.Type.QualifiedName == "Engine.Component"))
                types.Add(componentMetadata(item.Type, mro));
        }
        componentTypesRevision = metadataService.CacheRevision;
        return componentTypes = types;
    }

    private static BlueprintFieldMetadata componentMetadata(LuaTypeReference type, IReadOnlyList<LuaTypeMetadata> mro)
    {
        JsonObject meta = (JsonObject)mro[0].Meta.DeepClone();
        LuaTypeReference[] unique = mro.Where(parent => JsonScalar.Bool(parent.Meta, "UniqueComponent"))
            .Select(parent => parent.Type).ToArray();
        meta["UniqueComponent"] = unique.Length != 0;
        return new BlueprintFieldMetadata(type.TypeName, type, false, null, meta, type)
        {
            ComponentBases = mro.Select(parent => parent.Type).ToArray(),
            UniqueComponentBases = unique,
        };
    }

    private void addComponents(BlueprintComponents components, string reference, JsonNode? data,
        ISet<LuaTypeReference> dependencies)
    {
        if (data is not JsonArray items || components.ReadTypes is null)
            throw BlueprintAttributeSchema.Error(reference, "components must be an array on an Actor");
        foreach (JsonNode? item in items)
        {
            if (item is not JsonObject entry || entry["attrs"] is not JsonObject attrs
                || entry.Count != 3 || entry["name"] is not JsonValue nameValue || !nameValue.TryGetValue(out string? name)
                || string.IsNullOrWhiteSpace(name) || name.Trim() != name || name.Any(char.IsControl)
                || entry["type"] is not JsonValue typeValue || !typeValue.TryGetValue(out string? type)
                || string.IsNullOrWhiteSpace(type))
                throw BlueprintAttributeSchema.Error(reference, "each component requires a name, type and attrs object");
            LuaTypeReference componentType = LuaTypeReference.Parse(type);
            if (componentType.ModuleName is null || componentType.QualifiedName != type || type == "Engine.Component"
                || metadataService.GetType(componentType) is null)
                throw BlueprintAttributeSchema.Error(reference, $"unknown component type '{type}'");
            IReadOnlyList<LuaTypeMetadata> mro = metadataService.ResolveMro(componentType);
            if (!mro.Any(parent => parent.Type.QualifiedName == "Engine.Component"))
                throw BlueprintAttributeSchema.Error(reference, $"'{type}' must derive from Engine.Component");
            BlueprintFieldMetadata field = componentMetadata(componentType, mro);
            JsonObject defaults = buildStructuredDefault(field, new HashSet<string>(StringComparer.Ordinal), dependencies) ?? [];
            foreach (string member in defaults.Select(pair => pair.Key).Where(member => !BlueprintComponents.IsPublicMember(member)).ToArray())
                defaults.Remove(member);
            BlueprintFieldMetadata[] enumFields = mro.SelectMany(owner => owner.Fields.Values)
                .DistinctBy(member => member.Name)
                .Where(member => containsComponentEnum(member.Type.WithDefaultModule(member.DeclaringType.ModuleName).Schema)).ToArray();
            components.Add(reference, name, field, defaults, attrs, enumFields);
        }
    }

    private bool containsComponentEnum(LuaMetadataType type, HashSet<string>? visited = null)
    {
        if (type.ContainsEnum)
            return true;
        if (type.Kind != LuaMetadataTypeKind.Named)
            return type.Arguments.Any(child => containsComponentEnum(child, visited));
        if (!type.Name.Contains('.') || metadataService.GetType(type.Name) is null)
            return false;
        visited ??= new HashSet<string>(StringComparer.Ordinal);
        if (!visited.Add(type.Name))
            return false;
        return metadataService.ResolveMro(type.Name).SelectMany(owner => owner.Fields.Values)
            .Any(field => containsComponentEnum(field.Type.WithDefaultModule(field.DeclaringType.ModuleName).Schema, visited));
    }
}
