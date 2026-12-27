using Ludork.Models;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Services;

internal sealed class BlueprintComponents(BlueprintAttributeSchema schema, Func<IReadOnlyList<BlueprintFieldMetadata>>? readTypes)
{
    internal static bool IsPublicMember(string name) => name != "name" && !name.StartsWith('_');

    private readonly List<Entry> entries = [];
    private readonly Dictionary<string, Entry> byName = new(StringComparer.Ordinal);
    private readonly HashSet<string> uniqueTypes = new(StringComparer.Ordinal);

    public Func<IReadOnlyList<BlueprintFieldMetadata>>? ReadTypes { get; } = readTypes;

    public void Add(string reference, string name, BlueprintFieldMetadata type, JsonObject defaults, JsonObject attrs,
        IReadOnlyList<BlueprintFieldMetadata> enumFields)
    {
        foreach (LuaTypeReference unique in type.UniqueComponentBases)
            if (!uniqueTypes.Add(unique.QualifiedName))
                throw BlueprintAttributeSchema.Error(reference, $"duplicate unique component '{unique}'");
        Entry item = new(reference, name, type, defaults, enumFields);
        if (!byName.TryAdd(name, item))
            throw BlueprintAttributeSchema.Error(reference, $"duplicate component name '{name}'");
        validate(reference, item, attrs);
        apply(item, defaults, attrs);
        entries.Add(item);
    }

    public void ApplyInheritedOverrides(string reference, JsonObject blueprint)
    {
        if (readOverrides(reference, blueprint, false) is not JsonObject overrides)
            return;
        foreach ((string name, JsonNode? value) in overrides)
        {
            Entry item = byName[name];
            apply(item, item.Values, (JsonObject)value!);
        }
    }

    public IReadOnlyList<ResolvedBlueprintField> Materialize(string reference, JsonObject? changes)
    {
        JsonObject? overrides = readOverrides(reference, changes, true);
        if (entries.Count == 0)
            return [];
        List<ResolvedBlueprintField> result = new(entries.Count);
        foreach (Entry item in entries)
        {
            foreach (BlueprintFieldMetadata field in item.EnumFields)
            {
                string path = $"components.{item.Name}.attrs.{field.Name}";
                LuaMetadataType type = field.Type.WithDefaultModule(field.DeclaringType.ModuleName).Schema;
                if (item.Values.TryGetPropertyValue(field.Name, out JsonNode? saved))
                    schema.ValidateValue(type, saved, reference, path);
                else
                    schema.ValidateType(type, reference, path);
            }
            JsonObject value = item.Values;
            if (overrides?[item.Name] is JsonObject local)
            {
                value = (JsonObject)value.DeepClone();
                apply(item, value, local);
            }
            result.Add(new ResolvedBlueprintField(item.Name, item.Type.Type, value, item.Values, item.Type, false,
                sourceClass: item.Source, hasOverride: overrides?.ContainsKey(item.Name) == true));
        }
        return result;
    }

    private JsonObject? readOverrides(string reference, JsonObject? changes, bool instanceOverride)
    {
        if (changes is null || !changes.TryGetPropertyValue("componentOverrides", out JsonNode? node))
            return null;
        if (node is not JsonObject overrides || ReadTypes is null)
            throw BlueprintAttributeSchema.Error(reference, "componentOverrides must be an object on an Actor");
        foreach ((string name, JsonNode? value) in overrides)
        {
            if (!byName.TryGetValue(name, out Entry? item) || value is not JsonObject attrs)
                throw BlueprintAttributeSchema.Error(reference, $"invalid override for component '{name}'");
            validate(reference, item, attrs, instanceOverride);
        }
        return overrides;
    }

    private void validate(string reference, Entry item, JsonObject attrs, bool instanceOverride = false)
    {
        if (attrs.Any(pair => !IsPublicMember(pair.Key)))
            throw BlueprintAttributeSchema.Error(reference, $"component '{item.Name}' only accepts public members");
        schema.ValidateValue(item.Type.Type.Schema, attrs, reference, "components." + item.Name + ".attrs", instanceOverride);
    }

    private static void apply(Entry item, JsonObject target, JsonObject attrs)
    {
        if (item.Type.ComponentBases.Any(type => type.QualifiedName == InstancedSpriteFields.ComponentType)
            && attrs["material"] is JsonValue material && !attrs.ContainsKey("materialParameters")
            && JsonScalar.String(material) != JsonScalar.String(target["material"], string.Empty))
            target["materialParameters"] = new JsonObject();
        foreach ((string key, JsonNode? value) in attrs)
            target[key] = value?.DeepClone();
    }

    private sealed record Entry(string Source, string Name, BlueprintFieldMetadata Type, JsonObject Values,
        IReadOnlyList<BlueprintFieldMetadata> EnumFields);
}
