using Ludork.Models;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json.Nodes;
using MoonSharp.Interpreter;

namespace Ludork.Services;

public sealed partial class BlueprintClassResolver : IDisposable
{
    private readonly EditorDocumentRegistry? documents;
    private readonly IReadOnlyDictionary<string, JsonObject>? blueprints;
    private BlueprintCastCatalog? casts;
    private long castRevision = -1;
    private readonly Func<string, JsonObject?> readBlueprint;
    private readonly LuaMetadataService metadataService;
    private readonly BlueprintAttributeSchema attributeSchema;
    private readonly IReadOnlySet<string>? selectedFields;
    private readonly Dictionary<string, ResolvedBlueprintTemplate> templateCache = new(StringComparer.Ordinal);
    private long metadataRevision = -1;
    private long revision;
    private bool disposed;

    public BlueprintClassResolver(ProjectDataStore gameData, LuaMetadataService metadataService)
        : this(metadataService, key => gameData.Blueprints.BlueprintsData.TryGetValue(key, out BlueprintDefinitionSnapshot? blueprint)
            ? blueprint.ToJson() : null)
    {
        blueprints = gameData.GetReferenceSection("Blueprints");
        documents = gameData.Documents;
        documents.ContentInvalidated += onContentInvalidated;
    }

    internal BlueprintClassResolver(LuaMetadataService metadata, IReadOnlyDictionary<string, JsonObject> blueprints)
        : this(metadata, key => blueprints.GetValueOrDefault(key))
    {
        this.blueprints = blueprints;
    }

    internal BlueprintCastCatalog Casts
    {
        get
        {
            if (casts is null || castRevision != metadataService.CacheRevision)
            {
                casts = new BlueprintCastCatalog(metadataService, blueprints);
                castRevision = metadataService.CacheRevision;
            }
            return casts;
        }
    }

    internal BlueprintClassResolver(LuaMetadataService metadataService, Func<string, JsonObject?> readBlueprint)
        : this(metadataService, readBlueprint, null)
    {
    }

    private BlueprintClassResolver(LuaMetadataService metadataService, Func<string, JsonObject?> readBlueprint,
        IReadOnlySet<string>? selectedFields)
    {
        this.metadataService = metadataService;
        attributeSchema = new BlueprintAttributeSchema(metadataService);
        this.readBlueprint = readBlueprint;
        this.selectedFields = selectedFields;
    }

    internal void Invalidate() => clearResolutionCaches();

    internal ResolvedBlueprintClass ResolveFields(string classReference, JsonObject? overrides, IReadOnlySet<string> fields)
    {
        using BlueprintClassResolver scoped = new(metadataService, readBlueprint,
            new HashSet<string>(fields, StringComparer.Ordinal));
        return scoped.Resolve(classReference, overrides);
    }

    private bool includesField(string name) => selectedFields is null || selectedFields.Contains(name);

    public ResolvedBlueprintClass Resolve(string classReference, JsonObject? overrides = null)
    {
        string reference = BlueprintReference.NormalizeClassReference(classReference);
        if (templateCache.TryGetValue(reference, out ResolvedBlueprintTemplate? cached))
        {
            if (cached.IsCurrent(metadataService))
                return cached.Materialize(overrides, revision);
            if (cached.MetadataRevision == metadataService.CacheRevision)
                metadataService.ClearCache();
            clearResolutionCaches();
        }

        using IDisposable metadataRead = metadataService.BeginRead();
        ensureMetadataRevision();

        ResolvedBlueprintTemplate template = createCanonicalTemplate(reference);
        if (!template.IsCaptureConsistent)
        {
            metadataService.ClearCache();
            clearResolutionCaches();
            metadataService.RestartDependencyTracking();
            ensureMetadataRevision();
            template = createCanonicalTemplate(reference);
            if (!template.IsCaptureConsistent)
                throw new IOException("Metadata changed while resolving blueprint class");
        }
        templateCache[reference] = template;
        return template.Materialize(overrides, revision);
    }

    public ResolvedBlueprintClass ResolveBlueprint(
        JsonObject blueprint,
        string? blueprintKey = null,
        JsonObject? overrides = null
    )
    {
        using IDisposable metadataRead = metadataService.BeginRead();
        ensureMetadataRevision();
        string reference = BlueprintReference.ToReference(blueprintKey);
        string? key = reference.Length == 0 ? null : BlueprintReference.NormalizeKey(blueprintKey);
        ResolvedBlueprintTemplate template = createBlueprintTemplate(blueprint, reference, key);
        if (!template.IsCaptureConsistent)
        {
            metadataService.ClearCache();
            clearResolutionCaches();
            metadataService.RestartDependencyTracking();
            ensureMetadataRevision();
            template = createBlueprintTemplate(blueprint, reference, key);
            if (!template.IsCaptureConsistent)
                throw new IOException("Metadata changed while resolving blueprint class");
        }
        return template.Materialize(overrides, revision);
    }

