using Ludork.Models;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Services;

public sealed class BlueprintNodeDefinitionCatalog
{
    private readonly LuaMetadataService metadataService;
    private readonly BlueprintClassResolver classResolver;
    private readonly Dictionary<string, IReadOnlyList<BlueprintGraphEventParameterDefinition>> eventParameters =
        new(StringComparer.Ordinal);
    private long cachedMetadataRevision = -1;
    private long cachedResolverRevision = -1;
    private JsonObject? cachedContextData;
    private string? cachedContextKey;
    private string? cachedContextParent;
    private ResolvedBlueprintClass? cachedContextClass;
    private BlueprintNodeDefinitionSet? cachedDefinitionSet;

    public BlueprintNodeDefinitionCatalog(
        LuaMetadataService metadataService,
        BlueprintClassResolver classResolver)
    {
        this.metadataService = metadataService;
        this.classResolver = classResolver;
    }

    public void Invalidate()
    {
        cachedMetadataRevision = -1;
        cachedResolverRevision = -1;
        cachedContextData = null;
        cachedContextKey = null;
        cachedContextParent = null;
        cachedContextClass = null;
        cachedDefinitionSet = null;
        eventParameters.Clear();
    }

    public BlueprintNodeDefinitionSet GetNodeDefinitionSet(
        BlueprintGraphContext? context = null,
        ResolvedBlueprintClass? resolvedContext = null)
    {
        using IDisposable metadataRead = metadataService.BeginRead();
        ResolvedBlueprintClass? resolved = ensureContextCache(context, resolvedContext);
        if (cachedDefinitionSet is not null)
            return cachedDefinitionSet;

        List<BlueprintGraphNodeDefinition> result = [];
        HashSet<string> definitionKeys = new(StringComparer.Ordinal);
        IReadOnlyList<LuaTypeMetadata> contextMro = resolved?.RootType is null
            ? []
            : metadataService.ResolveMro(resolved.RootType);
        HashSet<string> contextTypes = getContextTypeNames(contextMro);
        foreach (LuaNodeMemberMetadata member in metadataService.EnumerateNodeMembers(
                LuaNodeMemberKind.Function)
            .OrderBy(member => getRuntimeRootPriority(member.RuntimePath))
            .ThenBy(member => member.RuntimePath, StringComparer.Ordinal))
        {
            string runtimePath = getGlobalRuntimePath(member.RuntimePath);
            IReadOnlyList<string> aliases = getGlobalRuntimeAliases(member, runtimePath);
            addDefinition(
                result,
                definitionKeys,
                member,
                runtimePath,
                aliases,
                false,
                isContextRelevant(member, contextTypes));
        }

        result.AddRange(classResolver.Casts.Definitions);

        if (resolved?.RootType is not null)
        {
            foreach (LuaNodeMemberMetadata member in metadataService.GetNodeMembers(
                resolved.RootType,
                LuaNodeMemberKind.Function))
            {
                LuaNodeParameterMetadata? receiver = member.Parameters.FirstOrDefault();
                if (receiver is null
                    || receiver.Name != "self"
                    || receiver.Type.ModuleName is null
                    || receiver.Type.Schema.Kind != LuaMetadataTypeKind.Named)
                {
                    continue;
                }
                addDefinition(
                    result,
                    definitionKeys,
                    member,
                    member.Name,
                    getParentRuntimeAliases(member),
                    true,
                    true);
            }
        }

        if (context?.Data["parent"] is JsonValue parentValue
            && parentValue.TryGetValue(out string? parent)
            && !string.IsNullOrWhiteSpace(parent)
            && resolved?.ScriptMixin != true)
        {
            result.AddRange(GetParentEventDefinitions(parent));
        }

        BlueprintGraphNodeDefinition[] definitions = result.ToArray();
        eventParameters.Clear();
        if (resolved?.RootType is not null)
        {
            foreach (LuaNodeMemberMetadata eventMember in metadataService.GetNodeMembers(
                resolved.RootType,
                LuaNodeMemberKind.Event))
            {
                if (!eventParameters.ContainsKey(eventMember.Name))
                    eventParameters[eventMember.Name] = createEventParameters(eventMember);
            }
        }
        cachedDefinitionSet = new BlueprintNodeDefinitionSet(
            definitions,
            createDefinitionLookup(definitions),
            eventParameters);
        cachedMetadataRevision = metadataService.Revision;
        return cachedDefinitionSet;
    }

