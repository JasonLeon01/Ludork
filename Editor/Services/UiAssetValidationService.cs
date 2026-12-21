using Ludork.Models;
using Ludork.Services.UiAssets;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

public sealed class UiAssetValidationService
{
    private static readonly UiValidationSchema Schema = UiValidationSchema.Current;

    private readonly ProjectDataStore gameData;
    private readonly UiControlRegistryService? controlRegistry;
    private readonly IReadOnlyList<UiControlDescriptor> capturedControls = [];
    private readonly bool capturedReady;
    private readonly string capturedStatus = string.Empty;
    private bool RegistryReady => controlRegistry?.IsReady ?? capturedReady;
    private string RegistryStatus => controlRegistry?.Runtime.StatusMessage ?? capturedStatus;
    private IReadOnlyList<UiControlDescriptor> SystemDescriptors => controlRegistry?.SystemDescriptors ?? capturedControls;

    public UiAssetValidationService(
        ProjectDataStore gameData,
        UiControlRegistryService controlRegistry)
    {
        this.gameData = gameData;
        this.controlRegistry = controlRegistry;
    }

    internal UiAssetValidationService(
        ProjectDataStore gameData,
        IReadOnlyList<UiControlDescriptor> controls,
        bool ready,
        string status)
    {
        this.gameData = gameData;
        capturedControls = controls;
        capturedReady = ready;
        capturedStatus = status;
    }

    public UiAssetValidationResult ValidateAsset(string assetKey, JsonObject? data = null)
    {
        string normalizedKey = UiAssetSchema.NormalizeAssetKey(assetKey);
        List<UiValidationIssue> issues = [];
        if (normalizedKey.Length == 0)
        {
            add(issues, "assetKey", string.Empty, "UI asset key must be relative to Data/UI");
            return new UiAssetValidationResult(assetKey, issues);
        }
        IReadOnlyDictionary<string, UiAssetSnapshot> assets = gameData.UiAssets.UiAssetsData;
        if (data is null)
            data = assets.TryGetValue(normalizedKey, out UiAssetSnapshot? snapshot) ? snapshot.ToJson() : null;
        if (data is null)
        {
            add(issues, "missingAsset", string.Empty, $"UI asset \"{normalizedKey}\" was not found");
            return new UiAssetValidationResult(normalizedKey, issues);
        }
        ValidationInputs inputs = captureValidationInputs();
        if (!RegistryReady)
            add(issues, "registryUnavailable", string.Empty, RegistryStatus);
        UiAssetDependencyGraph dependencies = new UiAssetDependencyGraph(assets, normalizedKey, data);
        validateAssetStructure(normalizedKey, data, inputs, issues, !RegistryReady, dependencies);
        foreach (UiAssetDependencyGraph.CycleIssue cycle in dependencies.FindCycles(normalizedKey))
        {
            string path = string.Equals(cycle.AssetKey, normalizedKey, StringComparison.Ordinal)
                ? cycle.Path
                : cycle.AssetKey + ":" + cycle.Path;
            add(issues, "assetCycle", path, cycle.Message);
        }
        return new UiAssetValidationResult(normalizedKey, issues);
    }

    internal async Task<UiAssetValidationResult> ValidateAssetAsync(string assetKey,
        IProgress<EditorOperationProgress>? progress = null, CancellationToken cancellationToken = default)
    {
        UiControlDescriptor[] controls = SystemDescriptors.ToArray();
        bool ready = RegistryReady;
        string status = RegistryStatus;
        PreviewRuntimeSnapshot? runtime = controlRegistry?.Runtime.Current;
        UiAssetValidationResult result = await ProjectSnapshotReader.ReadAsync(gameData,
            captured => new UiAssetValidationService(captured, controls, ready, status).ValidateAsset(assetKey),
            progress, cancellationToken);
        if (ready != RegistryReady || status != RegistryStatus
            || runtime?.BuildId != controlRegistry?.Runtime.Current?.BuildId
            || runtime?.RegistryHash != controlRegistry?.Runtime.Current?.RegistryHash
            || runtime?.HostPath != controlRegistry?.Runtime.Current?.HostPath)
            throw new InvalidOperationException(LocaleService.Get("EDIT_OPERATION_INPUTS_CHANGED"));
        return result;
    }

