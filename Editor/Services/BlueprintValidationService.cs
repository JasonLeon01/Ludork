using Ludork.Models;
using MoonSharp.Interpreter;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Services;

public sealed record BlueprintValidationResult(
    string BlueprintKey,
    bool IsValid,
    IReadOnlyList<string> Errors
);

public sealed class BlueprintValidationService
{
    private readonly string projectPath;
    private readonly Func<string, JsonObject?> readBlueprint;
    private readonly Func<IReadOnlyDictionary<string, JsonObject>> captureBlueprints;
    private readonly Func<IReadOnlyDictionary<string, JsonObject>> captureGeneralData;
    private readonly Func<ProjectEnumCatalog> captureEnums;
    private readonly LuaMetadataService metadataService;
    private readonly BlueprintClassResolver classResolver;
    private readonly ProjectDataStore? store;

    public BlueprintValidationService(
        ProjectDataStore gameData,
        LuaMetadataService metadataService,
        BlueprintClassResolver classResolver)
    {
        store = gameData;
        projectPath = gameData.ProjectPath;
        readBlueprint = gameData.ReadReferenceBlueprint;
        captureBlueprints = () => gameData.GetReferenceSection("Blueprints")
            .ToDictionary(pair => pair.Key, pair => pair.Value, StringComparer.Ordinal);
        captureGeneralData = () => SnapshotJson.ToDictionary(gameData.General.GeneralData);
        captureEnums = gameData.GetProjectEnumCatalog;
        this.metadataService = metadataService;
        this.classResolver = classResolver;
    }

    internal BlueprintValidationService(string projectPath, IReadOnlyDictionary<string, JsonObject> blueprints,
        IReadOnlyDictionary<string, JsonObject> generalData, ProjectEnumCatalog enums,
        LuaMetadataService metadataService, BlueprintClassResolver classResolver)
    {
        this.projectPath = projectPath;
        readBlueprint = key => blueprints.GetValueOrDefault(key);
        captureBlueprints = () => blueprints;
        captureGeneralData = () => generalData;
        captureEnums = () => enums;
        this.metadataService = metadataService;
        this.classResolver = classResolver;
    }

    public BlueprintValidationResult ValidateBlueprint(string blueprintKey, JsonObject? data = null)
        => ValidateBlueprint(blueprintKey, data, out _);

    internal BlueprintValidationResult ValidateBlueprint(string blueprintKey, JsonObject? data,
        out BlueprintNodeDefinitionSet? definitions, InstancedSpriteValidation? sprites = null)
    {
        definitions = null;
        string key = BlueprintReference.NormalizeKey(blueprintKey);
        List<string> errors = [];
        if (data is null)
            data = readBlueprint(key);
        if (data is null)
        {
            errors.Add($"Blueprint \"{key}\" was not found in project data");
            return new BlueprintValidationResult(key, false, errors);
        }

        string? type = JsonScalar.String(data["type"]);
        if (type is not null && type != "blueprint")
            errors.Add("Blueprint \"type\" must be \"blueprint\" when present");

        string? parent = JsonScalar.String(data["parent"]);
        if (string.IsNullOrWhiteSpace(parent))
        {
            errors.Add("Blueprint \"parent\" must be a non-empty string");
            return new BlueprintValidationResult(key, false, errors);
        }
        validateParent(key, data, parent.Trim(), errors);
        validateBlueprintModeChain(key, data, errors);
        ResolvedBlueprintClass resolved;
        try
        {
            resolved = validateScriptMixin(key, data, errors);
            classResolver.ValidateChildActors(resolved);
        }
        catch (InvalidDataException exception)
        {
            errors.Add(exception.Message);
            return new BlueprintValidationResult(key, false, errors);
        }
        validatePathAttributes(data, resolved, errors);
        if (sprites is null && store is not null && resolved.Components.Count != 0)
            sprites = new InstancedSpriteValidation(store);
        if (sprites is not null)
            errors.AddRange(sprites.Validate(resolved));

        bool hasGraph = data.TryGetPropertyValue("graph", out JsonNode? graphNode);
        if (!hasGraph)
        {
            if (!resolved.ScriptMixin)
                errors.Add("Blueprint \"graph\" must be an object");
            return new BlueprintValidationResult(key, errors.Count == 0, errors);
        }
        if (graphNode is not JsonObject graph)
        {
            errors.Add("Blueprint \"graph\" must be an object");
            return new BlueprintValidationResult(key, false, errors);
        }
        validateGraphStructure(graph, errors);
        if (errors.Count == 0 && !resolved.ScriptMixin)
            definitions = validateGraphDefinitions(key, data, graph, errors, resolved);
        return new BlueprintValidationResult(key, errors.Count == 0, errors);
    }