    public IReadOnlyList<string> GetEventNames(string classReference)
    {
        using IDisposable metadataRead = metadataService.BeginRead();
        SortedSet<string> names = new(StringComparer.Ordinal);
        ResolvedBlueprintClass resolved = Resolve(classReference);
        if (resolved.RootType is not null)
        {
            foreach (LuaNodeMemberMetadata member in metadataService.GetNodeMembers(resolved.RootType, LuaNodeMemberKind.Event))
                names.Add(member.Name);
        }
        HashSet<string> visited = new(StringComparer.Ordinal);
        string? reference = classReference;
        while (BlueprintReference.IsReference(reference))
        {
            string key = BlueprintReference.NormalizeKey(reference);
            if (!visited.Add(key) || readBlueprint(key) is not JsonObject blueprint)
                break;
            if (blueprint["graph"]?["nodeGraph"] is JsonObject nodeGraph)
            {
                foreach (string eventName in nodeGraph.Select(entry => entry.Key))
                    names.Add(eventName);
            }
            reference = blueprint["parent"]?.GetValue<string>();
        }
        return names.ToArray();
    }

    public JsonNode? GetValue(string classReference, string fieldName)
    {
        return Resolve(classReference).GetValue(fieldName);
    }

    public bool IsDerivedFrom(string classReference, string baseTypeName)
    {
        using IDisposable metadataRead = metadataService.BeginRead();
        return IsDerivedFrom(Resolve(classReference), baseTypeName);
    }

    public long Revision => revision;
    internal long MetadataRevision => metadataService.CacheRevision;

    public bool IsDerivedFrom(ResolvedBlueprintClass resolved, string baseTypeName)
    {
        using IDisposable metadataRead = metadataService.BeginRead();
        LuaTypeReference baseType = metadataService.GetRuntimeClassType(baseTypeName)?.Type
            ?? LuaTypeReference.Parse(baseTypeName);
        if (resolved.RootType is not null && metadataService.ResolveMro(resolved.RootType)
            .Any(type => type.Type == baseType))
            return true;
        string? terminalReference = resolved.TerminalReference;
        if (string.IsNullOrWhiteSpace(terminalReference) || findMetadataType(terminalReference) is not null)
            return false;
        return BlueprintCompatibilityCatalog.IsDerivedFrom(
            LuaTypeReference.Parse(terminalReference).QualifiedName,
            baseType.QualifiedName
        );
    }

    public void Dispose()
    {
        if (disposed)
            return;
        disposed = true;
        if (documents is not null)
            documents.ContentInvalidated -= onContentInvalidated;
    }

    public IDisposable BeginBatch()
    {
        return new ResolutionBatch(metadataService.BeginRead(), metadataService.Enums.BeginRead());
    }

    private sealed class ResolutionBatch(IDisposable metadataRead, IDisposable enumRead) : IDisposable
    {
        public void Dispose()
        {
            enumRead.Dispose();
            metadataRead.Dispose();
        }
    }

    private ResolvedBlueprintTemplate createCanonicalTemplate(string reference)
    {
        if (BlueprintReference.IsReference(reference))
        {
            string key = BlueprintReference.NormalizeKey(reference);
            if (readBlueprint(key) is JsonObject blueprint)
                return createBlueprintTemplate(blueprint, reference, key);
            throw BlueprintAttributeSchema.Error(reference, "definition was not found");
        }

        BlueprintRootResolution root = resolveRoot(reference);
        return createResolvedTemplate(
            reference,
            root.TerminalReference,
            root.RootType,
            root.MetadataBases,
            root.CompatibilityTypes,
            root.ProbedMetadataTypes,
            Array.Empty<(string Reference, JsonObject Blueprint)>(),
            new HashSet<string>(StringComparer.Ordinal));
    }

    private ResolvedBlueprintTemplate createBlueprintTemplate(
        JsonObject blueprint,
        string classReference,
        string? blueprintKey
    )
    {
        List<(string Reference, JsonObject Blueprint)> chain = [(classReference, blueprint)];
        HashSet<string> visited = new(StringComparer.Ordinal);
        if (!string.IsNullOrWhiteSpace(blueprintKey))
            visited.Add(blueprintKey);
        string parent = BlueprintReference.GetParent(blueprint);
        while (!string.IsNullOrWhiteSpace(parent) && BlueprintReference.IsReference(parent))
        {
            string key = BlueprintReference.NormalizeKey(parent);
            if (!visited.Add(key))
                throw BlueprintAttributeSchema.Error(classReference, "cyclic parent '" + parent + "'");
            if (readBlueprint(key) is not JsonObject parentBlueprint)
                throw BlueprintAttributeSchema.Error(classReference, "parent '" + parent + "' was not found");
            chain.Add((parent, parentBlueprint));
            parent = BlueprintReference.GetParent(parentBlueprint);
        }

        if (string.IsNullOrWhiteSpace(parent))
            throw BlueprintAttributeSchema.Error(classReference, "parent must be a non-empty class reference");
        chain.Reverse();
        BlueprintRootResolution root = resolveRoot(parent);
        if (root.RootType is null || metadataService.GetType(root.RootType) is null)
            throw BlueprintAttributeSchema.Error(classReference, "parent metadata was not found for '" + parent + "'");
        return createResolvedTemplate(
            classReference,
            root.TerminalReference,
            root.RootType,
            root.MetadataBases,
            root.CompatibilityTypes,
            root.ProbedMetadataTypes,
            chain,
            visited
        );
    }