    public IReadOnlyList<UiAssetValidationResult> ValidateAll(bool structuralOnly = false)
    {
        ValidationInputs inputs = captureValidationInputs();
        bool ready = RegistryReady;
        string status = RegistryStatus;
        IReadOnlyDictionary<string, UiAssetSnapshot> assets = gameData.UiAssets.UiAssetsData;
        UiAssetDependencyGraph dependencies = new UiAssetDependencyGraph(assets);
        KeyValuePair<string, UiAssetSnapshot>[] orderedAssets = assets
            .OrderBy(item => item.Key, StringComparer.Ordinal).ToArray();
        KeyValuePair<string, List<UiValidationIssue>>[] results = EditorValidationBatch.Run(orderedAssets, pair =>
        {
            List<UiValidationIssue> issues = [];
            string logicalKey = UiAssetSchema.NormalizeAssetKey(pair.Key);
            if (logicalKey.Length == 0)
            {
                add(
                    issues,
                    "assetKey",
                    string.Empty,
                    "UI assets must be stored under Data/UI");
            }
            if (!structuralOnly && !ready)
                add(issues, "registryUnavailable", string.Empty, status);
            validateAssetStructure(logicalKey, pair.Value.ToJson(), inputs, issues, structuralOnly || !ready, dependencies);
            return new KeyValuePair<string, List<UiValidationIssue>>(logicalKey.Length == 0 ? pair.Key : logicalKey, issues);
        });
        Dictionary<string, List<UiValidationIssue>> issuesByKey = new(StringComparer.Ordinal);
        foreach (KeyValuePair<string, List<UiValidationIssue>> result in results)
            issuesByKey[result.Key] = result.Value;
        foreach (UiAssetDependencyGraph.CycleIssue cycle in dependencies.FindCycles())
            add(issuesByKey[cycle.AssetKey], "assetCycle", cycle.Path, cycle.Message);
        foreach (string invalidPath in gameData.InvalidLoadPaths
                     .Where(isUiPath)
                     .OrderBy(path => path, StringComparer.Ordinal))
        {
            string key = "Invalid/" + invalidPath.Replace('\\', '/');
            issuesByKey[key] =
            [
                new UiValidationIssue(
                    "invalidJson",
                    string.Empty,
                    $"UI data file could not be loaded: {invalidPath}"),
            ];
        }
        return issuesByKey
            .OrderBy(pair => pair.Key, StringComparer.Ordinal)
            .Select(pair => new UiAssetValidationResult(pair.Key, pair.Value))
            .ToArray();
    }

    private ValidationInputs captureValidationInputs()
    {
        IReadOnlyDictionary<string, UiControlDescriptor> controls = SystemDescriptors
            .GroupBy(descriptor => descriptor.ControlId, StringComparer.Ordinal)
            .ToDictionary(group => group.Key, group => group.First(), StringComparer.Ordinal);
        return new ValidationInputs(controls, gameData.AssetPaths,
            gameData.Assets.MaterialsData,
            gameData.Assets.TextConfigsData.ToDictionary(pair => pair.Key, pair => pair.Value.Type, StringComparer.Ordinal),
            gameData.Assets.ParticlesData.Keys.ToHashSet(StringComparer.Ordinal),
            gameData.Assets.CurvesData.ToDictionary(pair => pair.Key, pair => pair.Value.Type, StringComparer.Ordinal));
    }

    private static void validateAssetStructure(
        string assetKey,
        JsonObject data,
        ValidationInputs inputs,
        ICollection<UiValidationIssue> issues,
        bool structuralOnly,
        UiAssetDependencyGraph dependencies)
    {
        rejectUnknownFields(data, Schema.Fields["asset"], string.Empty, issues);
        if (getString(data["type"]) != UiAssetSchema.UiAssetType)
            add(issues, "assetType", "type", "UI asset type must be uiAsset");
        validateRecord(data["designSize"], "designSize", "designSize", issues);
        validateRecord(data["palette"], "palette", "palette", issues);
        if (data["root"] is not JsonObject root)
        {
            add(issues, "root", "root", "UI asset root must be an object");
            return;
        }
        HashSet<string> names = new HashSet<string>(StringComparer.Ordinal);
        validateNode(assetKey, root, "root", true, null, inputs, names, issues, structuralOnly, dependencies);
        HashSet<string> animationTargets = UiAssetSchema.EnumerateNodes(data, false)
            .Select(node => getString(node["name"]) ?? string.Empty)
            .ToHashSet(StringComparer.Ordinal);
        validateAnimations(data["animations"], animationTargets, issues);
    }

