using Ludork.Models;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json;
using System.Text.Json.Nodes;

namespace Ludork.Services.Mcp;

internal static partial class McpAuthoring
{
    private const string InstancedSpriteGuidance =
        "One Engine.InstancedSpriteComponent per Actor. Its attrs accept texture (/Game/Assets/ image), material (Data/Materials/*.json or empty), "
        + "materialParameters (object) and instances (ordered array). Each item accepts textureRect [[x,y,width,height]] "
        + "(all zeros for the full atlas), position and origin [x,y] in local pixels, rotation in degrees, scale [x,y], "
        + "color [r,g,b,a] in 0..255 and visible (boolean). Replace the instances array in full. "
        + "Pass the exact component name to Engine.Actor.findComponentByName and connect component to Cast.Engine.InstancedSpriteComponent.value. "
        + "Guard the result with IsValidValue and IF before using it as the receiver of an instance method. "
        + "Runtime instance IDs are not saved. The Actor's collisionEnabled controls the whole group.";

    private const string ParticleFields = "Use integer simulationRate (1..240) and seed (0..16777215). "
        + "Supply complete tracks and/or soundTracks arrays. All track names must be unique. "
        + "Each non-empty track texture must resolve under /Game/Assets/. Texture paths must use PNG, JPG, JPEG, BMP or GIF. "
        + "Curves accept inline data or Data/Curves keys. Active motion and RGBA channels (including Max) require curve. "
        + "Selected gradients require vector4Curve. A distortion object activates curves.distortion even when disabled. "
        + "Optional tracks[].ribbon {type (arc, trail), radius, startAngle, endAngle, minDistance, maxInterval, breakDistance, "
        + "width, tailTime, maxPoints (2..4096), softness (0..0.5), distortionWidth, uvMode (stretch, repeat), repeatLength, "
        + "innerColour, outerColour} uses scalar curves.width and arc curves.progress (inline or key). No resident, sub-emitter or prewarm. "
        + "Sound tracks {name, enabled, loopPeriod, events:[{time, asset}]} use seconds and /Game/Assets/ audio paths. "
        + "An enabled sound track with events requires at least one enabled non-child visual track. "
        + "Use loopPeriod 0 for one pass or a period of at least 0.001 seconds strictly greater than every event time. "
        + "Each visual track accepts distortion {enabled, type (directional, radial, noise, texture), "
        + "strength, axisScale [x,y], followRotation, distortionOnly, strengthParameter, texture, noiseScale, noiseSpeed} "
        + "and curves.distortion (scalar curve or key). Enabled texture distortion requires an independent /Game/Assets/ image.";

    private static void onlyResourceFields(JsonObject changes, string section, string? type = null) =>
        only(changes, [.. resourceFields(section, type).Keys]);