    private BlueprintRootResolution resolveRoot(string? reference)
    {
        HashSet<LuaTypeReference> probedMetadataTypes = [];
        if (string.IsNullOrWhiteSpace(reference) || BlueprintReference.IsReference(reference))
            return new BlueprintRootResolution(
                null,
                null,
                Array.Empty<LuaTypeReference>(),
                Array.Empty<(string Reference, BlueprintCompatibilityType Type)>(),
                probedMetadataTypes.ToArray()
            );
        LuaTypeReference originalType = LuaTypeReference.Parse(reference);
        LuaTypeReference? metadataType = findMetadataType(reference, probedMetadataTypes);
        if (metadataType is not null)
            return new BlueprintRootResolution(
                reference,
                metadataType,
                Array.Empty<LuaTypeReference>(),
                Array.Empty<(string Reference, BlueprintCompatibilityType Type)>(),
                probedMetadataTypes.ToArray()
            );

        List<(string Reference, BlueprintCompatibilityType Type)> compatibilityTypes = [];
        HashSet<string> visited = new(StringComparer.Ordinal);
        string? current = originalType.QualifiedName;
        while (!string.IsNullOrWhiteSpace(current) && visited.Add(current)
            && BlueprintCompatibilityCatalog.TryGet(current, out BlueprintCompatibilityType? compatibilityType)
            && compatibilityType is not null)
        {
            compatibilityTypes.Add((current, compatibilityType));
            current = compatibilityType.Parent;
            if (string.IsNullOrWhiteSpace(current))
                break;
            metadataType = findMetadataType(current, probedMetadataTypes);
            if (metadataType is not null)
            {
                compatibilityTypes.Reverse();
                return new BlueprintRootResolution(
                    reference,
                    metadataType,
                    getCompatibilityMetadataBases(compatibilityTypes, probedMetadataTypes),
                    compatibilityTypes,
                    probedMetadataTypes.ToArray()
                );
            }
        }
        compatibilityTypes.Reverse();
        return new BlueprintRootResolution(
            reference,
            originalType,
            getCompatibilityMetadataBases(compatibilityTypes, probedMetadataTypes),
            compatibilityTypes,
            probedMetadataTypes.ToArray()
        );
    }

    private IReadOnlyList<LuaTypeReference> getCompatibilityMetadataBases(
        IReadOnlyList<(string Reference, BlueprintCompatibilityType Type)> compatibilityTypes,
        ISet<LuaTypeReference> probedMetadataTypes
    )
    {
        List<LuaTypeReference> result = [];
        HashSet<string> added = new(StringComparer.Ordinal);
        foreach ((string _, BlueprintCompatibilityType compatibilityType) in compatibilityTypes)
        {
            foreach (string reference in compatibilityType.MetadataBases)
            {
                LuaTypeReference? metadataType = findMetadataType(reference, probedMetadataTypes);
                if (metadataType is not null && added.Add(metadataType.QualifiedName))
                    result.Add(metadataType);
            }
        }
        return result;
    }

    private LuaTypeReference? findMetadataType(
        string reference,
        ISet<LuaTypeReference>? probedMetadataTypes = null)
    {
        LuaTypeReference parsed = LuaTypeReference.Parse(reference);
        probedMetadataTypes?.Add(parsed);
        LuaTypeReference fileClassReference = new(reference, parsed.TypeName);
        probedMetadataTypes?.Add(fileClassReference);
        return metadataService.GetRuntimeClassType(reference)?.Type;
    }