    private static void validateNode(
        string assetKey,
        JsonObject node,
        string path,
        bool root,
        UiControlDescriptor? parent,
        ValidationInputs inputs,
        ISet<string> names,
        ICollection<UiValidationIssue> issues,
        bool structuralOnly,
        UiAssetDependencyGraph dependencies)
    {
        rejectUnknownFields(node, Schema.Fields["node"], path, issues);
        string? name = getString(node["name"]);
        if (string.IsNullOrWhiteSpace(name))
        {
            add(issues, "nodeName", path + ".name", "Node name must be a non-empty string");
        }
        else if (!names.Add(name))
        {
            add(issues, "duplicateNodeName", path + ".name", $"Duplicate node name \"{name}\"");
        }

        if (root)
        {
            if (node.ContainsKey("slot"))
                add(issues, "rootSlot", path + ".slot", "Root node must not declare a slot");
        }
        else
        {
            if (structuralOnly && node["slot"] is JsonObject slot)
            {
                if (slot.Count != 0)
                    validateRecord(slot, "canvasSlot", path + ".slot", issues);
            }
            else
            {
                validateSlot(node["slot"], parent, path + ".slot", issues);
            }
        }

        JsonObject? properties = node["properties"] as JsonObject;
        if (properties is null)
        {
            add(issues, "properties", path + ".properties", "Node properties must be an object");
            properties = [];
        }
        JsonObject? editor = node["editor"] as JsonObject;
        if (node.ContainsKey("editor") && editor is null)
            add(issues, "editor", path + ".editor", "Node editor data must be an object");
        editor ??= [];
        JsonArray? children = node["children"] as JsonArray;
        if (children is null)
        {
            add(issues, "children", path + ".children", "Node children must be an array");
            children = [];
        }

        string? controlId = getString(node["controlId"]);
        if (string.IsNullOrWhiteSpace(controlId))
        {
            add(issues, "controlId", path + ".controlId", "Node controlId must be a non-empty string");
            return;
        }
        if (!controlId.StartsWith(UiAssetSchema.ProjectControlPrefix, StringComparison.Ordinal)
            && !UiControlRegistryService.IsCanonicalControlId(controlId))
        {
            add(issues, "controlId", path + ".controlId", "Node controlId must be a canonical native class path");
            return;
        }
        UiControlDescriptor? descriptor = null;
        if (controlId.StartsWith(UiAssetSchema.ProjectControlPrefix, StringComparison.Ordinal))
        {
            if (!UiAssetSchema.TryGetProjectAssetKey(controlId, out string targetKey))
            {
                add(issues, "assetKey", path + ".controlId", $"Invalid nested UI asset key \"{controlId}\"");
                return;
            }
            if (!dependencies.TryGetAsset(targetKey, out JsonObject? targetAsset) || targetAsset is null)
            {
                add(issues, "missingAsset", path + ".controlId", $"Missing nested UI asset: {assetKey} -> {targetKey}");
                return;
            }
            if (targetAsset["palette"] is not JsonObject targetPalette
                || targetPalette["exposed"] is not JsonValue exposedValue
                || !exposedValue.TryGetValue<bool>(out bool exposed)
                || !exposed)
            {
                add(issues, "assetNotExposed", path + ".controlId", $"Nested UI asset is not exposed: {assetKey} -> {targetKey}");
                return;
            }
            descriptor = new UiControlDescriptor(
                controlId,
                "project",
                targetKey,
                "Project",
                null,
                "none",
                null,
                []);
        }
        else
        {
            inputs.Controls.TryGetValue(controlId, out descriptor);
        }
        if (structuralOnly && descriptor?.Source != "project")
        {
            descriptor = null;
        }
        else if (descriptor is null)
        {
            add(issues, "unknownControl", path + ".controlId", $"Unknown UI control \"{controlId}\"");
            return;
        }

        bool projectControl = descriptor?.Source == "project";
        if (projectControl)
        {
            if (properties.Count != 0)
                add(issues, "nestedProperties", path + ".properties", "Nested UI assets cannot override properties");
            if (editor.Count != 0)
                add(issues, "nestedEditor", path + ".editor", "Nested UI assets cannot override editor data");
            if (children.Count != 0)
                add(issues, "nestedChildren", path + ".children", "Nested UI assets cannot override children");
        }
        else if (descriptor is not null)
        {
            validateProperties(properties, descriptor, path + ".properties", issues, inputs);
            validateEditor(editor, descriptor, path + ".editor", issues);
        }
        else
        {
            rejectUnknownFields(editor, Schema.Fields["editor"], path + ".editor", issues);
            if (editor.ContainsKey("previewText"))
                validatePropertyType(editor["previewText"], "string", path + ".editor.previewText", issues);
        }

        if (descriptor?.ChildPolicy == "none" && children.Count != 0)
            add(issues, "childPolicy", path + ".children", $"{controlId} cannot contain child nodes");
        if ((descriptor?.ChildPolicy == "single" || controlId == "Engine.WrapBox") && children.Count > 1)
            add(issues, "childPolicy", path + ".children", $"{controlId} can contain only one child node");
        if (descriptor is not null && descriptor.ChildPolicy is not ("none" or "single" or "multiple"))
            add(issues, "childPolicy", path + ".controlId", $"{controlId} declares an invalid child policy");

        for (int index = 0; index < children.Count; index++)
        {
            if (children[index] is not JsonObject child)
            {
                add(issues, "child", $"{path}.children[{index}]", "Child node must be an object");
                continue;
            }
            validateNode(
                assetKey,
                child,
                $"{path}.children[{index}]",
                false,
                descriptor,
                inputs,
                names,
                issues,
                structuralOnly,
                dependencies);
        }
    }