    public IReadOnlyList<BlueprintGraphNodeDefinition> GetParentEventDefinitions(string parent)
    {
        using IDisposable metadataRead = metadataService.BeginRead();
        ResolvedBlueprintClass resolved = classResolver.Resolve(parent);
        if (resolved.ScriptMixin)
            return [];
        IReadOnlyList<LuaNodeMemberMetadata> members = resolved.RootType is null
            ? []
            : metadataService.GetNodeMembers(resolved.RootType, LuaNodeMemberKind.Event);
        List<BlueprintGraphNodeDefinition> definitions = [];
        foreach (string eventName in classResolver.GetEventNames(parent))
        {
            string runtimePath = "super." + eventName;
            LuaNodeMemberMetadata? member = members.FirstOrDefault(value => value.Name == eventName);
            List<BlueprintGraphPortDefinition> ports = member is null
                ? [new BlueprintGraphPortDefinition("in", BlueprintGraphPortKind.Exec, BlueprintGraphPortDirection.Input, 0)]
                : createDefinition(member, runtimePath, [], true, true, metadataService.Enums.Read).Ports
                    .Where(port => port.Direction == BlueprintGraphPortDirection.Input).ToList();
            if (!ports.Any(port => port.Kind == BlueprintGraphPortKind.Exec))
                ports.Insert(0, new BlueprintGraphPortDefinition("in", BlueprintGraphPortKind.Exec, BlueprintGraphPortDirection.Input, 0));
            ports.Add(new BlueprintGraphPortDefinition("default", BlueprintGraphPortKind.Exec, BlueprintGraphPortDirection.Output, 0));
            definitions.Add(new BlueprintGraphNodeDefinition(
                runtimePath, ports, member?.Meta, memberName: eventName,
                declaringType: member?.DeclaringType, isParent: true, isContextRelevant: true)
            {
                Member = member,
            });
        }
        return definitions;
    }

    private static IReadOnlyDictionary<string, BlueprintGraphNodeDefinition> createDefinitionLookup(
        IReadOnlyList<BlueprintGraphNodeDefinition> definitions)
    {
        Dictionary<string, BlueprintGraphNodeDefinition> result = new(StringComparer.Ordinal);
        Dictionary<string, int> priorities = new(StringComparer.Ordinal);
        foreach (BlueprintGraphNodeDefinition definition in definitions)
        {
            IEnumerable<string> paths = definition.RuntimeAliases
                .Prepend(definition.RuntimePath)
                .Where(path => !string.IsNullOrWhiteSpace(path))
                .Distinct(StringComparer.Ordinal);
            foreach (string path in paths)
            {
                int priority = definition.IsParent ? 1000 : 0;
                priority += string.Equals(path, definition.RuntimePath, StringComparison.Ordinal)
                    ? 200
                    : 100;
                if (priorities.TryGetValue(path, out int currentPriority)
                    && currentPriority >= priority)
                {
                    continue;
                }
                priorities[path] = priority;
                result[path] = definition;
            }
        }
        return result;
    }

    private static IReadOnlyList<BlueprintGraphEventParameterDefinition> createEventParameters(
        LuaNodeMemberMetadata eventMember)
    {
        List<BlueprintGraphEventParameterDefinition> result = [];
        for (int index = 0; index < eventMember.Parameters.Count; index++)
        {
            LuaNodeParameterMetadata parameter = eventMember.Parameters[index];
            result.Add(new BlueprintGraphEventParameterDefinition(
                $"default_{index}",
                parameter.Name,
                parameter.Type.QualifiedName,
                index));
        }
        return result.ToArray();
    }