    private ResolvedBlueprintTemplate createResolvedTemplate(
        string classReference,
        string? terminalReference,
        LuaTypeReference? rootType,
        IReadOnlyList<LuaTypeReference> metadataBases,
        IReadOnlyList<(string Reference, BlueprintCompatibilityType Type)> compatibilityTypes,
        IReadOnlyList<LuaTypeReference> probedMetadataTypes,
        IReadOnlyList<(string Reference, JsonObject Blueprint)> blueprintChain,
        IReadOnlySet<string> blueprintDependencies
    )
    {
        List<string> metadataOrder = [];
        Dictionary<string, BlueprintFieldMetadata> schema = new(StringComparer.Ordinal);
        Dictionary<string, string?> fieldSources = new(StringComparer.Ordinal);
        Dictionary<string, JsonNode?> metadataDefaults = new(StringComparer.Ordinal);
        Dictionary<string, JsonNode?> structuralDefaults = new(StringComparer.Ordinal);
        HashSet<string> fieldsWithMetadataDefaults = new(StringComparer.Ordinal);
        JsonObject classMeta = new JsonObject();
        List<string> invalidVars = [];
        HashSet<string> invalidVarSet = new(StringComparer.Ordinal);
        JsonObject rectRangeVars = new JsonObject();
        HashSet<LuaTypeReference> dependencyTypes = new(probedMetadataTypes);
        HashSet<string> dependencyMixins = new(StringComparer.OrdinalIgnoreCase);

        HashSet<LuaTypeReference> mergedMetadataTypes = [];
        foreach (LuaTypeReference metadataBase in metadataBases)
        {
            foreach (LuaTypeMetadata type in metadataService.ResolveMro(metadataBase).Reverse())
            {
                addMetadataDependencies(dependencyTypes, type);
                if (mergedMetadataTypes.Add(type.Type))
                    mergeMetadataType(
                        type,
                        metadataOrder,
                        schema,
                        fieldSources,
                        metadataDefaults,
                        fieldsWithMetadataDefaults,
                        classMeta,
                        invalidVars,
                        invalidVarSet,
                        rectRangeVars
                    );
            }
        }
        if (rootType is not null)
        {
            foreach (LuaTypeMetadata type in metadataService.ResolveMro(rootType).Reverse())
            {
                addMetadataDependencies(dependencyTypes, type);
                if (mergedMetadataTypes.Add(type.Type))
                    mergeMetadataType(
                        type,
                        metadataOrder,
                        schema,
                        fieldSources,
                        metadataDefaults,
                        fieldsWithMetadataDefaults,
                        classMeta,
                        invalidVars,
                        invalidVarSet,
                        rectRangeVars
                    );
            }
        }

        bool isActor = mergedMetadataTypes.Any(type => type.QualifiedName == "Engine.Actor");
        BlueprintComponents components = new(attributeSchema, isActor ? getComponentTypes : null);
        foreach (LuaTypeReference type in mergedMetadataTypes)
            if (metadataService.GetType(type)?.Meta["Components"] is JsonNode defaults)
                addComponents(components, type.QualifiedName, defaults, dependencyTypes);

        HashSet<string> localDeclarations = new(StringComparer.Ordinal);
        HashSet<string> memberNames = new(mergedMetadataTypes
            .SelectMany(type => metadataService.GetType(type)?.MemberNames ?? []), StringComparer.Ordinal);
        List<string> localMixinFieldNames = [];
        bool scriptMixin = false;
        bool parentScriptMixin = false;
        bool hasBlueprintParent = blueprintChain.Count > 1;
        string? scriptMixinError = null;
        for (int index = 0; index < blueprintChain.Count; index++)
        {
            (string reference, JsonObject blueprint) = blueprintChain[index];
            if (blueprint["attrs"] is not JsonObject attrs)
                throw BlueprintAttributeSchema.Error(reference, "attrs must be an object");
            components.ApplyInheritedOverrides(reference, blueprint);
            if (blueprint.TryGetPropertyValue("components", out JsonNode? localComponents))
                addComponents(components, reference, localComponents, dependencyTypes);
            if (index == blueprintChain.Count - 1)
                parentScriptMixin = scriptMixin;
            if (attrs.ContainsKey("scriptMixin"))
            {
                if (!JsonScalar.TryGetBool(attrs["scriptMixin"], out bool localScriptMixin))
                    throw BlueprintAttributeSchema.Error(reference, "attrs.scriptMixin must be a boolean");
                if (index > 0 && localScriptMixin != scriptMixin)
                    throw BlueprintAttributeSchema.Error(reference, "Script Mixin mode must match its parent");
                scriptMixin = localScriptMixin;
            }
            string localScriptPath = JsonScalar.String(attrs, "scriptPath", string.Empty).Trim();
            if (!string.IsNullOrWhiteSpace(localScriptPath))
            {
                dependencyMixins.Add(localScriptPath);
                LuaTypeMetadata? mixinMetadata = metadataService.LoadScriptMixinMetadata(localScriptPath);
                if (mixinMetadata is not null)
                {
                    if (index == blueprintChain.Count - 1)
                        localMixinFieldNames.AddRange(mixinMetadata.Attrs);
                    if (scriptMixin)
                    {
                        string? conflict = mixinMetadata.Attrs.FirstOrDefault(localDeclarations.Contains);
                        if (conflict is not null)
                            throw BlueprintAttributeSchema.Error(reference, "Mixin redeclares Blueprint attribute '" + conflict + "'");
                        mergeMetadataType(mixinMetadata, metadataOrder, schema, fieldSources, metadataDefaults,
                            fieldsWithMetadataDefaults, classMeta, invalidVars, invalidVarSet, rectRangeVars);
                        memberNames.UnionWith(mixinMetadata.MemberNames);
                    }
                }
            }
            if (blueprint.TryGetPropertyValue("attrDefs", out JsonNode? rawDefinitions))
            {
                if (rawDefinitions is not JsonObject definitions)
                    throw BlueprintAttributeSchema.Error(reference, "attrDefs must be an object");
                foreach (KeyValuePair<string, JsonNode?> definition in definitions)
                {
                    if (schema.ContainsKey(definition.Key) || localDeclarations.Contains(definition.Key)
                        || memberNames.Contains(definition.Key))
                        throw BlueprintAttributeSchema.Error(reference, "attrDefs." + definition.Key + " is already declared");
                    if (BlueprintAttributeSchema.IsReservedName(definition.Key))
                        throw BlueprintAttributeSchema.Error(reference, $"attrDefs.{definition.Key} uses an invalid or reserved name");
                    localDeclarations.Add(definition.Key);
                    if (!includesField(definition.Key))
                        continue;
                    BlueprintFieldMetadata field = attributeSchema.ReadDefinition(reference, definition.Key, definition.Value);
                    schema.Add(definition.Key, field);
                    metadataOrder.Add(definition.Key);
                    fieldSources[definition.Key] = reference;
                }
            }
            foreach (KeyValuePair<string, JsonNode?> attr in attrs)
            {
                if (!includesField(attr.Key) && attr.Key is not ("scriptMixin" or "scriptPath"))
                    continue;
                if (!schema.TryGetValue(attr.Key, out BlueprintFieldMetadata? field))
                    throw BlueprintAttributeSchema.Error(reference, "undeclared attribute '" + attr.Key + "'");
                attributeSchema.ValidateValue(field.Type.WithDefaultModule(field.DeclaringType.ModuleName).Schema,
                    attr.Value, reference, "attrs." + attr.Key);
            }
        }

        foreach (string name in metadataOrder)
        {
            BlueprintFieldMetadata field = schema[name];
            JsonObject? structuralDefault = buildStructuredDefault(
                field,
                new HashSet<string>(StringComparer.Ordinal),
                dependencyTypes);
            if (structuralDefault is not null)
                structuralDefaults[name] = structuralDefault;
            if (fieldsWithMetadataDefaults.Contains(name) && structuralDefault is not null)
                metadataDefaults[name] = mergeFieldValue(field.Type.Schema, structuralDefault, metadataDefaults[name]);
        }

        Dictionary<string, JsonNode?> blueprintValues = new(StringComparer.Ordinal);
        List<string> blueprintOrder = [];
        HashSet<string> blueprintFieldSet = new(StringComparer.Ordinal);
        foreach ((string reference, BlueprintCompatibilityType compatibilityType) in compatibilityTypes)
        {
            applyBlueprintValues(
                compatibilityType.Attrs,
                metadataDefaults,
                structuralDefaults,
                blueprintValues,
                blueprintOrder,
                blueprintFieldSet,
                schema,
                fieldSources,
                reference
            );
        }
        foreach ((string reference, JsonObject blueprint) in blueprintChain)
        {
            if (blueprint["attrs"] is not JsonObject attrs)
                continue;
            applyBlueprintValues(
                ActorMaterialReference.ResolveAttributes(attrs, name => (fieldSources.GetValueOrDefault(name),
                    blueprintValues.GetValueOrDefault(name) ?? metadataDefaults.GetValueOrDefault(name))),
                metadataDefaults,
                structuralDefaults,
                blueprintValues,
                blueprintOrder,
                blueprintFieldSet,
                schema,
                fieldSources,
                reference
            );
        }

        LuaMetadataDependencySnapshot dependencies = metadataService.CaptureDependencies(
            dependencyTypes,
            dependencyMixins);
        return new ResolvedBlueprintTemplate(
            classReference,
            terminalReference,
            rootType,
            metadataOrder,
            schema,
            fieldSources,
            metadataDefaults,
            fieldsWithMetadataDefaults,
            blueprintOrder,
            blueprintValues,
            blueprintFieldSet,
            classMeta,
            invalidVars,
            rectRangeVars,
            scriptMixin,
            hasBlueprintParent,
            parentScriptMixin,
            localMixinFieldNames,
            scriptMixinError,
            metadataService.CacheRevision,
            dependencies,
            blueprintDependencies,
            attributeSchema,
            components,
            selectedFields
        );
    }