    private ResolvedBlueprintClass validateScriptMixin(
        string blueprintKey,
        JsonObject data,
        ICollection<string> errors)
    {
        JsonObject? attrs = data["attrs"] as JsonObject;
        if (attrs is null)
        {
            errors.Add("Blueprint \"attrs\" must be an object");
            attrs = [];
        }
        if (attrs.ContainsKey("scriptMixin") && !JsonScalar.TryGetBool(attrs["scriptMixin"], out bool _))
            errors.Add("scriptMixin must be a boolean");

        ResolvedBlueprintClass resolved = classResolver.ResolveBlueprint(data, blueprintKey);
        if (!resolved.ScriptMixin)
            return resolved;

        string? localPath = JsonScalar.String(attrs["scriptPath"]);
        if (!resolved.HasBlueprintParent && string.IsNullOrWhiteSpace(localPath))
            errors.Add("A root ScriptMixin blueprint must declare scriptPath");
        if (attrs.ContainsKey("scriptPath") && string.IsNullOrWhiteSpace(localPath))
            errors.Add("A local scriptPath must be a non-empty string");
        if (!string.IsNullOrWhiteSpace(localPath))
            validateScriptMixinPath(localPath, errors);
        if (!string.IsNullOrWhiteSpace(resolved.ScriptMixinError))
            errors.Add("Mixin metadata is invalid: " + resolved.ScriptMixinError);
        return resolved;
    }

    private void validateBlueprintModeChain(
        string blueprintKey,
        JsonObject data,
        ICollection<string> errors)
    {
        List<(string Key, JsonObject Data)> chain = [(blueprintKey, data)];
        HashSet<string> visited = new(StringComparer.Ordinal) { blueprintKey };
        string? parent = JsonScalar.String(data["parent"]);
        while (!string.IsNullOrWhiteSpace(parent)
            && BlueprintReference.IsReference(parent))
        {
            string parentKey = BlueprintReference.NormalizeKey(parent);
            if (!visited.Add(parentKey)
                || readBlueprint(parentKey) is not JsonObject parentData)
            {
                return;
            }
            chain.Add((parentKey, parentData));
            parent = JsonScalar.String(parentData["parent"]);
        }

        bool parentMode = false;
        for (int index = chain.Count - 1; index >= 0; index--)
        {
            (string key, JsonObject blueprint) = chain[index];
            if (blueprint["attrs"] is not JsonObject attrs
                || !attrs.ContainsKey("scriptMixin"))
            {
                continue;
            }
            if (!JsonScalar.TryGetBool(attrs["scriptMixin"], out bool localMode))
            {
                if (index != 0)
                    errors.Add($"Parent blueprint '{key}' scriptMixin must be a boolean");
                continue;
            }
            if (index != chain.Count - 1 && localMode != parentMode)
            {
                errors.Add(
                    $"Blueprint inheritance cannot mix ScriptMixin and Blueprint graph modes at '{key}'");
            }
            parentMode = localMode;
        }
    }

    private void validateScriptMixinPath(string scriptPath, ICollection<string> errors)
    {
        try
        {
            string normalized = ScriptMixinPaths.Normalize(scriptPath);
            string fullPath = ScriptMixinPaths.GetScriptPath(projectPath, normalized);
            if (!File.Exists(fullPath))
            {
                errors.Add($"Mixin script '{normalized}' was not found");
                return;
            }
            metadataService.LoadScriptMixinMetadata(normalized);
        }
        catch (InterpreterException exception)
        {
            errors.Add("Mixin metadata is invalid: " + (exception.DecoratedMessage ?? exception.Message));
        }
        catch (InvalidDataException exception)
        {
            errors.Add("Mixin path or metadata is invalid: " + exception.Message);
        }
        catch (IOException exception)
        {
            errors.Add("Mixin path or metadata could not be read: " + exception.Message);
        }
        catch (UnauthorizedAccessException exception)
        {
            errors.Add("Mixin path or metadata could not be read: " + exception.Message);
        }
    }

    public IReadOnlyList<BlueprintValidationResult> ValidateBlueprints(
        IEnumerable<string> blueprintKeys,
        IProgress<EditorOperationProgress>? progress = null)
    {
        string[] keys = blueprintKeys.Distinct(StringComparer.Ordinal)
            .OrderBy(key => key, StringComparer.Ordinal).ToArray();
        IReadOnlyDictionary<string, JsonObject> blueprints = captureBlueprints();
        ProjectEnumCatalog enums = captureEnums();
        LuaValidationReadCache reads = new(projectPath, enums);
        InstancedSpriteValidation? sprites = store is null ? null : new InstancedSpriteValidation(store);
        return EditorValidationBatch.RunFiles(keys,
            () => new BlueprintValidationWorker(projectPath, blueprints, enums, reads: reads),
            (worker, key) => worker.Validation.ValidateBlueprint(key, null, out _, sprites),
            worker => worker.Dispose(),
            completed: completed => progress?.Report(new EditorOperationProgress(
                "EDIT_OPERATION_VALIDATING", null, completed, keys.Length)));
    }