    private ResolvedBlueprintClass? ensureContextCache(
        BlueprintGraphContext? context,
        ResolvedBlueprintClass? resolvedContext)
    {
        long metadataRevision = metadataService.Revision;
        long resolverRevision = classResolver.Revision;
        JsonObject? data = context?.Data;
        string key = context?.BlueprintKey ?? string.Empty;
        string parent = data?["parent"]?.ToJsonString() ?? string.Empty;
        bool suppliedContextIsCurrent = resolvedContext is not null
            && resolvedContext.ResolverRevision == resolverRevision
            && resolvedContext.MetadataRevision == metadataService.CacheRevision;
        if (cachedMetadataRevision == metadataRevision
            && cachedResolverRevision == resolverRevision
            && ReferenceEquals(cachedContextData, data)
            && string.Equals(cachedContextKey, key, StringComparison.Ordinal)
            && string.Equals(cachedContextParent, parent, StringComparison.Ordinal)
            && (!suppliedContextIsCurrent || ReferenceEquals(cachedContextClass, resolvedContext)))
        {
            return cachedContextClass;
        }

        cachedContextClass = suppliedContextIsCurrent
            ? resolvedContext
            : context is null
                ? null
                : context.BlueprintKey is null && context.Data["parent"] is null
                    ? classResolver.Resolve(string.Empty)
                    : classResolver.ResolveBlueprint(context.Data, context.BlueprintKey);
        cachedContextData = data;
        cachedContextKey = key;
        cachedContextParent = parent;
        cachedMetadataRevision = metadataService.Revision;
        cachedResolverRevision = classResolver.Revision;
        cachedDefinitionSet = null;
        eventParameters.Clear();
        return cachedContextClass;
    }

    private void addDefinition(
        ICollection<BlueprintGraphNodeDefinition> target,
        ISet<string> definitionKeys,
        LuaNodeMemberMetadata member,
        string runtimePath,
        IReadOnlyList<string> runtimeAliases,
        bool isParent,
        bool isContextRelevant)
    {
        string key = (isParent ? "parent:" : "global:") + member.RuntimePath;
        if (!definitionKeys.Add(key))
            return;
        target.Add(createDefinition(
            member,
            runtimePath,
            runtimeAliases,
            isParent,
            isContextRelevant,
            metadataService.Enums.Read));
    }

    internal static BlueprintGraphNodeDefinition CreateCastDefinition(LuaTypeReference target)
    {
        string path = BlueprintCastCatalog.Path(target.QualifiedName);
        LuaNodeMemberMetadata member = new("Cast", LuaNodeMemberKind.Function,
            [new LuaNodeParameterMetadata("value", new LuaTypeReference(null, "any"), true, null)],
            [new LuaNodeReturnMetadata("result", target)], [], [], null, [], [], null, true, [], target);
        return createDefinition(member, path, [path], false, true, null, path);
    }