    private void mergeMetadataType(
        LuaTypeMetadata type,
        ICollection<string> metadataOrder,
        IDictionary<string, BlueprintFieldMetadata> schema,
        IDictionary<string, string?> fieldSources,
        IDictionary<string, JsonNode?> metadataDefaults,
        ISet<string> fieldsWithMetadataDefaults,
        JsonObject classMeta,
        ICollection<string> invalidVars,
        ISet<string> invalidVarSet,
        JsonObject rectRangeVars
    )
    {
        mergeObject(classMeta, type.Meta);
        mergeObject(rectRangeVars, type.RectRangeVars);
        foreach (string invalidVar in type.InvalidVars)
        {
            if (invalidVarSet.Add(invalidVar))
                invalidVars.Add(invalidVar);
        }
        foreach (string attr in type.Attrs)
        {
            if (!type.Fields.TryGetValue(attr, out BlueprintFieldMetadata? field))
                continue;
            if (!schema.ContainsKey(attr))
            {
                if (includesField(attr))
                    metadataOrder.Add(attr);
                fieldSources[attr] = type.Type.QualifiedName;
            }
            schema[attr] = schema.TryGetValue(attr, out BlueprintFieldMetadata? inheritedField)
                ? mergeFieldMetadata(inheritedField, field)
                : field;
            if (field.HasDefaultValue && includesField(attr))
            {
                fieldsWithMetadataDefaults.Add(attr);
                metadataDefaults[attr] = (field.DefaultValue)?.DeepClone();
            }
        }
    }

    private void applyBlueprintValues(
        IEnumerable<KeyValuePair<string, JsonNode?>> attrs,
        IReadOnlyDictionary<string, JsonNode?> metadataDefaults,
        IReadOnlyDictionary<string, JsonNode?> structuralDefaults,
        IDictionary<string, JsonNode?> blueprintValues,
        ICollection<string> blueprintOrder,
        ISet<string> blueprintFieldSet,
        IReadOnlyDictionary<string, BlueprintFieldMetadata> schema,
        IDictionary<string, string?> fieldSources,
        string? sourceClass
    )
    {
        foreach (KeyValuePair<string, JsonNode?> pair in attrs)
        {
            if (!includesField(pair.Key))
                continue;
            if (blueprintFieldSet.Add(pair.Key))
                blueprintOrder.Add(pair.Key);
            fieldSources.TryAdd(pair.Key, string.IsNullOrWhiteSpace(sourceClass) ? null : sourceClass);
            JsonNode? structureDefault = metadataDefaults.TryGetValue(pair.Key, out JsonNode? metadataDefault)
                ? metadataDefault
                : structuralDefaults.GetValueOrDefault(pair.Key);
            blueprintValues[pair.Key] = structureDefault is JsonObject && pair.Value is JsonObject
                ? mergeFieldValue(schema.GetValueOrDefault(pair.Key)?.Type.Schema, structureDefault, pair.Value)
                : (pair.Value)?.DeepClone();
        }
    }

