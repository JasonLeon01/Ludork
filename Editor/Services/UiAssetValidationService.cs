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
    private static readonly HashSet<string> AssetFields = new HashSet<string>(
        ["type", "designSize", "palette", "root", "animations"],
        StringComparer.Ordinal);
    private static readonly HashSet<string> DesignSizeFields = new HashSet<string>(
        ["width", "height"],
        StringComparer.Ordinal);
    private static readonly HashSet<string> PaletteFields = new HashSet<string>(
        ["exposed", "displayName", "category"],
        StringComparer.Ordinal);
    private static readonly HashSet<string> NodeFields = new HashSet<string>(
        ["name", "controlId", "properties", "slot", "editor", "children"],
        StringComparer.Ordinal);
    private static readonly HashSet<string> CanvasSlotFields = new HashSet<string>(
        ["anchors", "offsets", "alignment", "autoSize", "zOrder"],
        StringComparer.Ordinal);
    private static readonly HashSet<string> AnchorFields = new HashSet<string>(
        ["min", "max"],
        StringComparer.Ordinal);
    private static readonly HashSet<string> OffsetFields = new HashSet<string>(
        ["left", "top", "right", "bottom"],
        StringComparer.Ordinal);
    private static readonly HashSet<string> EditorFields = new HashSet<string>(
        ["previewText"],
        StringComparer.Ordinal);
    private static readonly HashSet<string> AnimationFields = new HashSet<string>(
        ["name", "target", "duration", "pivot", "tracks"],
        StringComparer.Ordinal);
    private static readonly HashSet<string> AnimationTrackFields = new HashSet<string>(
        ["translation", "rotation", "scale", "colour"],
        StringComparer.Ordinal);
    private static readonly HashSet<string> AnimationKeyFields = new HashSet<string>(
        ["time", "value"],
        StringComparer.Ordinal);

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
            gameData.Assets.MaterialsData.Keys.ToHashSet(StringComparer.Ordinal),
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
        rejectUnknownFields(data, AssetFields, string.Empty, issues);
        if (getString(data["type"]) != UiAssetSchema.UiAssetType)
            add(issues, "assetType", "type", "UI asset type must be uiAsset");
        validateDesignSize(data["designSize"], issues);
        validatePalette(data["palette"], issues);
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
        rejectUnknownFields(node, NodeFields, path, issues);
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
                    validateCanvasSlot(slot, path + ".slot", issues);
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
            rejectUnknownFields(editor, EditorFields, path + ".editor", issues);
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
            validatePropertyType(pair.Value, property.Type, path + "." + pair.Key, issues);
            validatePropertySemantics(
                descriptor.ControlId,
                pair.Key,
                pair.Value,
                path + "." + pair.Key,
                issues);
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
        if (tryGetBoolean(properties["gradientEnabled"], out bool gradientEnabled)
            && gradientEnabled
            && string.IsNullOrEmpty(getString(properties["gradientCurve"])))
        {
            add(
                issues,
                "requiredProperty",
                path + ".gradientCurve",
                "Gradient Curve is required when Gradient Enabled is true");
        }
    }

    private static void validateEditor(
        JsonObject editor,
        UiControlDescriptor descriptor,
        string path,
        ICollection<UiValidationIssue> issues)
    {
        rejectUnknownFields(editor, EditorFields, path, issues);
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
            validateCanvasSlot(slot, path, issues);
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

    private static void validateCanvasSlot(
        JsonObject slot,
        string path,
        ICollection<UiValidationIssue> issues)
    {
        rejectUnknownFields(slot, CanvasSlotFields, path, issues);
        if (slot["anchors"] is not JsonObject anchors)
        {
            add(issues, "anchors", path + ".anchors", "Canvas slot anchors must be an object");
        }
        else
        {
            rejectUnknownFields(anchors, AnchorFields, path + ".anchors", issues);
            double[]? minimum = validatePair(anchors["min"], path + ".anchors.min", false, issues);
            double[]? maximum = validatePair(anchors["max"], path + ".anchors.max", false, issues);
            if (minimum is not null && maximum is not null)
            {
                for (int index = 0; index < 2; index++)
                {
                    if (minimum[index] < 0.0 || maximum[index] > 1.0)
                    {
                        add(issues, "anchorRange", path + ".anchors", "Anchors must stay within 0..1");
                        break;
                    }
                    if (minimum[index] > maximum[index])
                    {
                        add(issues, "anchorOrder", path + ".anchors", "Anchor minimum must not exceed maximum");
                        break;
                    }
                }
            }
        }
        if (slot["offsets"] is not JsonObject offsets)
        {
            add(issues, "offsets", path + ".offsets", "Canvas slot offsets must be an object");
        }
        else
        {
            rejectUnknownFields(offsets, OffsetFields, path + ".offsets", issues);
            foreach (string key in OffsetFields)
            {
                if (!tryGetFloatNumber(offsets[key], out double _))
                    add(issues, "offset", path + ".offsets." + key, "Offset must be a finite number");
            }
        }
        double[]? alignment = validatePair(slot["alignment"], path + ".alignment", false, issues);
        if (alignment is not null
            && alignment.Any(component => component < 0.0 || component > 1.0))
        {
            add(issues, "alignmentRange", path + ".alignment", "Alignment must stay within 0..1");
        }
        if (!tryGetBoolean(slot["autoSize"], out bool _))
            add(issues, "autoSize", path + ".autoSize", "autoSize must be a boolean");
        if (!tryGetInteger(slot["zOrder"], out long zOrder)
            || zOrder < int.MinValue
            || zOrder > int.MaxValue)
        {
            add(issues, "zOrder", path + ".zOrder", "zOrder must be a signed 32-bit integer");
        }
    }

    private static void validatePropertyType(
        JsonNode? value,
        string type,
        string path,
        ICollection<UiValidationIssue> issues)
    {
        if (!IsPropertyValueValid(value, type))
            add(issues, "propertyType", path, $"Value must match declared type {type}");
    }

    internal static bool IsPropertyValueValid(JsonNode? value, string type)
    {
        return type switch
        {
            "bool" => tryGetBoolean(value, out bool _),
            "int" => tryGetInteger(value, out long integer)
                && integer >= int.MinValue
                && integer <= int.MaxValue,
            "float" => tryGetFloatNumber(value, out double _),
            "string" => getString(value) is not null,
            "sf.Text.LineAlignment" => getString(value) is "default" or "left" or "center" or "right",
            "Engine.TextGradientDirection" => getString(value) is "vertical" or "horizontal",
            "Engine.ImageDrawAs" => getString(value) is "Image" or "Tile",
            "Engine.SurfaceProperties" => value is JsonObject surface
                && surface.All(pair => SurfacePropertyFields.IsValidValue(pair.Key, pair.Value)),
            "string[]" => value is JsonArray strings
                && strings.All(item => getString(item) is not null),
            "sf.Vector2f" => validatePair(value, string.Empty, false, null) is not null,
            "sf.Vector2u" => validatePair(value, string.Empty, true, null) is not null,
            "sf.IntRect" => value is null || validateIntegerArray(value, 4, false),
            "sf.Color" => validateIntegerArray(value, 4, true),
            "Dict[string, any]" => value is JsonObject materialValues && materialValues.All(pair => isMaterialValue(pair.Value)),
            _ => false,
        };
    }

    private static bool isMaterialValue(JsonNode? value)
    {
        if (value is JsonArray array)
            return array.Count is >= 2 and <= 4 && array.All(item => tryGetFloatNumber(item, out _));
        return value is JsonValue scalar && (scalar.TryGetValue<bool>(out _) || scalar.TryGetValue<string>(out _) || tryGetFloatNumber(scalar, out _));
    }

    private static void validatePropertySemantics(
        string controlId,
        string propertyId,
        JsonNode? value,
        string path,
        ICollection<UiValidationIssue> issues)
    {
        if (controlId == "Engine.WrapBox"
            && propertyId == "count"
            && tryGetInteger(value, out long count)
            && count < 0)
        {
            add(issues, "propertyRange", path, "WrapBox count cannot be negative");
        }
        if (controlId == "Engine.ListView"
            && propertyId == "columns"
            && tryGetInteger(value, out long columns)
            && columns >= int.MinValue
            && columns <= int.MaxValue
            && columns <= 0)
        {
            add(issues, "propertyRange", path, "ListView columns must be positive");
        }
        if (controlId == "Engine.TabView"
            && propertyId == "items"
            && value is JsonArray items
            && items.Count == 0)
        {
            add(issues, "propertyRange", path, "TabView items must not be empty");
        }
        if (controlId is "Engine.Canvas" or "Engine.Window"
            && propertyId == "size"
            && value is JsonArray size
            && size.Any(component =>
                tryGetInteger(component, out long number)
                && number > int.MaxValue))
        {
            add(issues, "propertyRange", path, $"Canvas and Window size components must not exceed {int.MaxValue}");
        }
        if ((propertyId == "scale" || controlId == "Engine.WrapBox" && propertyId == "size")
            && value is JsonArray scale
            && scale.Any(component =>
                tryGetFloatNumber(component, out double number)
                && number < 0.0))
        {
            add(issues, "propertyRange", path, "Components cannot be negative");
        }
        (double Minimum, double Maximum)? range = propertyId switch
        {
            "characterSize" => (1.0, 512.0),
            "slantAngle" => (-45.0, 45.0),
            "letterSpacing" => (0.1, 10.0),
            "lineSpacing" => (0.1, 10.0),
            "outlineThickness" => (0.0, 32.0),
            "glowRadius" => (0.0, 64.0),
            "glowIntensity" => (0.0, 1.0),
            _ => null,
        };
        if (range is (double Minimum, double Maximum) limits
            && tryGetFloatNumber(value, out double number)
            && (number < limits.Minimum || number > limits.Maximum))
        {
            add(
                issues,
                "propertyRange",
                path,
                $"Value must be between {limits.Minimum:g} and {limits.Maximum:g}");
        }
    }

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
        if (propertyId is not ("texture" or "backgroundTexture" or "fillTexture"
            or "windowSkin" or "lineTexture" or "handleTexture"
            or "font" or "material" or "textConfig" or "opacityCurve" or "gradientCurve" or "particle"))
        {
            return;
        }
        if (text != text.Trim() || text.Contains('\\'))
        {
            add(issues, "resourcePath", path, "UI resources must use a canonical project-relative path");
            return;
        }
        if (propertyId is "texture"
            or "backgroundTexture"
            or "fillTexture"
            or "windowSkin"
            or "lineTexture"
            or "handleTexture"
            or "font")
        {
            if (!GameAssetPath.IsCanonical(text))
            {
                add(issues, "assetPath", path, "UI asset resources must use a canonical /Game/Assets/ path");
                return;
            }
            if (!inputs.AssetPaths.TryResolveAsset(text, out _))
            {
                add(issues, "missingResource", path, $"Resource \"{text}\" was not found");
            }
            return;
        }
        if (propertyId == "material")
        {
            if (!GameDataPath.TryGetMaterialKey(text, out string materialKey) || !inputs.Materials.Contains(materialKey))
                add(issues, "material", path, "Material must reference an existing Data/Materials/*.json file");
            return;
        }
        if (propertyId == "textConfig")
        {
            if (!tryGetCanonicalDataKey(text, "TextConfigs", out string key))
                add(issues, "textConfigKey", path, "Text config must use a canonical TextConfigs key without an extension");
            else if (!inputs.TextConfigTypes.TryGetValue(key, out string? textConfigType))
                add(issues, "missingTextConfig", path, $"Text config \"{text}\" was not found");
            else
                validateTextConfigType(controlId, textConfigType, path, issues, inputs.Controls);
            return;
        }
        if (propertyId == "particle")
        {
            if (!tryGetCanonicalDataKey(text, "Particles", out string key))
                add(issues, "particleKey", path, "Particle must use a canonical Particles key without an extension");
            else if (!inputs.Particles.Contains(key))
                add(issues, "missingParticle", path, $"Particle \"{text}\" was not found");
            return;
        }
        if (propertyId is "opacityCurve" or "gradientCurve")
        {
            if (!tryGetCanonicalDataKey(text, "Curves", out string key))
                add(issues, "curveKey", path, "Curve must use a canonical Curves key without an extension");
            else if (!inputs.CurveTypes.TryGetValue(key, out string? curveType))
                add(issues, "missingCurve", path, $"Curve \"{text}\" was not found");
            else if (curveType != "curve")
                add(issues, "curveType", path, $"{propertyId} must reference a scalar curve");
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

    private static void validateDesignSize(
        JsonNode? value,
        ICollection<UiValidationIssue> issues)
    {
        if (value is not JsonObject designSize)
        {
            add(issues, "designSize", "designSize", "designSize must be an object");
            return;
        }
        rejectUnknownFields(designSize, DesignSizeFields, "designSize", issues);
        if (!tryGetFloatNumber(designSize["width"], out double width)
            || width <= 0.0
            || width > int.MaxValue)
        {
            add(issues, "designWidth", "designSize.width", $"Design width must be positive and not exceed {int.MaxValue}");
        }
        if (!tryGetFloatNumber(designSize["height"], out double height)
            || height <= 0.0
            || height > int.MaxValue)
        {
            add(issues, "designHeight", "designSize.height", $"Design height must be positive and not exceed {int.MaxValue}");
        }
    }

    private static void validatePalette(
        JsonNode? value,
        ICollection<UiValidationIssue> issues)
    {
        if (value is not JsonObject palette)
        {
            add(issues, "palette", "palette", "palette must be an object");
            return;
        }
        rejectUnknownFields(palette, PaletteFields, "palette", issues);
        if (!tryGetBoolean(palette["exposed"], out bool _))
            add(issues, "paletteExposed", "palette.exposed", "palette.exposed must be a boolean");
        if (string.IsNullOrWhiteSpace(getString(palette["displayName"])))
            add(issues, "paletteDisplayName", "palette.displayName", "Palette display name must be non-empty");
        if (string.IsNullOrWhiteSpace(getString(palette["category"])))
            add(issues, "paletteCategory", "palette.category", "Palette category must be non-empty");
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
        HashSet<string> bindings = new HashSet<string>(StringComparer.Ordinal);
        for (int index = 0; index < animations.Count; index++)
        {
            string path = $"animations[{index}]";
            if (animations[index] is not JsonObject animation)
            {
                add(issues, "animation", path, "Animation must be an object");
                continue;
            }
            rejectUnknownFields(animation, AnimationFields, path, issues);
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
                && !bindings.Add(targetKey + "\u001f" + name))
            {
                add(issues, "duplicateAnimation", path + ".name", "Animation name must be unique for its target");
            }

            bool validDuration = tryGetFloatNumber(animation["duration"], out double duration)
                && duration > 0.0;
            if (!validDuration)
                add(issues, "animationDuration", path + ".duration", "Animation duration must be positive");
            if (animation.ContainsKey("pivot"))
            {
                double[]? pivot = validatePair(animation["pivot"], path + ".pivot", false, issues);
                if (pivot is not null
                    && (pivot[0] < 0.0 || pivot[0] > 1.0 || pivot[1] < 0.0 || pivot[1] > 1.0))
                {
                    add(issues, "animationPivot", path + ".pivot", "Animation pivot components must stay within 0..1");
                }
            }
            if (animation["tracks"] is not JsonObject tracks)
            {
                add(issues, "animationTracks", path + ".tracks", "Animation tracks must be an object");
                continue;
            }
            rejectUnknownFields(tracks, AnimationTrackFields, path + ".tracks", issues);
            foreach (KeyValuePair<string, JsonNode?> pair in tracks)
            {
                validateAnimationTrack(
                    pair.Value,
                    path + ".tracks." + pair.Key,
                    pair.Key is "translation" or "scale",
                    pair.Key,
                    validDuration ? duration : 0.0,
                    issues);
            }
        }
    }

    private static void validateAnimationTrack(
        JsonNode? value,
        string path,
        bool vector,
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
            rejectUnknownFields(key, AnimationKeyFields, keyPath, issues);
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
            if (track == "colour")
            {
                if (!validateIntegerArray(key["value"], 4, true))
                {
                    add(issues, "animationColour", keyPath + ".value", "Animation colour must contain four integer RGBA components within 0..255");
                }
            }
            else if (vector)
            {
                double[]? components = validatePair(key["value"], keyPath + ".value", false, issues);
                if (track == "scale"
                    && components is not null
                    && (components[0] < 0.0 || components[1] < 0.0))
                {
                    add(issues, "animationScale", keyPath + ".value", "Animation scale cannot be negative");
                }
            }
            else if (!tryGetFloatNumber(key["value"], out double scalar))
            {
                add(issues, "animationValue", keyPath + ".value", "Animation key value must be a finite number");
            }
        }
    }

    private static double[]? validatePair(
        JsonNode? value,
        string path,
        bool unsignedInteger,
        ICollection<UiValidationIssue>? issues)
    {
        if (value is not JsonArray array || array.Count != 2)
        {
            if (issues is not null)
                add(issues, "pair", path, "Value must be a two-item array");
            return null;
        }
        double[] result = new double[2];
        for (int index = 0; index < 2; index++)
        {
            bool valid = unsignedInteger
                ? tryGetInteger(array[index], out long integer)
                    && integer >= 0
                    && integer <= uint.MaxValue
                : tryGetFloatNumber(array[index], out double _);
            if (!valid)
            {
                if (issues is not null)
                    add(issues, "pairValue", $"{path}[{index}]", "Component has an invalid numeric value");
                return null;
            }
            result[index] = unsignedInteger
                ? getInteger(array[index])
                : getNumber(array[index]);
        }
        return result;
    }

    private static bool validateIntegerArray(JsonNode? value, int count, bool colour)
    {
        if (value is not JsonArray array || array.Count != count)
            return false;
        foreach (JsonNode? item in array)
        {
            if (!tryGetInteger(item, out long number)
                || colour && (number < 0 || number > 255)
                || !colour && (number < int.MinValue || number > int.MaxValue))
            {
                return false;
            }
        }
        return true;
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
        ISet<string> allowed,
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

    private static long getInteger(JsonNode? value)
    {
        tryGetInteger(value, out long result);
        return result;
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
        IReadOnlySet<string> Materials,
        IReadOnlyDictionary<string, string> TextConfigTypes,
        IReadOnlySet<string> Particles,
        IReadOnlyDictionary<string, string> CurveTypes);
}