    private static void validateProperties(
        JsonObject properties,
        UiControlDescriptor descriptor,
        string path,
        ICollection<UiValidationIssue> issues,
        ValidationInputs inputs)
    {
        IReadOnlyDictionary<string, UiControlPropertyDescriptor> propertyLookup = descriptor.Properties
            .Where(property => !property.EditorOnly)
            .ToDictionary(property => property.Id, StringComparer.Ordinal);
        foreach (KeyValuePair<string, JsonNode?> pair in properties)
        {
            if (!propertyLookup.TryGetValue(pair.Key, out UiControlPropertyDescriptor? property))
            {
                add(issues, "unknownProperty", path + "." + pair.Key, $"Unknown property for {descriptor.ControlId}");
                continue;
            }
            string propertyPath = path + "." + pair.Key;
            if (!isPropertyValueValid(pair.Value, property.Type, property.Limits))
                add(issues, "propertyType", propertyPath, $"Value must match declared type {property.Type}");
            else if (pair.Value is not null && property.Limits?.TryGetValue("value", out double[]? range) == true
                     && !withinRange(pair.Value, range))
                add(issues, "propertyRange", propertyPath, $"Value must be between {range[0]:g} and {range[1]:g}");
            if (pair.Value is JsonArray array
                && Schema.MinItems.TryGetValue(descriptor.ControlId + "." + pair.Key, out int minimum)
                && array.Count < minimum)
            {
                add(issues, "propertyRange", propertyPath, $"Array requires at least {minimum} items");
            }
            validatePropertyReference(
                descriptor.ControlId,
                pair.Key,
                pair.Value,
                path + "." + pair.Key,
                issues,
                inputs);
        }
        foreach (UiControlPropertyDescriptor property in propertyLookup.Values)
        {
            if (property.Required && !properties.ContainsKey(property.Id))
                add(issues, "requiredProperty", path + "." + property.Id, "Required property is missing");
        }
        foreach ((string required, string condition) in Schema.RequiredIf)
        {
            if (JsonScalar.Bool(properties[condition]) && string.IsNullOrEmpty(getString(properties[required])))
                add(issues, "requiredProperty", path + "." + required, $"{required} is required when {condition} is true");
        }
        if (!propertyLookup.ContainsKey("material"))
            return;
        string? reference = getString(properties["material"]);
        JsonObject? overrides = descriptor.ControlId == "Engine.CharacterView"
            ? properties["materialParameters"] as JsonObject : null;
        if (string.IsNullOrEmpty(reference))
        {
            if (overrides is { Count: > 0 })
                add(issues, "materialParameter", path + ".materialParameters", "An existing material is required");
            return;
        }
        if (!GameDataPath.TryGetMaterialKey(reference, out string key)
            || !inputs.Materials.TryGetValue(key, out MaterialSnapshot? material))
        {
            add(issues, "material", path + ".material", "Material must reference an existing Data/Materials/*.json file");
            return;
        }
        MaterialAssetSchema.ValidateUiParameters(key, material.ToJson()["parameters"] as JsonArray, overrides, path,
            texture => inputs.AssetPaths.TryResolveAsset(texture, out _),
            (field, message) => add(issues, "materialParameter", field, message));
    }