    public IReadOnlyList<BlueprintValidationResult> ValidateGeneralDataGraphs()
    {
        return ValidateGeneralDataGraphs(captureGeneralData());
    }

    internal IReadOnlyList<BlueprintValidationResult> ValidateGeneralDataGraphs(
        IReadOnlyDictionary<string, JsonObject> generalData,
        IProgress<EditorOperationProgress>? progress = null)
    {
        List<BlueprintValidationResult> results = [];
        progress?.Report(new EditorOperationProgress("EDIT_OPERATION_VALIDATING", "General"));
        ProjectEnumCatalog enums = captureEnums();
        LuaValidationReadCache reads = new(projectPath, enums);
        IReadOnlyList<string> schemaErrors = GeneralDataSchemaValidation.Validate(generalData,
            reads.CreateEnums);
        if (schemaErrors.Count != 0)
            results.Add(new BlueprintValidationResult("GeneralData", false, schemaErrors));
        List<(string Key, JsonObject Graph)> graphs = [];
        foreach (KeyValuePair<string, JsonObject> typeEntry in generalData.OrderBy(entry => entry.Key, StringComparer.Ordinal))
        {
            if (typeEntry.Value["members"] is not JsonObject members)
                continue;
            foreach (KeyValuePair<string, JsonNode?> memberEntry in members)
                if (memberEntry.Value?["_graph"] is JsonObject graph)
                    graphs.Add(($"General/{typeEntry.Key}/{memberEntry.Key}", graph));
        }
        if (graphs.Count == 0)
            return results;
        IReadOnlyDictionary<string, JsonObject> blueprints = captureBlueprints();
        results.AddRange(EditorValidationBatch.Run(graphs,
            () => new BlueprintValidationWorker(projectPath, blueprints, enums, generalData: generalData, reads: reads),
            (worker, graph) => worker.Validation.ValidateFunctionGraph(graph.Key, graph.Graph, true, out _),
            worker => worker.Dispose(),
            completed: completed => progress?.Report(new EditorOperationProgress(
                "EDIT_OPERATION_VALIDATING", "General", completed, graphs.Count))));
        return results;
    }

    internal BlueprintValidationResult ValidateFunctionGraph(string key, JsonObject graph,
        bool general, out BlueprintNodeDefinitionSet? definitions)
    {
        definitions = null;
        List<string> errors = [];
        validateGraphStructure(graph, errors);
        if (errors.Count == 0)
        {
            ResolvedBlueprintClass owner = classResolver.Resolve(general ? "GlobalCore.GameplayEventData" : string.Empty);
            definitions = validateGraphDefinitions(key, new JsonObject(), graph, errors, owner, general);
        }
        return new BlueprintValidationResult(key, errors.Count == 0, errors);
    }

    private void validateParent(
        string blueprintKey,
        JsonObject data,
        string parent,
        ICollection<string> errors)
    {
        HashSet<string> visited = new(StringComparer.Ordinal) { blueprintKey };
        string currentParent = parent;
        while (BlueprintReference.IsReference(currentParent))
        {
            string parentKey = BlueprintReference.NormalizeKey(currentParent);
            if (!visited.Add(parentKey))
            {
                errors.Add($"Blueprint parent chain contains a cycle at '{currentParent}'");
                return;
            }
            JsonObject? parentData = parentKey == blueprintKey
                ? data
                : readBlueprint(parentKey);
            if (parentData is null)
            {
                errors.Add($"Parent blueprint '{currentParent}' was not found in project data");
                return;
            }
            string? nextParent = JsonScalar.String(parentData["parent"]);
            if (string.IsNullOrWhiteSpace(nextParent))
            {
                errors.Add($"Parent blueprint '{currentParent}' has no valid parent class");
                return;
            }
            currentParent = nextParent.Trim();
        }

        if (!isKnownNativeType(currentParent))
            errors.Add($"Parent class '{currentParent}' did not resolve to a type");
    }