    private static void addMetadataDependencies(
        ISet<LuaTypeReference> dependencies,
        LuaTypeMetadata metadata)
    {
        dependencies.Add(metadata.Type);
        foreach (LuaTypeReference baseType in metadata.Bases)
            dependencies.Add(baseType.WithDefaultModule(metadata.Type.ModuleName));
    }

    private static void mergeObject(JsonObject target, JsonObject source)
    {
        foreach (KeyValuePair<string, JsonNode?> pair in source)
        {
            target.TryGetPropertyValue(pair.Key, out JsonNode? inheritedValue);
            target[pair.Key] = mergeNodes(inheritedValue, pair.Value);
        }
    }

    private static BlueprintFieldMetadata mergeFieldMetadata(
        BlueprintFieldMetadata inherited,
        BlueprintFieldMetadata derived)
    {
        JsonObject meta = (JsonObject)inherited.Meta.DeepClone();
        mergeObject(meta, derived.Meta);
        bool hasDefault = derived.HasDefaultValue || inherited.HasDefaultValue;
        JsonNode? defaultValue = derived.HasDefaultValue
            ? derived.DefaultValue
            : inherited.DefaultValue;
        return new BlueprintFieldMetadata(
            derived.Name,
            derived.Type,
            hasDefault,
            defaultValue,
            meta,
            derived.DeclaringType);
    }

    private JsonObject? buildStructuredDefault(
        BlueprintFieldMetadata field,
        HashSet<string> resolving,
        ISet<LuaTypeReference> dependencyTypes
    )
    {
        LuaTypeReference typeReference = field.Type.WithDefaultModule(field.DeclaringType.ModuleName);
        dependencyTypes.Add(typeReference);
        if (!resolving.Add(typeReference.QualifiedName))
            return null;
        if (metadataService.GetType(typeReference) is null)
        {
            resolving.Remove(typeReference.QualifiedName);
            return null;
        }
        IReadOnlyList<LuaTypeMetadata> mro = metadataService.ResolveMro(typeReference);
        foreach (LuaTypeMetadata type in mro)
            addMetadataDependencies(dependencyTypes, type);
        JsonObject result = new JsonObject();
        bool hasValue = false;
        foreach (LuaTypeMetadata type in mro.Reverse())
        {
            foreach (string name in type.Attrs)
            {
                if (!type.Fields.TryGetValue(name, out BlueprintFieldMetadata? nestedField))
                    continue;
                JsonObject? nestedDefault = buildStructuredDefault(nestedField, resolving, dependencyTypes);
                if (nestedField.HasDefaultValue)
                {
                    result[name] = mergeFieldValue(nestedField.Type.Schema, nestedDefault, nestedField.DefaultValue);
                    hasValue = true;
                }
                else if (nestedDefault is not null)
                {
                    result[name] = nestedDefault;
                    hasValue = true;
                }
            }
        }
        resolving.Remove(typeReference.QualifiedName);
        return hasValue ? result : null;
    }

    private JsonNode? mergeFieldValue(LuaMetadataType? type, JsonNode? inheritedValue, JsonNode? nextValue)
    {
        if (type?.Kind == LuaMetadataTypeKind.Union)
            return (nextValue)?.DeepClone();
        if (inheritedValue is not JsonObject inheritedObject || nextValue is not JsonObject nextObject)
            return (nextValue)?.DeepClone();
        IReadOnlyList<LuaTypeMetadata> metadata = type?.Kind == LuaMetadataTypeKind.Named
            && metadataService.GetType(type.Name) is not null ? metadataService.ResolveMro(type.Name) : [];
        JsonObject result = (JsonObject)inheritedObject.DeepClone();
        foreach (KeyValuePair<string, JsonNode?> pair in nextObject)
        {
            LuaMetadataType? childType = type?.Kind == LuaMetadataTypeKind.Dictionary
                ? type.Arguments[1]
                : metadata.Select(owner => owner.Fields.GetValueOrDefault(pair.Key)).FirstOrDefault(field => field is not null)?.Type.Schema;
            result.TryGetPropertyValue(pair.Key, out JsonNode? previous);
            result[pair.Key] = mergeFieldValue(childType, previous, pair.Value);
        }
        return result;
    }

    private static JsonNode? mergeNodes(JsonNode? inheritedValue, JsonNode? nextValue)
    {
        if (inheritedValue is JsonObject inheritedObject && nextValue is JsonObject nextObject)
        {
            JsonObject result = (JsonObject)inheritedObject.DeepClone();
            foreach (KeyValuePair<string, JsonNode?> pair in nextObject)
            {
                result.TryGetPropertyValue(pair.Key, out JsonNode? currentValue);
                result[pair.Key] = mergeNodes(currentValue, pair.Value);
            }
            return result;
        }
        return (nextValue)?.DeepClone();
    }

    private void ensureMetadataRevision()
    {
        long revision = metadataService.CacheRevision;
        if (metadataRevision == revision)
            return;
        metadataRevision = revision;
        clearResolutionCaches();
    }

    private void clearResolutionCaches()
    {
        templateCache.Clear();
        casts = null;
        revision++;
    }