    private static void validateEditor(
        JsonObject editor,
        UiControlDescriptor descriptor,
        string path,
        ICollection<UiValidationIssue> issues)
    {
        rejectUnknownFields(editor, Schema.Fields["editor"], path, issues);
        if (!editor.TryGetPropertyValue("previewText", out JsonNode? previewText))
            return;
        UiControlPropertyDescriptor? previewProperty = descriptor.Properties
            .FirstOrDefault(property =>
                property.EditorOnly
                && property.Id == "previewText");
        if (previewProperty is null)
        {
            add(issues, "previewTextControl", path + ".previewText", "Preview Text is only valid on text controls");
            return;
        }
        validatePropertyType(
            previewText,
            previewProperty.Type,
            path + ".previewText",
            issues);
    }

    private static void validateSlot(
        JsonNode? slotNode,
        UiControlDescriptor? parent,
        string path,
        ICollection<UiValidationIssue> issues)
    {
        if (slotNode is not JsonObject slot)
        {
            add(issues, "slot", path, "Non-root nodes must declare a slot object");
            return;
        }
        if (parent?.SlotType == "canvas")
        {
            validateRecord(slot, "canvasSlot", path, issues);
            return;
        }
        if (parent?.SlotType == "list")
        {
            if (slot.Count != 0)
                add(issues, "listSlot", path, "List slots do not declare per-child properties");
            return;
        }
        add(issues, "slotType", path, "Parent control does not provide a valid slot type");
    }

    private static void validateRecord(
        JsonNode? value,
        string kind,
        string path,
        ICollection<UiValidationIssue> issues)
    {
        if (value is not JsonObject record)
        {
            add(issues, kind, path, $"{path} must be an object");
            return;
        }
        Dictionary<string, string> fields = Schema.Objects[kind];
        rejectUnknownFields(record, fields.Keys, path, issues);
        foreach ((string field, string rule) in fields)
        {
            JsonNode? item = record[field];
            string source = path + "." + field;
            if (Schema.Objects.ContainsKey(rule))
            {
                validateRecord(item, rule, source, issues);
                continue;
            }
            bool valid = rule switch
            {
                "nonempty" => !string.IsNullOrWhiteSpace(getString(item)),
                "dimension" => tryGetFloatNumber(item, out double number) && number is > 0 and <= int.MaxValue,
                "unitPair" => isPropertyValueValid(item, "sf.Vector2f") && withinRange(item, UnitRange),
                _ => isPropertyValueValid(item, rule),
            };
            if (!valid)
                add(issues, kind, source, rule switch
                {
                    "dimension" => $"Value must be positive and not exceed {int.MaxValue}",
                    "unitPair" => "Both components must stay within 0..1",
                    "nonempty" => "Value must be a non-empty string",
                    _ => $"Value must match declared type {rule}",
                });
        }
        if (kind == "anchor" && record["min"] is JsonArray { Count: 2 } min && record["max"] is JsonArray { Count: 2 } max
            && (getNumber(min[0]) > getNumber(max[0]) || getNumber(min[1]) > getNumber(max[1])))
            add(issues, "anchorOrder", path, "Anchor minimum must not exceed maximum");
    }

    private static readonly double[] UnitRange = [0, 1];

    private static bool withinRange(JsonNode? value, double[] bounds)
    {
        bool check(JsonNode? item) => tryGetFiniteNumber(item, out double number)
            && number >= bounds[0] && number <= bounds[1];
        return value is JsonArray array ? array.All(check) : check(value);
    }

    private static void validatePropertyType(
        JsonNode? value,
        string type,
        string path,
        ICollection<UiValidationIssue> issues)
    {
        if (!isPropertyValueValid(value, type))
            add(issues, "propertyType", path, $"Value must match declared type {type}");
    }