    private static BlueprintGraphNodeDefinition createDefinition(
        LuaNodeMemberMetadata member,
        string runtimePath,
        IReadOnlyList<string> runtimeAliases,
        bool isParent,
        bool isContextRelevant,
        Func<LuaMetadataType, LuaEnumDefinition>? resolveEnum,
        string? metadataPath = null)
    {
        List<BlueprintGraphPortDefinition> ports = [];
        IReadOnlyList<string> executionOutputs = member.Pure
            ? []
            : getExecutionOutputs(member);
        bool hasExecution = !member.Pure;
        if (hasExecution)
        {
            ports.Add(new BlueprintGraphPortDefinition(
                "in",
                BlueprintGraphPortKind.Exec,
                BlueprintGraphPortDirection.Input,
                0));
        }

        for (int index = 0; index < member.Parameters.Count; index++)
        {
            LuaNodeParameterMetadata parameter = member.Parameters[index];
            JsonObject parameterMeta = extractParameterMeta(
                member.Meta,
                parameter.Name,
                member.Parameters.Count == 1);
            ports.Add(new BlueprintGraphPortDefinition(
                parameter.Name,
                BlueprintGraphPortKind.Params,
                BlueprintGraphPortDirection.Input,
                index,
                parameter.Type.QualifiedName,
                index,
                true,
                parameter.Type.Schema.ContainsEnum ? null : getParameterDefault(parameter, resolveEnum),
                parameterMeta,
                resolveEnum,
                parameter.Type.Schema.ContainsEnum ? () => getParameterDefault(parameter, resolveEnum) : null));
        }

        for (int index = 0; index < executionOutputs.Count; index++)
        {
            ports.Add(new BlueprintGraphPortDefinition(
                executionOutputs[index],
                BlueprintGraphPortKind.Exec,
                BlueprintGraphPortDirection.Output,
                index));
        }

        int returnPinIndex = 0;
        foreach (LuaNodeReturnMetadata returnValue in member.Returns)
        {
            ports.Add(new BlueprintGraphPortDefinition(
                returnValue.Name,
                BlueprintGraphPortKind.Params,
                BlueprintGraphPortDirection.Output,
                returnPinIndex,
                returnValue.Type.QualifiedName));
            returnPinIndex++;
        }

        return new BlueprintGraphNodeDefinition(
            runtimePath,
            ports,
            member.Meta,
            runtimeAliases,
            metadataPath ?? member.RuntimePath,
            member.Name,
            member.DeclaringType,
            isParent,
            isContextRelevant,
            member.IsLatent)
        {
            Member = member,
        };
    }

    private static string getGlobalRuntimePath(string runtimePath)
    {
        string[] parts = runtimePath.Split('.', StringSplitOptions.RemoveEmptyEntries);
        return parts.Length > 1 && isProjectRoot(parts[0])
            ? string.Join('.', parts.Skip(1))
            : runtimePath;
    }

    private static IReadOnlyList<string> getGlobalRuntimeAliases(
        LuaNodeMemberMetadata member,
        string runtimePath)
    {
        HashSet<string> aliases = new(StringComparer.Ordinal)
        {
            runtimePath,
            member.RuntimePath,
        };
        return aliases.ToArray();
    }

    private static IReadOnlyList<string> getParentRuntimeAliases(LuaNodeMemberMetadata member)
    {
        return [member.Name, "self." + member.Name];
    }

    private static bool isProjectRoot(string name)
    {
        return name is "Source" or "Global" or "Engine";
    }

    private static int getRuntimeRootPriority(string runtimePath)
    {
        string root = runtimePath.Split('.', StringSplitOptions.RemoveEmptyEntries)
            .FirstOrDefault() ?? string.Empty;
        return root switch
        {
            "Source" => 0,
            "GlobalFunctions" => 1,
            "Global" => 2,
            "Engine" => 3,
            _ => 4,
        };
    }

    private static HashSet<string> getContextTypeNames(IReadOnlyList<LuaTypeMetadata> contextMro)
    {
        HashSet<string> result = new(StringComparer.Ordinal);
        foreach (LuaTypeMetadata metadata in contextMro)
        {
            result.Add(normalizeTypeName(metadata.Type.QualifiedName));
            result.Add(normalizeTypeName(metadata.Type.TypeName));
        }
        return result;
    }

    private static bool isContextRelevant(
        LuaNodeMemberMetadata member,
        IReadOnlySet<string> contextTypes)
    {
        if (member.RuntimePath.StartsWith("GlobalFunctions.", StringComparison.Ordinal))
            return true;
        if (matchesContextType(member.DeclaringType, contextTypes)
            || member.Returns.Any(returnValue => matchesContextType(returnValue.Type, contextTypes)))
        {
            return true;
        }
        return member.Parameters.Any(parameter => matchesContextType(parameter.Type, contextTypes));
    }

    private static bool matchesContextType(
        LuaTypeReference type,
        IReadOnlySet<string> contextTypes)
    {
        return contextTypes.Contains(normalizeTypeName(type.QualifiedName))
            || contextTypes.Contains(normalizeTypeName(type.TypeName));
    }