    private void onContentInvalidated(object? sender, EditorDocumentsChangedEventArgs args)
    {
        if (args.Reset)
        {
            metadataService.ClearCache();
            clearResolutionCaches();
            metadataRevision = metadataService.CacheRevision;
            return;
        }
        HashSet<string> changedKeys = new(StringComparer.Ordinal);
        foreach (EditorDocumentChange change in args.Changes)
        {
            if (change.Section != "Blueprints" || !change.ContentChanged && !change.IdentityChanged)
                continue;
            if (change.PreviousKey is string previousKey)
                changedKeys.Add(previousKey);
            if (change.Key is string key)
                changedKeys.Add(key);
        }
        if (changedKeys.Count == 0)
            return;
        if (casts is not null && changedKeys.Any(key => !casts.HasParent(key, blueprints?.GetValueOrDefault(key))))
            casts = null;
        foreach (string reference in templateCache.Where(pair => pair.Value.DependsOn(changedKeys))
                     .Select(pair => pair.Key).ToArray())
            templateCache.Remove(reference);
        revision++;
    }

    private sealed record BlueprintRootResolution(
        string? TerminalReference,
        LuaTypeReference? RootType,
        IReadOnlyList<LuaTypeReference> MetadataBases,
        IReadOnlyList<(string Reference, BlueprintCompatibilityType Type)> CompatibilityTypes,
        IReadOnlyList<LuaTypeReference> ProbedMetadataTypes
    );

    private sealed class ResolvedBlueprintTemplate
    {
        private readonly string classReference;
        private readonly string? terminalReference;
        private readonly LuaTypeReference? rootType;
        private readonly IReadOnlyList<string> metadataOrder;
        private readonly IReadOnlyDictionary<string, BlueprintFieldMetadata> schema;
        private readonly IReadOnlyDictionary<string, string?> fieldSources;
        private readonly IReadOnlyDictionary<string, JsonNode?> metadataDefaults;
        private readonly IReadOnlySet<string> fieldsWithMetadataDefaults;
        private readonly IReadOnlyList<string> blueprintOrder;
        private readonly IReadOnlyDictionary<string, JsonNode?> blueprintValues;
        private readonly IReadOnlySet<string> blueprintFieldSet;
        private readonly JsonObject classMeta;
        private readonly IReadOnlyList<string> invalidVars;
        private readonly JsonObject rectRangeVars;
        private readonly bool scriptMixin;
        private readonly bool hasBlueprintParent;
        private readonly bool parentScriptMixin;
        private readonly IReadOnlyList<string> localMixinFieldNames;
        private readonly string? scriptMixinError;
        private readonly LuaMetadataDependencySnapshot dependencies;
        private readonly IReadOnlySet<string> blueprintDependencies;
        private readonly BlueprintAttributeSchema attributeSchema;
        private readonly BlueprintComponents components;
        private readonly IReadOnlySet<string>? selectedFields;

        public ResolvedBlueprintTemplate(
            string classReference,
            string? terminalReference,
            LuaTypeReference? rootType,
            IReadOnlyList<string> metadataOrder,
            IReadOnlyDictionary<string, BlueprintFieldMetadata> schema,
            IReadOnlyDictionary<string, string?> fieldSources,
            IReadOnlyDictionary<string, JsonNode?> metadataDefaults,
            IReadOnlySet<string> fieldsWithMetadataDefaults,
            IReadOnlyList<string> blueprintOrder,
            IReadOnlyDictionary<string, JsonNode?> blueprintValues,
            IReadOnlySet<string> blueprintFieldSet,
            JsonObject classMeta,
            IReadOnlyList<string> invalidVars,
            JsonObject rectRangeVars,
            bool scriptMixin,
            bool hasBlueprintParent,
            bool parentScriptMixin,
            IReadOnlyList<string> localMixinFieldNames,
            string? scriptMixinError,
            long metadataRevision,
            LuaMetadataDependencySnapshot dependencies,
            IReadOnlySet<string> blueprintDependencies,
            BlueprintAttributeSchema attributeSchema,
            BlueprintComponents components,
            IReadOnlySet<string>? selectedFields)
        {
            this.classReference = classReference;
            this.attributeSchema = attributeSchema;
            this.components = components;
            this.selectedFields = selectedFields;
            this.terminalReference = terminalReference;
            this.rootType = rootType;
            this.metadataOrder = metadataOrder.ToArray();
            this.schema = schema;
            this.fieldSources = fieldSources;
            this.metadataDefaults = metadataDefaults;
            this.fieldsWithMetadataDefaults = new HashSet<string>(fieldsWithMetadataDefaults, StringComparer.Ordinal);
            this.blueprintOrder = blueprintOrder.ToArray();
            this.blueprintValues = blueprintValues;
            this.blueprintFieldSet = new HashSet<string>(blueprintFieldSet, StringComparer.Ordinal);
            this.classMeta = classMeta;
            this.invalidVars = invalidVars.ToArray();
            this.rectRangeVars = rectRangeVars;
            this.scriptMixin = scriptMixin;
            this.hasBlueprintParent = hasBlueprintParent;
            this.parentScriptMixin = parentScriptMixin;
            this.localMixinFieldNames = localMixinFieldNames.ToArray();
            this.scriptMixinError = scriptMixinError;
            MetadataRevision = metadataRevision;
            this.dependencies = dependencies;
            this.blueprintDependencies = new HashSet<string>(blueprintDependencies, StringComparer.Ordinal);
        }

        public long MetadataRevision { get; }
        public bool IsCaptureConsistent => dependencies.IsConsistent;

        public bool DependsOn(IReadOnlySet<string> keys) => blueprintDependencies.Any(keys.Contains);