    private bool isKnownNativeType(string reference)
    {
        LuaTypeReference parsed;
        try
        {
            parsed = LuaTypeReference.Parse(reference);
        }
        catch (ArgumentException)
        {
            return false;
        }
        return metadataService.GetRuntimeClassType(reference) is not null
            || BlueprintCompatibilityCatalog.TryGet(parsed.QualifiedName, out BlueprintCompatibilityType? compatibility)
                && compatibility is not null;
    }

    private static void validateGraphStructure(JsonObject graph, ICollection<string> errors)
    {
        if (graph["nodeGraph"] is not JsonObject nodeGraph)
        {
            errors.Add("graph.nodeGraph must be an object");
            return;
        }
        if (graph["startNodes"] is not JsonObject startNodes)
        {
            errors.Add("graph.startNodes must be an object");
            return;
        }

        foreach (KeyValuePair<string, JsonNode?> pair in nodeGraph)
        {
            string eventName = pair.Key;
            if (eventName.Length == 0)
            {
                errors.Add("graph.nodeGraph contains an invalid event name");
                continue;
            }
            if (pair.Value is not JsonObject eventData)
            {
                errors.Add($"graph.nodeGraph[\"{eventName}\"] must be an object");
                continue;
            }
            if (eventData["nodes"] is not JsonArray nodes)
            {
                errors.Add($"graph.nodeGraph[\"{eventName}\"].nodes must be a list");
                continue;
            }
            if (eventData["links"] is not JsonArray links)
            {
                errors.Add($"graph.nodeGraph[\"{eventName}\"].links must be a list");
                continue;
            }

            for (int index = 0; index < nodes.Count; index++)
            {
                if (nodes[index] is not JsonObject node)
                {
                    errors.Add($"graph.nodeGraph[\"{eventName}\"].nodes[{index}] must be an object");
                    continue;
                }
                string? nodeFunction = JsonScalar.String(node["nodeFunction"]);
                if (string.IsNullOrWhiteSpace(nodeFunction))
                {
                    errors.Add($"graph.nodeGraph[\"{eventName}\"].nodes[{index}].nodeFunction must be a non-empty string");
                }
                if (node["params"] is JsonNode parameters && parameters is not JsonArray)
                    errors.Add($"graph.nodeGraph[\"{eventName}\"].nodes[{index}].params must be a list");
            }

            for (int index = 0; index < links.Count; index++)
            {
                if (links[index] is not JsonObject link)
                {
                    errors.Add($"graph.nodeGraph[\"{eventName}\"].links[{index}] must be an object");
                    continue;
                }
                foreach (string field in new[] { "left", "right", "leftOutPin", "rightInPin", "linkType" })
                {
                    if (!link.ContainsKey(field))
                    {
                        errors.Add($"graph.nodeGraph[\"{eventName}\"].links[{index}] is missing required field \"{field}\"");
                    }
                }
                string path = $"graph.nodeGraph[\"{eventName}\"].links[{index}]";
                string? kind = JsonScalar.String(link["linkType"]);
                if (kind is not "Exec" and not "Params")
                    errors.Add(path + ".linkType must be Exec or Params");
                if (!JsonScalar.TryGetInt32(link["left"], out int _)
                    && (kind != "Params" || string.IsNullOrWhiteSpace(JsonScalar.String(link["left"]))))
                {
                    errors.Add(path + ".left must be a node index or a data event parameter");
                }
                if (!JsonScalar.TryGetInt32(link["right"], out int _))
                    errors.Add(path + ".right must be a node index");
                foreach (string pinField in new[] { "leftOutPin", "rightInPin" })
                {
                    if (!JsonScalar.TryGetInt32(link[pinField], out int pin) || pin < 0)
                        errors.Add(path + "." + pinField + " must be a non-negative integer");
                }
                if (JsonScalar.TryGetInt32(link["left"], out int left) && !isNodeIndexValid(left, nodes.Count))
                {
                    errors.Add($"graph.nodeGraph[\"{eventName}\"].links[{index}].left index {left} is out of range "
                        + $"(node count {nodes.Count}, valid indices 0-{Math.Max(nodes.Count - 1, 0)})");
                }
                if (JsonScalar.TryGetInt32(link["right"], out int right) && !isNodeIndexValid(right, nodes.Count))
                {
                    errors.Add($"graph.nodeGraph[\"{eventName}\"].links[{index}].right index {right} is out of range "
                        + $"(node count {nodes.Count}, valid indices 0-{Math.Max(nodes.Count - 1, 0)})");
                }
            }

            if (startNodes.ContainsKey(eventName) && startNodes[eventName] is JsonNode startNode)
            {
                if (!JsonScalar.TryGetInt32(startNode, out int startIndex))
                    errors.Add($"graph.startNodes[\"{eventName}\"] must be an integer or null");
                else if (!isNodeIndexValid(startIndex, nodes.Count))
                    errors.Add($"graph.startNodes[\"{eventName}\"] index {startIndex} is out of range");
            }
        }

        foreach (string eventName in startNodes.Select(pair => pair.Key))
        {
            if (!nodeGraph.ContainsKey(eventName))
                errors.Add($"graph.startNodes[\"{eventName}\"] has no matching graph in nodeGraph");
        }
    }