    private static Dictionary<string, string> resourceFields(string section, string? type) => section switch
    {
        "Tilesets" or "AutoTiles" => new() { ["name"] = "string", ["fileName"] = "string", ["metadata"] = "array" },
        "Maps" => new(resourceFields("WorldMaps", null))
        {
            ["ambientLight"] = "integer[4]", ["bgm"] = "string", ["bgs"] = "string",
            ["bgmFilter"] = "object", ["bgsFilter"] = "object"
        },
        "WorldMaps" => new()
        {
            ["name"] = "string", ["width"] = "integer", ["height"] = "integer", ["fog"] = "object", ["panorama"] = "string"
        },
        "CommonFunctions" => new() { ["parent"] = "string", ["nodeGraph"] = "object", ["startNodes"] = "object" },
        "Blueprints" => new() { ["parent"] = "string", ["attrs"] = "object", ["attrDefs"] = "object",
            ["components"] = "array", ["componentOverrides"] = "object", ["graph"] = "object" },
        "Animations" => new()
        {
            ["name"] = "string", ["frameRate"] = "number", ["assets"] = "string[]", ["timeLines"] = "array", ["timeTags"] = "array"
        },
        "Particles" => new()
        {
            ["name"] = "string", ["seed"] = "integer", ["simulationRate"] = "integer", ["timeTags"] = "array",
            ["tracks"] = "array", ["soundTracks"] = "array"
        },
        "Materials" => new()
        {
            ["version"] = "integer", ["parameters"] = "array", ["graph"] = "object", ["rendering"] = "object", ["editor"] = "object"
        },
        "Subtitles" => new() { ["type"] = "string", ["sections"] = "array" },
        "Curves" => new()
        {
            ["type"] = "string", ["name"] = "string", ["defaultValue"] = type is null ? "number or number[]" :
                type == "curve" ? "number" : $"number[{AssetDataService.curveComponentCount(type)}]",
            ["preInfinity"] = "string", ["postInfinity"] = "string", ["keys"] = "array"
        },
        "TextConfigs" => (type == "plainTextConfig" ? AssetDataService.createPlainTextConfig("") : AssetDataService.createRichTextConfig(""))
            .ToDictionary(pair => pair.Key, pair => pair.Value!.GetValueKind() switch
            {
                JsonValueKind.True or JsonValueKind.False => "boolean",
                JsonValueKind.Number when pair.Value is JsonValue number && number.TryGetValue(out int _) => "integer",
                JsonValueKind kind => kind.ToString().ToLowerInvariant()
            }),
        "UI" => new()
        {
            ["type"] = "string", ["designSize"] = "object", ["palette"] = "object", ["root"] = "object", ["animations"] = "array"
        },
        "General" => new() { ["params"] = "object", ["members"] = "object", ["events"] = "string[]" },
        "GameVariables" => new() { ["type"] = "string", ["initialValue"] = type ?? "depends on type", ["remark"] = "string" },
        _ => throw invalid($"Unsupported section {section}.")
    };

    internal static object DescribeResource(ProjectDataStore store, string section, string? key, string? type)
    {
        if (section == "Configs")
            return describeConfigs(store, key);
        Dictionary<string, Dictionary<string, string>>? variants = null;
        Dictionary<string, string> fields;
        if (section == "TextConfigs" && type is null)
        {
            variants = new()
            {
                ["plainTextConfig"] = resourceFields(section, "plainTextConfig"),
                ["richTextConfig"] = resourceFields(section, "richTextConfig")
            };
            fields = variants["plainTextConfig"].Intersect(variants["richTextConfig"]).ToDictionary();
        }
        else
            fields = resourceFields(section, type);
        (string constraints, object example) = resourceGuidance(section, type);
        if (section == "Blueprints")
        {
            ResolvedBlueprintClass resolved = store.BlueprintClasses.Resolve(
                key is null ? "Engine.Actor" : BlueprintReference.ToReference(key));
            return new
            {
                section, key, type, fields, variants, constraints, example,
                componentTypes = resolved.ComponentTypes.Select(component =>
                {
                    ResolvedBlueprintClass definition = store.BlueprintClasses.Resolve(component.Type.QualifiedName);
                    return new
                    {
                        type = component.Type.QualifiedName, unique = component.UniqueComponentBases.Count != 0,
                        canAdd = resolved.CanAddComponent(component),
                        members = definition.Fields.Where(member => BlueprintComponents.IsPublicMember(member.Name)
                            && !definition.InvalidVars.Contains(member.Name) && member.Metadata?.IsReadOnly != true)
                            .Select(member => new
                            {
                                name = member.Name, type = member.Type.QualifiedName, defaultValue = member.Value,
                                blueprintOnly = JsonScalar.Bool(member.Metadata?.Meta["BlueprintOnly"])
                            }).ToArray()
                    };
                }).ToArray(),
                components = resolved.Components.Select(component => new
                {
                    name = component.Name, type = component.Type.QualifiedName,
                    declaredBy = component.SourceClass, attrs = component.Value
                }).ToArray()
            };
        }
        return new { section, key, type, fields, variants, constraints, example };
    }

