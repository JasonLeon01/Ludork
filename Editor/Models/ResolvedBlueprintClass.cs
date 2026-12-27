using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Models;

public sealed class ResolvedBlueprintClass
{
    private readonly IReadOnlyDictionary<string, ResolvedBlueprintField> fieldsByName;
    private readonly IReadOnlySet<string> blueprintDependencies;

    public ResolvedBlueprintClass(
        string classReference,
        string? terminalReference,
        LuaTypeReference? rootType,
        IReadOnlyList<ResolvedBlueprintField> fields,
        JsonObject meta,
        IReadOnlyList<string> invalidVars,
        JsonObject rectRangeVars,
        bool scriptMixin,
        bool hasBlueprintParent,
        bool parentScriptMixin,
        IReadOnlyList<string> declaredFieldNames,
        IReadOnlyList<string> localMixinFieldNames,
        string? scriptMixinError,
        long resolverRevision,
        long metadataRevision,
        IReadOnlySet<string> blueprintDependencies
    )
    {
        ClassReference = classReference;
        TerminalReference = terminalReference;
        RootType = rootType;
        Fields = fields;
        Meta = (JsonObject)meta.DeepClone();
        InvalidVars = invalidVars;
        RectRangeVars = (JsonObject)rectRangeVars.DeepClone();
        ScriptMixin = scriptMixin;
        HasBlueprintParent = hasBlueprintParent;
        ParentScriptMixin = parentScriptMixin;
        DeclaredFieldNames = declaredFieldNames;
        LocalMixinFieldNames = localMixinFieldNames;
        ScriptMixinError = scriptMixinError;
        ResolverRevision = resolverRevision;
        MetadataRevision = metadataRevision;
        this.blueprintDependencies = blueprintDependencies;
        Dictionary<string, ResolvedBlueprintField> lookup = new(StringComparer.Ordinal);
        foreach (ResolvedBlueprintField field in fields)
            lookup[field.Name] = field;
        fieldsByName = lookup;
    }

    public IReadOnlyList<ResolvedBlueprintField> Components { get; init; } = [];
    internal Func<IReadOnlyList<BlueprintFieldMetadata>>? ReadComponentTypes { get; init; }
    public bool SupportsComponents => ReadComponentTypes is not null;
    public IReadOnlyList<BlueprintFieldMetadata> ComponentTypes => ReadComponentTypes?.Invoke() ?? [];
    internal bool CanAddComponent(BlueprintFieldMetadata type) =>
        !Components.Any(component => component.Metadata is { } current
            && current.UniqueComponentBases.Any(type.UniqueComponentBases.Contains));

    internal IEnumerable<ResolvedBlueprintField> ComponentsOfType(string type) =>
        Components.Where(component => component.Metadata?.ComponentBases.Any(parent => parent.QualifiedName == type) == true);

    public string ClassReference { get; }
    public string? TerminalReference { get; }
    public LuaTypeReference? RootType { get; }
    public IReadOnlyList<ResolvedBlueprintField> Fields { get; }
    public IReadOnlyDictionary<string, BlueprintFieldMetadata> DeclaredFields => fieldsByName.Values
        .Where(field => field.Metadata is not null)
        .ToDictionary(field => field.Name, field => field.Metadata!, StringComparer.Ordinal);
    public JsonObject Meta { get; }
    public IReadOnlyList<string> InvalidVars { get; }
    public JsonObject RectRangeVars { get; }
    public bool ScriptMixin { get; }
    public bool HasBlueprintParent { get; }
    public bool ParentScriptMixin { get; }
    public IReadOnlyList<string> DeclaredFieldNames { get; }
    public IReadOnlyList<string> LocalMixinFieldNames { get; }
    public string? ScriptMixinError { get; }
    public long ResolverRevision { get; }
    public long MetadataRevision { get; }

    internal bool DependsOnBlueprint(string key) => blueprintDependencies.Contains(key);

    public ResolvedBlueprintField? GetField(string name)
    {
        return fieldsByName.TryGetValue(name, out ResolvedBlueprintField? field) ? field : null;
    }

    public JsonNode? GetValue(string name)
    {
        return GetField(name)?.Value?.DeepClone();
    }
}