    private BlueprintNodeDefinitionSet validateGraphDefinitions(
        string key,
        JsonObject data,
        JsonObject graph,
        ICollection<string> errors,
        ResolvedBlueprintClass resolved,
        bool general = false)
    {
        using IDisposable metadataBatch = classResolver.BeginBatch();
        BlueprintGraphContext context = new(data, key);
        BlueprintNodeDefinitionCatalog catalog = new(metadataService, classResolver);
        BlueprintNodeDefinitionSet definitionSet = catalog.GetNodeDefinitionSet(context, resolved);
        string? graphParentType = resolved.RootType?.QualifiedName;
        IReadOnlyDictionary<string, BlueprintGraphNodeDefinition> lookup = definitionSet.RuntimeLookup;
        JsonObject nodeGraph = (JsonObject)graph["nodeGraph"]!;
        foreach (KeyValuePair<string, JsonNode?> pair in nodeGraph)
        {
            JsonObject eventData = (JsonObject)pair.Value!;
            JsonArray nodes = (JsonArray)eventData["nodes"]!;
            JsonArray links = (JsonArray)eventData["links"]!;
            IReadOnlyList<BlueprintGraphEventParameterDefinition> eventParameters = general
                ? [new BlueprintGraphEventParameterDefinition("default_0", "eventData", "GlobalCore.GameplayEventData", 0)]
                : definitionSet.EventParameters.TryGetValue(
                    pair.Key,
                    out IReadOnlyList<BlueprintGraphEventParameterDefinition>? parameters)
                    ? parameters
                    : [];
            Dictionary<string, BlueprintGraphEventParameterDefinition> parametersByKey = eventParameters
                .ToDictionary(parameter => parameter.ExternalKey, StringComparer.Ordinal);
            BlueprintGraphNodeDefinition?[] nodeDefinitions = new BlueprintGraphNodeDefinition?[nodes.Count];
            for (int index = 0; index < nodes.Count; index++)
            {
                JsonObject node = (JsonObject)nodes[index]!;
                string nodeFunction = JsonScalar.String(node["nodeFunction"])!;
                if (!lookup.TryGetValue(nodeFunction, out BlueprintGraphNodeDefinition? definition))
                {
                    errors.Add($"graph.nodeGraph[\"{pair.Key}\"].nodes[{index}].nodeFunction '{nodeFunction}' was not found");
                    continue;
                }
                nodeDefinitions[index] = definition;
                if (general && definition.IsLatent)
                    errors.Add($"graph.nodeGraph[\"{pair.Key}\"].nodes[{index}] uses latent node '{nodeFunction}'");
                validateReceiverParameter(
                    pair.Key,
                    index,
                    node["params"] as JsonArray,
                    definition,
                    links,
                    graphParentType,
                    errors);
                validatePathParameters(
                    pair.Key,
                    index,
                    node["params"] as JsonArray,
                    definition,
                    errors);
            }

            for (int nodeIndex = 0; nodeIndex < nodes.Count; nodeIndex++)
            {
                if (nodeDefinitions[nodeIndex] is not BlueprintGraphNodeDefinition definition
                    || nodes[nodeIndex]?["params"] is not JsonArray values)
                {
                    continue;
                }
                foreach (BlueprintGraphPortDefinition port in definition.Ports)
                {
                    if (port.Direction != BlueprintGraphPortDirection.Input
                        || port.Kind != BlueprintGraphPortKind.Params
                        || port.ParameterIndex is not int parameterIndex
                        || parameterIndex >= values.Count)
                    {
                        continue;
                    }
                    LuaMetadataType type = LuaMetadataType.Parse(port.TypeName);
                    string path = $"graph.nodeGraph[\"{pair.Key}\"].nodes[{nodeIndex}].params[{parameterIndex}]";
                    if (InstancedSpriteFields.IsInstanceInput(type))
                    {
                        if (!isConnected(links, nodeIndex, port.PinIndex)
                            && InstancedSpriteValidation.NodeInputError(metadataService, type, values[parameterIndex], key, path) is string issue)
                            errors.Add(issue);
                        continue;
                    }
                    LuaMetadataLiteralValidation.ValidateNodeParameter(type, values[parameterIndex], path, errors, metadataService.Enums.Read);
                }
            }

            HashSet<(int Node, int Pin)> linkedExecOutputPins = [];
            HashSet<(int Node, int Pin)> linkedDataInputs = [];
            if (JsonScalar.TryGetInt32(graph["startNodes"]![pair.Key], out int start)
                && nodeDefinitions[start]?.Member?.Pure == true)
                errors.Add($"graph.startNodes[\"{pair.Key}\"] targets pure node {start}");
            for (int linkIndex = 0; linkIndex < links.Count; linkIndex++)
            {
                JsonObject link = (JsonObject)links[linkIndex]!;
                validateConnectionType(pair.Key, linkIndex, link, nodeDefinitions, parametersByKey, errors);
                string? linkType = JsonScalar.String(link["linkType"]);
                if (linkType is not "Exec" and not "Params")
                    continue;
                if (linkType == "Params"
                    && JsonScalar.TryGetInt32(link["right"], out int dataTarget)
                    && JsonScalar.TryGetInt32(link["rightInPin"], out int dataPin)
                    && !linkedDataInputs.Add((dataTarget, dataPin)))
                {
                    errors.Add($"graph.nodeGraph[\"{pair.Key}\"].links[{linkIndex}]"
                        + $": data input pin {dataPin} of node {dataTarget} is already linked");
                }
                if (linkType == "Exec"
                    && JsonScalar.TryGetInt32(link["left"], out int execLeftIndex)
                    && JsonScalar.TryGetInt32(link["leftOutPin"], out int execLeftPin)
                    && !linkedExecOutputPins.Add((execLeftIndex, execLeftPin)))
                {
                    errors.Add($"graph.nodeGraph[\"{pair.Key}\"].links[{linkIndex}]"
                        + $": execution output pin {execLeftPin} of node {execLeftIndex} is already linked");
                }
                if (!JsonScalar.TryGetInt32(link["leftOutPin"], out int leftOutPin))
                {
                    errors.Add($"graph.nodeGraph[\"{pair.Key}\"].links[{linkIndex}].leftOutPin must be an integer");
                    continue;
                }

                if (JsonScalar.TryGetInt32(link["left"], out int leftIndex))
                {
                    if (!isNodeIndexValid(leftIndex, nodeDefinitions.Length)
                        || nodeDefinitions[leftIndex] is not BlueprintGraphNodeDefinition definition)
                    {
                        continue;
                    }
                    validateSourcePin(pair.Key, linkIndex, leftIndex, linkType, leftOutPin, definition, errors);
                    continue;
                }

                string? externalKey = JsonScalar.String(link["left"]);
                if (externalKey is null)
                    continue;
                if (linkType != "Params" || !parametersByKey.ContainsKey(externalKey))
                {
                    errors.Add($"graph.nodeGraph[\"{pair.Key}\"].links[{linkIndex}].left '{externalKey}' is not a valid event parameter");
                    continue;
                }
                if (leftOutPin != 0)
                {
                    errors.Add($"graph.nodeGraph[\"{pair.Key}\"].links[{linkIndex}]: event parameter '{externalKey}' only has data output pin 0");
                }
            }
        }
        return definitionSet;
    }