    private static bool isPropertyValueValid(JsonNode? value, string type,
        IReadOnlyDictionary<string, double[]>? limits = null)
    {
        if (!Schema.Types.TryGetValue(type, out UiValidationSchema.ValueRule? rule))
            return false;
        if (rule.Nullable && value is null)
            return true;
        return rule.Kind switch
        {
            "enum" => getString(value) is string name && rule.Values!.Contains(name, StringComparer.Ordinal),
            "surface" => value is JsonObject surface && surface.All(pair =>
                (limits ?? Schema.Surface).TryGetValue(pair.Key, out double[]? bounds)
                && tryGetFloatNumber(pair.Value, out _) && withinRange(pair.Value, bounds)),
            "array" => value is JsonArray array && (rule.Length is null || rule.Length == array.Count)
                && array.All(item => validScalar(item, rule.Element!)),
            "dictionary" => value is JsonObject && validJson(value),
            _ => validScalar(value, rule.Kind),
        };
    }

    private static bool validScalar(JsonNode? value, string kind) => kind switch
    {
        "bool" => tryGetBoolean(value, out _),
        "string" => getString(value) is not null,
        "float" => tryGetFloatNumber(value, out _),
        "int" => tryGetInteger(value, out long number) && number is >= int.MinValue and <= int.MaxValue,
        "uint" => tryGetInteger(value, out long number) && number is >= 0 and <= uint.MaxValue,
        "byte" => tryGetInteger(value, out long number) && number is >= 0 and <= byte.MaxValue,
        _ => false,
    };

    private static bool validJson(JsonNode? value) => value switch
    {
        null => true,
        JsonObject obj => obj.All(entry => validJson(entry.Value)),
        JsonArray array => array.All(validJson),
        _ => getString(value) is not null || tryGetBoolean(value, out _) || tryGetFiniteNumber(value, out _),
    };

    private static void validatePropertyReference(
        string controlId,
        string propertyId,
        JsonNode? value,
        string path,
        ICollection<UiValidationIssue> issues,
        ValidationInputs inputs)
    {
        string? text = getString(value);
        if (text is null || text.Length == 0)
            return;
        if (!Schema.References.TryGetValue(propertyId, out string? section) || section == "material")
            return;
        if (text != text.Trim() || text.Contains('\\'))
        {
            add(issues, "resourcePath", path, "UI resources must use a canonical project-relative path");
            return;
        }
        if (section is "asset" or "shader")
        {
            if (!GameAssetPath.TryGetRelativePath(text, out string relative)
                || section == "shader" && !relative.StartsWith("Shaders/", StringComparison.Ordinal))
            {
                string root = section == "shader" ? GameAssetPath.Root + "/Shaders/" : GameAssetPath.Root + "/";
                add(issues, "assetPath", path, $"UI asset resources must use a canonical {root} path");
                return;
            }
            if (!inputs.AssetPaths.TryResolveAsset(text, out _))
            {
                add(issues, "missingResource", path, $"Resource \"{text}\" was not found");
            }
            return;
        }
        if (section == "TextConfigs")
        {
            if (!tryGetCanonicalDataKey(text, "TextConfigs", out string key))
                add(issues, "textConfigKey", path, "Text config must use a canonical TextConfigs key without an extension");
            else if (!inputs.TextConfigTypes.TryGetValue(key, out string? textConfigType))
                add(issues, "missingTextConfig", path, $"Text config \"{text}\" was not found");
            else
                validateTextConfigType(controlId, textConfigType, path, issues, inputs.Controls);
            return;
        }
        if (section == "Particles")
        {
            if (!tryGetCanonicalDataKey(text, "Particles", out string key))
                add(issues, "particleKey", path, "Particle must use a canonical Particles key without an extension");
            else if (!inputs.Particles.Contains(key))
                add(issues, "missingParticle", path, $"Particle \"{text}\" was not found");
            return;
        }
        if (section == "Curves")
        {
            if (!tryGetCanonicalDataKey(text, "Curves", out string key))
                add(issues, "curveKey", path, "Curve must use a canonical Curves key without an extension");
            else if (!inputs.CurveTypes.TryGetValue(key, out string? curveType))
                add(issues, "missingCurve", path, $"Curve \"{text}\" was not found");
            else if (curveType != Schema.CurveTypes[propertyId])
                add(issues, "curveType", path, $"{propertyId} must reference a {Schema.CurveTypes[propertyId]}");
        }
    }