    private static object describeConfigs(ProjectDataStore store, string? key)
    {
        Dictionary<string, Dictionary<string, string>> variants = new();
        JsonObject example = [];
        string? exampleKey = null;
        foreach ((string configKey, JsonObject config) in store.GetReferenceSection("Configs"))
        {
            if (key is not null && key != configKey)
                continue;
            Dictionary<string, string> fields = new();
            foreach ((string name, JsonNode? node) in config)
            {
                if (!ConfigDataService.CanEditConfigField(configKey, name) || node is not JsonObject field
                    || JsonScalar.String(field["type"]) is not string type)
                    continue;
                fields.Add(name, type);
                if (example.Count == 0 && type is "string" or "int" or "float" or "bool" or "file")
                {
                    exampleKey = configKey;
                    example[name] = type switch
                    {
                        "string" => "Example",
                        "bool" => true,
                        "int" or "float" => 1,
                        _ => ""
                    };
                }
            }
            variants.Add(configKey, fields);
        }
        return new
        {
            section = "Configs", key, fields = key is null ? new Dictionary<string, string>() : variants[key], variants = key is null ? variants : null,
            constraints = "Configs are predefined. Supply values directly by setting name. Respect fixed array lengths. "
                + "Check file root, base and ext with ludork_resource_read. Data references are relative to base, assets use /Game/Assets/.",
            exampleKey, example
        };
    }

    private static (string, object) resourceGuidance(string section, string? type) => section switch
    {
        "Tilesets" or "AutoTiles" => ("Use a /Game/Assets/ image for fileName. Supply a nonempty metadata array of {property, indices, value}. "
            + (section == "Tilesets" ? "Each edit needs zero-based indices. Set passable (boolean), dir4 ([down,left,right,up]) or materials (object)."
                : "Omit indices. Set passable (boolean) or material (object)."), new { name = "Grass" }),
        "Maps" => ("Dimensions are 1..32768. Move Actors inside the new bounds before resizing. "
            + "Use [r,g,b,a] from 0 to 255 for ambientLight. Use map tools for layers, tiles and Actors. "
            + "Child keys use World/Child.", new { ambientLight = new[] { 240, 220, 200, 255 } }),
        "WorldMaps" => ("Use a single key without a directory. Use ludork_world_place for child placements.", new { name = "Valley" }),
        "CommonFunctions" => ("Supply complete nodeGraph and startNodes objects. Omit generated compiledContent.", new { startNodes = new { } }),
        "Blueprints" => ("Creation requires an Actor parent. A complete graph contains nodeGraph and startNodes. Omit generated compiledContent. "
            + "Supply the complete local components array with unique case-sensitive names and qualified types. "
            + "Use componentOverrides keyed by inherited name for member changes. Rename with ludork_blueprint_component_rename. "
            + "Use ludork_blueprint_component_delete_preview and ludork_blueprint_component_delete to remove a local component. " + InstancedSpriteGuidance,
            new { parent = "Engine.Actor", components = new[] { new { name = "Light", type = "Engine.LightComponent", attrs = new { lightRadius = 24 } } } }),
        "Animations" => ("frameRate must be positive. Each timeLines entry needs timeSegments with zero-based asset indices.", new { frameRate = 30 }),
        "Particles" => (ParticleFields, new { seed = 42, simulationRate = 60 }),
        "Materials" => ("Version must be 1. Supply the full parameters array and graph with nodes. Omit generated compiledContent. Creating or validating creation requires edit access.",
            new { version = 1 }),
        "Subtitles" => ("Keep type subtitle. Use non-overlapping sections with 0 <= startTime < endTime and content as lines or lines by language.",
            new { sections = new[] { new { startTime = 0, endTime = 2, content = new[] { "Hello" } } } }),
        "Curves" => ("Choose curve (default), vector2Curve, vector3Curve or vector4Curve on creation. Order keys by time. "
            + "Values and tangents must match the component count.", new { name = "Fade" }),
        "TextConfigs" => ("Choose plainTextConfig (default) or richTextConfig on creation. Preserve type when editing. Supply complete nested objects.",
            new { name = "Caption" }),
        "UI" => ("Preserve type. Supply the complete root subtree when replacing it. Query ludork_ui_controls for properties and child rules.",
            new { designSize = new { width = 640, height = 480 } }),
        "General" => ("Merge params and members by name. Supply a type per parameter. Null removes an entry. Replace events as a complete list. "
            + "Member _graph contains nodeGraph and startNodes. Omit generated compiledContent.", new { events = new[] { "OnUse" } }),
        "GameVariables" => ($"Create individually with type {string.Join(", ", Enum.GetNames<GameVariableType>())}. Match initialValue to that type.",
            type is null ? new { type = "Int", initialValue = 0 } : new { remark = "Player score" }),
        _ => throw invalid($"Unsupported section {section}.")
    };
}