    private static bool isConnected(JsonArray links, int nodeIndex, int pinIndex) =>
        links.OfType<JsonObject>().Any(link =>
            JsonScalar.String(link["linkType"]) == "Params"
            && JsonScalar.TryGetInt32(link["right"], out int right) && right == nodeIndex
            && JsonScalar.TryGetInt32(link["rightInPin"], out int pin) && pin == pinIndex);

    private void validateReceiverParameter(
        string eventName,
        int nodeIndex,
        JsonArray? values,
        BlueprintGraphNodeDefinition definition,
        JsonArray links,
        string? graphParentType,
        ICollection<string> errors)
    {
        if (graphParentType is null)
            return;
        BlueprintGraphPortDefinition? receiver = definition.Ports.FirstOrDefault(port =>
            port.Direction == BlueprintGraphPortDirection.Input
            && port.Kind == BlueprintGraphPortKind.Params
            && port.ParameterIndex == 0
            && port.Name == "self");
        if (receiver is null
            || LuaTypeReference.Parse(receiver.TypeName).ModuleName is null
            || isConnected(links, nodeIndex, receiver.PinIndex))
        {
            return;
        }
        JsonNode? value = values?.FirstOrDefault() ?? receiver.DefaultValue;
        if (JsonScalar.String(value) == "self" && !metadataService.IsTypeAssignable(graphParentType, receiver.TypeName))
        {
            errors.Add($"graph.nodeGraph[\"{eventName}\"].nodes[{nodeIndex}].params[0]"
                + $" cannot use graph parent {graphParentType} as {receiver.TypeName}");
        }
    }