    private static void validateTextConfigType(
        string controlId,
        string textConfigType,
        string path,
        ICollection<UiValidationIssue> issues,
        IReadOnlyDictionary<string, UiControlDescriptor> controls)
    {
        string? expectedType = controls.GetValueOrDefault(controlId)?.TextKind switch
        {
            "plain" => "plainTextConfig",
            "rich" => "richTextConfig",
            _ => null,
        };
        if (expectedType is not null
            && textConfigType != expectedType)
        {
            add(issues, "textConfigType", path, $"Text config must have type {expectedType}");
        }
    }

    private static void validateAnimations(
        JsonNode? value,
        ISet<string> nodeNames,
        ICollection<UiValidationIssue> issues)
    {
        if (value is null)
            return;
        if (value is not JsonArray animations)
        {
            add(issues, "animations", "animations", "animations must be an array");
            return;
        }
        HashSet<(string Target, string Name)> bindings = [];
        for (int index = 0; index < animations.Count; index++)
        {
            string path = $"animations[{index}]";
            if (animations[index] is not JsonObject animation)
            {
                add(issues, "animation", path, "Animation must be an object");
                continue;
            }
            rejectUnknownFields(animation, Schema.Fields["animation"], path, issues);
            string? name = getString(animation["name"]);
            if (string.IsNullOrWhiteSpace(name))
                add(issues, "animationName", path + ".name", "Animation name must be non-empty");

            string targetKey = string.Empty;
            if (!animation.ContainsKey("target"))
            {
                add(issues, "animationTarget", path + ".target", "Animation target is required");
            }
            else if (animation["target"] is not null)
            {
                string? target = getString(animation["target"]);
                if (string.IsNullOrWhiteSpace(target) || !nodeNames.Contains(target))
                    add(issues, "animationTarget", path + ".target", "Animation target must name a local UI node or be null");
                else
                    targetKey = target;
            }
            if (!string.IsNullOrWhiteSpace(name)
                && !bindings.Add((targetKey, name)))
            {
                add(issues, "duplicateAnimation", path + ".name", "Animation name must be unique for its target");
            }

            bool validDuration = tryGetFloatNumber(animation["duration"], out double duration)
                && duration > 0.0;
            if (!validDuration)
                add(issues, "animationDuration", path + ".duration", "Animation duration must be positive");
            if (animation.ContainsKey("pivot"))
            {
                if (!isPropertyValueValid(animation["pivot"], "sf.Vector2f") || !withinRange(animation["pivot"], UnitRange))
                    add(issues, "animationPivot", path + ".pivot", "Animation pivot components must stay within 0..1");
            }
            if (animation["tracks"] is not JsonObject tracks)
            {
                add(issues, "animationTracks", path + ".tracks", "Animation tracks must be an object");
                continue;
            }
            rejectUnknownFields(tracks, Schema.Fields["animationTrack"], path + ".tracks", issues);
            foreach (KeyValuePair<string, JsonNode?> pair in tracks)
            {
                if (!Schema.Tracks.TryGetValue(pair.Key, out string? trackType))
                    continue;
                validateAnimationTrack(
                    pair.Value,
                    path + ".tracks." + pair.Key,
                    trackType,
                    pair.Key,
                    validDuration ? duration : 0.0,
                    issues);
            }
        }
    }

    private static void validateAnimationTrack(
        JsonNode? value,
        string path,
        string trackType,
        string track,
        double duration,
        ICollection<UiValidationIssue> issues)
    {
        if (value is not JsonArray keys || keys.Count == 0)
        {
            add(issues, "animationTrack", path, "Animation track must contain at least one key");
            return;
        }
        double previous = -1.0;
        for (int index = 0; index < keys.Count; index++)
        {
            string keyPath = $"{path}[{index}]";
            if (keys[index] is not JsonObject key)
            {
                add(issues, "animationKey", keyPath, "Animation key must be an object");
                continue;
            }
            rejectUnknownFields(key, Schema.Fields["animationKey"], keyPath, issues);
            if (!tryGetFloatNumber(key["time"], out double time)
                || time < 0.0
                || time > duration
                || time <= previous)
            {
                add(issues, "animationKeyTime", keyPath + ".time", "Animation key time must be strictly ordered within duration");
            }
            else
            {
                previous = time;
            }
            if (!isPropertyValueValid(key["value"], trackType))
                add(issues, "animationValue", keyPath + ".value", $"Animation key must match {trackType}");
            else if (Schema.Ranges.TryGetValue(track, out double[]? bounds) && !withinRange(key["value"], bounds))
                add(issues, "animationRange", keyPath + ".value", $"Animation key must be between {bounds[0]} and {bounds[1]}");
        }
    }