    private static string normalizeTypeName(string typeName)
    {
        string result = typeName;
        while (result.EndsWith("[]", StringComparison.Ordinal))
            result = result[..^2];
        return result;
    }

    private static IReadOnlyList<string> getExecutionOutputs(LuaNodeMemberMetadata member)
    {
        if (member.ExecutionOutputs.Count != 0)
            return member.ExecutionOutputs;
        if (member.IsLatent)
        {
            return member.LatentOutputs.Count != 0
                ? member.LatentOutputs
                : ["Started", "Finished"];
        }
        if (isEnabled(member.LoopNode))
            return ["LoopBody", "Completed"];
        return member.Kind == LuaNodeMemberKind.Event || !member.Pure
            ? ["default"]
            : [];
    }

    private static JsonNode? getParameterDefault(LuaNodeParameterMetadata parameter,
        Func<LuaMetadataType, LuaEnumDefinition>? resolveEnum)
    {
        if (parameter.HasDefaultValue)
            return parameter.DefaultValue?.DeepClone();
        return LuaMetadataValueDefaults.TryCreateLiteral(parameter.Type.Schema, out JsonNode? value, resolveEnum)
            ? value
            : null;
    }

    private static JsonObject extractParameterMeta(
        JsonObject memberMeta,
        string parameterName,
        bool isOnlyParameter)
    {
        JsonObject result = [];
        foreach (KeyValuePair<string, JsonNode?> entry in memberMeta)
        {
            if (entry.Key is "DisplayName"
                or "DisplayDesc"
                or "VariableDisplayNames"
                or "ParameterDisplayNames"
                or "VariableDisplayDescs"
                or "ParameterDisplayDescs")
            {
                continue;
            }
            if (tryExtractParameterValue(entry.Value, parameterName, out JsonNode? extracted))
            {
                result[entry.Key] = extracted;
            }
            else if (isOnlyParameter && entry.Value is not null)
            {
                result[entry.Key] = entry.Value.DeepClone();
            }
        }
        return result;
    }

    private static bool tryExtractParameterValue(
        JsonNode? value,
        string parameterName,
        out JsonNode? extracted)
    {
        if (value is JsonObject valueObject)
        {
            if (valueObject.TryGetPropertyValue(parameterName, out JsonNode? namedValue))
            {
                extracted = namedValue?.DeepClone();
                return true;
            }
            extracted = null;
            return false;
        }
        if (value is JsonArray valueArray)
        {
            foreach (JsonNode? item in valueArray)
            {
                if (item is JsonArray tuple
                    && tuple.Count != 0
                    && JsonScalar.String(tuple[0]) is string tupleName
                    && string.Equals(tupleName, parameterName, StringComparison.Ordinal))
                {
                    if (tuple.Count == 2)
                    {
                        extracted = tuple[1]?.DeepClone();
                        return true;
                    }
                    JsonArray remaining = [];
                    for (int index = 1; index < tuple.Count; index++)
                        remaining.Add(tuple[index]?.DeepClone());
                    extracted = remaining;
                    return true;
                }
                if (item is JsonObject itemObject
                    && string.Equals(
                        JsonScalar.String(itemObject["name"] ?? itemObject["field"] ?? itemObject["parameter"]),
                        parameterName,
                        StringComparison.Ordinal))
                {
                    extracted = itemObject.TryGetPropertyValue("value", out JsonNode? itemValue)
                        ? itemValue?.DeepClone()
                        : itemObject.DeepClone();
                    return true;
                }
                if (string.Equals(JsonScalar.String(item), parameterName, StringComparison.Ordinal))
                {
                    extracted = JsonValue.Create(true);
                    return true;
                }
            }
            extracted = null;
            return false;
        }
        if (string.Equals(JsonScalar.String(value), parameterName, StringComparison.Ordinal))
        {
            extracted = JsonValue.Create(true);
            return true;
        }
        extracted = null;
        return false;
    }

    private static bool isEnabled(JsonNode? value)
    {
        if (value is null)
            return false;
        return value is not JsonValue scalar
            || !scalar.TryGetValue(out bool enabled)
            || enabled;
    }
}