    private void validateConnectionType(
        string eventName,
        int linkIndex,
        JsonObject link,
        IReadOnlyList<BlueprintGraphNodeDefinition?> nodes,
        IReadOnlyDictionary<string, BlueprintGraphEventParameterDefinition> eventParameters,
        ICollection<string> errors)
    {
        string? kindName = JsonScalar.String(link["linkType"]);
        if (kindName is not "Exec" and not "Params")
            return;
        BlueprintGraphPortKind kind = kindName == "Exec" ? BlueprintGraphPortKind.Exec : BlueprintGraphPortKind.Params;
        string path = $"graph.nodeGraph[\"{eventName}\"].links[{linkIndex}]";
        if (!JsonScalar.TryGetInt32(link["right"], out int right) || right < 0 || right >= nodes.Count
            || !JsonScalar.TryGetInt32(link["rightInPin"], out int rightPin))
        {
            errors.Add(path + " has an invalid target node or input pin");
            return;
        }
        BlueprintGraphPortDefinition? target = nodes[right]?.Ports.FirstOrDefault(port =>
            port.Direction == BlueprintGraphPortDirection.Input && port.Kind == kind && port.PinIndex == rightPin);
        if (target is null)
        {
            errors.Add(path + " targets an undeclared input pin");
            return;
        }
        if (kind != BlueprintGraphPortKind.Params || !JsonScalar.TryGetInt32(link["leftOutPin"], out int leftPin))
            return;
        string? sourceType = null;
        if (JsonScalar.TryGetInt32(link["left"], out int left) && left >= 0 && left < nodes.Count)
        {
            sourceType = nodes[left]?.Ports.FirstOrDefault(port =>
                port.Direction == BlueprintGraphPortDirection.Output && port.Kind == kind && port.PinIndex == leftPin)?.TypeName;
        }
        else if (JsonScalar.String(link["left"]) is string key && eventParameters.TryGetValue(key, out BlueprintGraphEventParameterDefinition? parameter))
        {
            sourceType = parameter.TypeName;
        }
        if (sourceType is not null && !classResolver.Casts.IsAssignable(sourceType, target.TypeName, metadataService.IsTypeAssignable))
            errors.Add($"{path} cannot connect {sourceType} to {target.TypeName}");
    }

    private void validatePathAttributes(
        JsonObject data,
        ResolvedBlueprintClass resolved,
        ICollection<string> errors)
    {
        if (data["attrs"] is not JsonObject attributes)
            return;
        foreach (ResolvedBlueprintField field in resolved.Fields)
        {
            if (!attributes.TryGetPropertyValue(field.Name, out JsonNode? value))
                continue;
            LuaMetadataLiteralValidation.ValidateUnions(field.Type.Schema, value, $"attrs.{field.Name}", errors, metadataService.Enums.Read);
            string? pathRoot = getMetaReference(field.Metadata?.Meta["PathRoot"], field.Name)
                ?? getMetaReference(resolved.Meta["PathRoot"], field.Name);
            string? directory = getMetaReference(field.Metadata?.Meta["PathVars"], field.Name)
                ?? getMetaReference(resolved.Meta["PathVars"], field.Name);
            if (directory is not null)
                validatePath(value, pathRoot, directory, $"attrs.{field.Name}", errors);
        }
    }

    internal static void ValidateFieldPath(BlueprintFieldMetadata field, IReadOnlyList<LuaTypeMetadata> owners,
        JsonNode? value, string path, ICollection<string> errors)
    {
        string? hint(string key)
        {
            if (getMetaReference(field.Meta[key], field.Name) is string local)
                return local;
            foreach (LuaTypeMetadata owner in owners)
                if (getMetaReference(owner.Meta[key], field.Name) is string inherited)
                    return inherited;
            return null;
        }
        if (hint("PathVars") is string directory)
            validatePath(value, hint("PathRoot"), directory, path, errors);
        if (field.Meta["ItemMeta"] is JsonObject item && JsonScalar.String(item["PathVars"]) is string itemDirectory
            && value is JsonArray items)
            for (int index = 0; index < items.Count; index++)
                validatePath(items[index], JsonScalar.String(item["PathRoot"]), itemDirectory, $"{path}[{index}]", errors);
    }