    private static bool tryGetCanonicalDataKey(
        string value,
        string section,
        out string key)
    {
        key = string.Empty;
        if (value.Length == 0
            || value.StartsWith("/", StringComparison.Ordinal)
            || value.EndsWith("/", StringComparison.Ordinal)
            || value.Contains("//", StringComparison.Ordinal)
            || value.Contains(':') || value.Contains('\0')
            || value.StartsWith(section + "/", StringComparison.Ordinal)
            || value.StartsWith("Data." + section + ".", StringComparison.Ordinal)
            || Path.GetExtension(value).Length != 0)
        {
            return false;
        }
        string[] parts = value.Split('/');
        if (parts.Any(part => part.Length == 0 || part is "." or ".."))
            return false;
        key = value;
        return true;
    }

    private static void rejectUnknownFields(
        JsonObject value,
        ICollection<string> allowed,
        string path,
        ICollection<UiValidationIssue> issues)
    {
        foreach (string key in value.Select(pair => pair.Key).Where(key => !allowed.Contains(key)))
        {
            string fieldPath = path.Length == 0 ? key : path + "." + key;
            add(issues, "unknownField", fieldPath, "Field is not part of the declarative UI schema");
        }
    }

    private static bool tryGetBoolean(JsonNode? value, out bool result)
    {
        result = false;
        return value is JsonValue scalar && scalar.TryGetValue(out result);
    }

    private static bool tryGetInteger(JsonNode? value, out long result)
    {
        result = 0;
        if (value is not JsonValue scalar)
            return false;
        if (scalar.TryGetValue(out int integer))
        {
            result = integer;
            return true;
        }
        if (scalar.TryGetValue(out long longInteger))
        {
            result = longInteger;
            return true;
        }
        if (scalar.TryGetValue(out uint unsignedInteger))
        {
            result = unsignedInteger;
            return true;
        }
        if (scalar.TryGetValue(out ulong unsignedLong) && unsignedLong <= long.MaxValue)
        {
            result = (long)unsignedLong;
            return true;
        }
        if (scalar.TryGetValue(out short shortInteger))
        {
            result = shortInteger;
            return true;
        }
        if (scalar.TryGetValue(out ushort unsignedShort))
        {
            result = unsignedShort;
            return true;
        }
        if (scalar.TryGetValue(out byte byteInteger))
        {
            result = byteInteger;
            return true;
        }
        if (scalar.TryGetValue(out sbyte signedByte))
        {
            result = signedByte;
            return true;
        }
        return false;
    }

    private static bool tryGetFloatNumber(JsonNode? value, out double result)
    {
        return tryGetFiniteNumber(value, out result)
            && result >= -float.MaxValue
            && result <= float.MaxValue;
    }

    private static double getNumber(JsonNode? value)
    {
        tryGetFiniteNumber(value, out double result);
        return result;
    }

    private static string? getString(JsonNode? value)
    {
        return JsonScalar.String(value);
    }

    private static bool isUiPath(string path)
    {
        string normalized = path.Replace('\\', '/');
        return normalized.StartsWith("Data/UI/", StringComparison.OrdinalIgnoreCase);
    }

    private static void add(
        ICollection<UiValidationIssue> issues,
        string code,
        string path,
        string message)
    {
        issues.Add(new UiValidationIssue(code, path, message));
    }
    private static bool tryGetFiniteNumber(JsonNode? value, out double result) => JsonScalar.TryGetFiniteNumber(value, out result);

    private sealed record ValidationInputs(
        IReadOnlyDictionary<string, UiControlDescriptor> Controls,
        ProjectAssetPaths AssetPaths,
        IReadOnlyDictionary<string, MaterialSnapshot> Materials,
        IReadOnlyDictionary<string, string> TextConfigTypes,
        IReadOnlySet<string> Particles,
        IReadOnlyDictionary<string, string> CurveTypes);
}