        public bool IsCurrent(LuaMetadataService metadataService)
        {
            return MetadataRevision == metadataService.CacheRevision
                && metadataService.AreDependenciesCurrent(dependencies);
        }

        public ResolvedBlueprintClass Materialize(JsonObject? overrides, long resolverRevision)
        {
            foreach (BlueprintFieldMetadata field in schema.Values)
                if (includesField(field.Name) && field.Type.Schema.ContainsEnum)
                {
                    attributeSchema.ValidateType(field.Type.Schema, classReference, "attribute '" + field.Name + "'");
                    if (blueprintValues.TryGetValue(field.Name, out JsonNode? saved))
                        attributeSchema.ValidateValue(field.Type.Schema, saved, classReference, "attrs." + field.Name);
                }
            if (overrides is not null)
            {
                foreach (KeyValuePair<string, JsonNode?> entry in overrides)
                {
                    if (entry.Key == "componentOverrides" || !includesField(entry.Key))
                        continue;
                    if (!schema.TryGetValue(entry.Key, out BlueprintFieldMetadata? field))
                        throw BlueprintAttributeSchema.Error(classReference, "undeclared override '" + entry.Key + "'");
                    attributeSchema.ValidateValue(field.Type.WithDefaultModule(field.DeclaringType.ModuleName).Schema,
                        entry.Value, classReference, "overrides." + entry.Key, instanceOverride: true);
                }
            }
            List<ResolvedBlueprintField> fields = [];
            HashSet<string> added = new(StringComparer.Ordinal);
            foreach (string name in metadataOrder)
            {
                BlueprintFieldMetadata fieldMetadata = schema[name];
                bool hasBlueprintValue = blueprintFieldSet.Contains(name);
                bool hasDefault = fieldsWithMetadataDefaults.Contains(name);
                bool hasOverride = overrides?.ContainsKey(name) == true;
                JsonNode? blueprintDefaultValue = getBlueprintDefault(name);
                JsonNode? value = hasOverride ? overrides![name] : blueprintDefaultValue;
                if (hasOverride && value is JsonObject surface && SurfacePropertyFields.IsActorField(name, fieldSources.GetValueOrDefault(name)))
                    value = SurfacePropertyFields.Merge(blueprintDefaultValue, surface);
                if (name == "materialParameters" && !hasOverride && overrides?["material"] is JsonValue material
                    && fieldSources.GetValueOrDefault(name) == "Engine.Actor"
                    && material.GetValue<string>() != JsonScalar.String(getBlueprintDefault("material"), string.Empty))
                    value = new JsonObject();
                fields.Add(new ResolvedBlueprintField(
                    name,
                    fieldMetadata.Type,
                    value,
                    blueprintDefaultValue,
                    fieldMetadata,
                    false,
                    hasBlueprintValue || hasDefault,
                    fieldSources.GetValueOrDefault(name),
                    hasOverride));
                added.Add(name);
            }

            foreach (string name in blueprintOrder)
            {
                if (added.Contains(name))
                    continue;
                JsonNode? blueprintDefaultValue = blueprintValues[name];
                JsonNode? value = overrides?.ContainsKey(name) == true
                    ? overrides[name]
                    : blueprintDefaultValue;
                if (schema.TryGetValue(name, out BlueprintFieldMetadata? fieldMetadata))
                {
                    fields.Add(new ResolvedBlueprintField(
                        name,
                        fieldMetadata.Type,
                        value,
                        blueprintDefaultValue,
                        fieldMetadata,
                        false,
                        true,
                        fieldSources.GetValueOrDefault(name),
                        overrides?.ContainsKey(name) == true));
                }
                else
                {
                    throw BlueprintAttributeSchema.Error(classReference, "undeclared attribute '" + name + "'");
                }
                added.Add(name);
            }

            if (overrides is not null)
            {
                foreach (KeyValuePair<string, JsonNode?> pair in overrides)
                {
                    if (pair.Key == "componentOverrides" || !includesField(pair.Key))
                        continue;
                    if (added.Contains(pair.Key))
                        continue;
                    if (schema.TryGetValue(pair.Key, out BlueprintFieldMetadata? fieldMetadata))
                    {
                        fields.Add(new ResolvedBlueprintField(
                            pair.Key,
                            fieldMetadata.Type,
                            pair.Value,
                            null,
                            fieldMetadata,
                            false,
                            false,
                            fieldSources.GetValueOrDefault(pair.Key),
                            true));
                    }
                    else
                    {
                        throw BlueprintAttributeSchema.Error(classReference, "undeclared override '" + pair.Key + "'");
                    }
                    added.Add(pair.Key);
                }
            }

            return new ResolvedBlueprintClass(
                classReference,
                terminalReference,
                rootType,
                fields,
                classMeta,
                invalidVars,
                rectRangeVars,
                scriptMixin,
                hasBlueprintParent,
                parentScriptMixin,
                metadataOrder,
                localMixinFieldNames,
                scriptMixinError,
                resolverRevision,
                MetadataRevision,
                blueprintDependencies)
            {
                Components = components.Materialize(classReference, overrides),
                ReadComponentTypes = components.ReadTypes,
            };
        }

        private JsonNode? getBlueprintDefault(string name) =>
            blueprintValues.TryGetValue(name, out JsonNode? value) ? value : metadataDefaults.GetValueOrDefault(name);

        private bool includesField(string name) => selectedFields is null || selectedFields.Contains(name);

    }
}