    private static void validatePathParameters(
        string eventName,
        int nodeIndex,
        JsonArray? values,
        BlueprintGraphNodeDefinition definition,
        ICollection<string> errors)
    {
        if (values is null)
            return;
        foreach (BlueprintGraphPortDefinition port in definition.Ports)
        {
            if (port.Direction != BlueprintGraphPortDirection.Input
                || port.Kind != BlueprintGraphPortKind.Params
                || port.ParameterIndex is not int parameterIndex
                || parameterIndex < 0
                || parameterIndex >= values.Count
                || port.Meta["PathVars"] is null && port.Meta["ItemMeta"] is null)
            {
                continue;
            }
            string path = $"graph.nodeGraph[\"{eventName}\"].nodes[{nodeIndex}].params[{parameterIndex}]";
            if (getMetaReference(port.Meta["PathVars"], port.Name) is string directory)
                validatePath(values[parameterIndex], getMetaReference(port.Meta["PathRoot"], port.Name), directory, path, errors);
            if (port.Meta["ItemMeta"] is JsonObject item && JsonScalar.String(item["PathVars"]) is string itemDirectory
                && values[parameterIndex] is JsonArray items)
            {
                for (int index = 0; index < items.Count; index++)
                    validatePath(items[index], JsonScalar.String(item["PathRoot"]), itemDirectory, $"{path}[{index}]", errors);
            }
        }
    }

    private static void validatePath(
        JsonNode? value,
        string? root,
        string directory,
        string path,
        ICollection<string> errors)
    {
        if (value is JsonObject branch && branch.ContainsKey("$type") && branch.ContainsKey("$value"))
        {
            validatePath(branch["$value"], root, directory, path + ".$value", errors);
            return;
        }
        string? text = JsonScalar.String(value);
        if (string.IsNullOrEmpty(text) || root == "Project")
            return;
        if (root == "Data")
        {
            if (!GameDataPath.IsCanonical(text, directory))
                errors.Add(path + " must use a canonical path inside " + directory + "/");
            else if (directory == GameDataPath.Subtitles && !GameDataPath.TryGetSubtitleKey(text, out _))
                errors.Add(path + " must name a subtitle .json file inside " + GameDataPath.Subtitles + "/");
        }
        else if (!GameAssetPath.IsCanonical(text))
        {
            errors.Add(path + " must use a canonical /Game/Assets/ path");
        }
    }

    private static string? getMetaReference(JsonNode? value, string name)
    {
        if (value is JsonValue scalar)
        {
            if (scalar.TryGetValue(out string? text))
                return text;
            return scalar.TryGetValue(out bool enabled) && enabled ? string.Empty : null;
        }
        if (value is JsonObject map)
            return map.TryGetPropertyValue(name, out JsonNode? item) ? JsonScalar.String(item) ?? string.Empty : null;
        if (value is not JsonArray array)
            return null;
        foreach (JsonNode? item in array)
        {
            if (string.Equals(JsonScalar.String(item), name, StringComparison.Ordinal))
                return string.Empty;
            if (item is JsonArray tuple
                && tuple.Count > 0
                && string.Equals(JsonScalar.String(tuple[0]), name, StringComparison.Ordinal))
            {
                return tuple.Count > 1 ? JsonScalar.String(tuple[1]) ?? string.Empty : string.Empty;
            }
        }
        return null;
    }

    private static void validateSourcePin(
        string eventName,
        int linkIndex,
        int nodeIndex,
        string linkType,
        int leftOutPin,
        BlueprintGraphNodeDefinition definition,
        ICollection<string> errors)
    {
        BlueprintGraphPortKind kind = linkType == "Exec"
            ? BlueprintGraphPortKind.Exec
            : BlueprintGraphPortKind.Params;
        string[] outputNames = definition.Ports
            .Where(port => port.Direction == BlueprintGraphPortDirection.Output && port.Kind == kind)
            .OrderBy(port => port.PinIndex)
            .Select(port => port.Name)
            .ToArray();
        if (outputNames.Length == 0)
        {
            string outputType = linkType == "Exec" ? "execution" : "data";
            errors.Add($"graph.nodeGraph[\"{eventName}\"].links[{linkIndex}]: {linkType} link from "
                + $"node {nodeIndex} ({definition.MemberName}) has no {outputType} output pins");
            return;
        }
        if (leftOutPin >= 0 && leftOutPin < outputNames.Length)
            return;
        string outputLabel = linkType == "Exec" ? "exec" : "data";
        errors.Add($"graph.nodeGraph[\"{eventName}\"].links[{linkIndex}]: {linkType} link leftOutPin "
            + $"{leftOutPin} is invalid for {definition.MemberName} — {outputLabel} outputs are "
            + $"[{string.Join(", ", outputNames)}] (use indices 0-{outputNames.Length - 1})");
    }

    private static bool isNodeIndexValid(int index, int count)
    {
        return index >= 0 && index < count;
    }
}
