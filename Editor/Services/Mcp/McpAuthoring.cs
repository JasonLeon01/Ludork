using Ludork.Models;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services.Mcp;

internal static partial class McpAuthoring
{
    internal static readonly string[] Sections =
    [
        "Configs", "Tilesets", "AutoTiles", "Maps", "WorldMaps", "CommonFunctions", "Blueprints",
        "Animations", "Particles", "Materials", "Subtitles", "Curves", "TextConfigs", "UI", "General", "GameVariables"
    ];

    private const string Fields = "Replace only the supplied top-level fields from resource_read. Supply complete arrays and objects. "
        + "For Blueprints use parent, attrs, attrDefs and graph. Never supply generated compiledContent. "
        + "For Particles supply complete tracks and/or soundTracks arrays. All track names must be unique. "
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
        + "and curves.distortion (scalar curve or key). Enabled texture distortion requires an independent /Game/Assets/ image. "
        + "General merges params and members by name, null removes a parameter or member and events replaces the list. "
        + "For Maps and WorldMaps use name, width, height, fog and panorama. Maps also accept ambientLight, bgm, bgs and their filters. "
        + "For Configs supply setting names and their values. For GameVariables use type (Bool, Int, Float, String, List, Dict), initialValue and remark. "
        + "For Tilesets and AutoTiles use name, fileName and metadata [{property,indices,value}].";

    internal static IEnumerable<McpTool> Tools()
    {
        JsonObject key = McpSchema.String("Extensionless resource key with / separators, or the variable name for GameVariables.");
        JsonObject section = McpSchema.String("Resource section.", Sections);
        JsonObject fields = objectSchema(Fields);
        JsonObject create = McpSchema.Boolean("Create instead of editing an existing resource.");
        yield return new McpTool("resource_create", "Create an unsaved resource using editor defaults. Blueprints require an Actor parent. "
            + "Curves and TextConfigs accept type. Use World/Child for a child map. Configs are predefined.", McpAccess.Edit,
            McpSchema.Object(("section", section, true), ("key", key, true), ("value", fields, false)),
            (context, args, token) => resourceAsync(context, args, true, false, token));
        yield return new McpTool("resource_edit", "Apply validated fields to an existing unsaved editor resource. Use map tools for layers, tiles and Actors.",
            McpAccess.Edit, McpSchema.Object(("section", section, true), ("key", key, true), ("changes", fields, true)),
            (context, args, token) => resourceAsync(context, args, false, false, token));
        yield return new McpTool("resource_validate", "Check an existing resource or proposed fields on a private copy. No changes are applied.",
            McpAccess.Read, McpSchema.Object(("section", section, true), ("key", key, true),
                ("changes", fields, false), ("create", create, false)),
            (context, args, token) => resourceAsync(context, args, args["create"]?.GetValue<bool>() == true, true, token));
        yield return new McpTool("resource_batch", "Apply ordered resource creations or edits together, one revision for the whole batch. "
            + "An error rejects the entire batch. Use individual tools for GameVariables.",
            McpAccess.Edit, McpSchema.Object(("edits", arraySchema(McpSchema.Object(
                ("section", McpSchema.String("Resource section.", Sections.Where(s => s != "GameVariables").ToArray()), true),
                ("key", key, true), ("create", create, false), ("changes", fields, true))), true)),
            (context, args, token) => editAsync(context, items(args, "edits"), false, token));
        yield return new McpTool("variable_delete", "Remove one game variable from the in-memory variable list.", McpAccess.Edit,
            McpSchema.Object(("key", McpSchema.String("Variable name."), true)),
            (context, args, token) =>
            {
                token.ThrowIfCancellationRequested();
                string name = text(args, "key");
                checkVariablePaths(context);
                GameVariableSaveResult result = context.Session.GameVariables.Delete(name);
                require(result.Success, result.Detail);
                return Task.FromResult<object>(new { key = name, deleted = true });
            });
        foreach (McpTool tool in mapTools())
            yield return tool;
    }

    private static Task<object> resourceAsync(McpContext context, JsonObject args, bool create, bool validate, CancellationToken token)
    {
        JsonObject changes = args[create && !validate ? "value" : "changes"]?.AsObject() ?? [];
        string section = text(args, "section");
        string key = text(args, "key");
        token.ThrowIfCancellationRequested();
        if (section == "GameVariables")
        {
            checkVariablePaths(context);
            return Task.FromResult(editVariable(context.Session.GameVariables, key, changes, create, validate));
        }
        JsonObject edit = new()
        {
            ["section"] = section, ["key"] = key, ["create"] = create, ["changes"] = changes.DeepClone()
        };
        return editAsync(context, [edit], validate, token);
    }

    private static async Task<object> editAsync(McpContext context, JsonObject[] edits, bool validate, CancellationToken token)
    {
        JsonObject? material = null;
        if (edits.Any(edit => text(edit, "section") == "Materials" && edit["create"]?.GetValue<bool>() == true))
        {
            if (!context.Options.Allows(McpAccess.Edit))
                throw new McpException("permission_denied", "Preparing the default material starts PreviewHost and requires edit access.");
            foreach (JsonObject edit in edits)
                CheckKey(context.Data, text(edit, "section"), text(edit, "key"));
            await using MaterialPreviewClient client = new(context.Session.UiControlRegistry.Runtime);
            JsonObject registry = await client.DescribeAsync(token);
            material = registry["defaultMaterial"]?.AsObject() ?? throw invalid("PreviewHost has no default material.");
        }
        UiControlRegistryService registryService = context.Session.UiControlRegistry;
        UiControlDescriptor[] controls = registryService.SystemDescriptors.ToArray();
        bool ready = registryService.IsReady;
        string status = registryService.Runtime.StatusMessage;
        object result = await context.Data.runResourceOperationAsync<object>(store =>
        {
            UiAssetValidationService ui = new(store, controls, ready, status);
            List<object> resources = [];
            foreach (JsonObject edit in edits)
            {
                token.ThrowIfCancellationRequested();
                string section = text(edit, "section");
                string key = text(edit, "key");
                bool create = edit["create"]?.GetValue<bool>() == true;
                JsonObject changes = edit["changes"]!.AsObject();
                CheckKey(store, section, key);
                EditorDocument? document = store.GetDocument(section, key);
                if (create && document is not null)
                    throw new McpException("already_exists", $"{section}/{key} is already in use.");
                if (!create && (document is null || !document.Exists || document.Key != key || document.Section != section))
                    throw new McpException("not_found", $"{section}/{key} does not exist.");
                if (section == "Blueprints")
                    checkBlueprintFields(store, changes);
                long revision = document?.Revision ?? 0;
                if (create || changes.Count != 0)
                    apply(store, section, key, changes, create, material);
                validateResource(store, ui, section, key);
                resources.Add(new { section, key, created = create, changed = create || document!.Revision != revision });
            }
            token.ThrowIfCancellationRequested();
            return new { valid = true, applied = !validate, resources };
        }, _ => !validate, null);
        if (!validate && edits.Any(edit => text(edit, "section") is "Tilesets" or "AutoTiles"))
            context.Data.Maps.NotifyAllMapPreviewsChanged(false);
        return result;
    }

    private static void apply(ProjectDataStore store, string section, string key, JsonObject changes, bool create, JsonObject? material)
    {
        if (section is "Maps" or "WorldMaps")
        {
            editMap(store, section, key, changes, create);
            return;
        }
        long gesture = store.BeginHistoryGesture();
        try
        {
            if (create)
            {
                createResource(store, section, key, changes, material);
                if (section == "Blueprints")
                {
                    changes = (JsonObject)changes.DeepClone();
                    changes.Remove("parent");
                }
            }
            if (changes.Count == 0)
                return;
            switch (section)
            {
                case "General":
                    editGeneral(store, key, changes);
                    break;
                case "Configs":
                    editConfig(store, key, changes);
                    break;
                case "Tilesets":
                case "AutoTiles":
                    editTileset(store, section, key, changes);
                    break;
                default:
                    editAsset(store, section, key, changes);
                    break;
            }
        }
        finally
        {
            store.EndHistoryGesture(gesture);
        }
    }

    private static void createResource(ProjectDataStore store, string section, string key, JsonObject fields, JsonObject? material)
    {
        string name = fields["name"] is null ? Path.GetFileName(key) : text(fields, "name");
        if (section == "Blueprints")
        {
            BlueprintCreationService creation = new(store, store.Metadata, store.BlueprintClasses);
            BlueprintCreationResult result = creation.Create(key + ".json", text(fields, "parent"));
            require(result.Success && result.Key == key, $"Cannot create Blueprint {key}: {result.Failure}.");
            return;
        }
        bool created = section switch
        {
            "CommonFunctions" => store.Blueprints.CreateCommonFunction(key),
            "General" => store.General.CreateGeneralType(key),
            "Animations" => store.Assets.CreateAnimation(key, name),
            "Particles" => store.Assets.CreateParticle(key, name),
            "Materials" => store.Assets.CreateMaterial(key, material!),
            "Curves" => store.Assets.CreateCurve(key, name, fields["type"] is null ? "curve" : text(fields, "type")),
            "TextConfigs" => store.Assets.CreateTextConfig(key, fields["type"] is null ? "plainTextConfig" : text(fields, "type"), name),
            "Tilesets" => store.Assets.CreateTileset(key),
            "AutoTiles" => store.Assets.CreateAutoTile(key),
            "Subtitles" => store.Subtitles.CreateSubtitle(key),
            "UI" => store.UiAssets.CreateUiAsset(key),
            _ => throw invalid($"Cannot create resources in {section}.")
        };
        require(created, $"Cannot create {section}/{key}. Check its key, type and destination.");
    }

    private static void validateResource(ProjectDataStore store, UiAssetValidationService ui, string section, string key)
    {
        JsonObject data = store.GetDocument(section, key)?.InternalData ?? throw invalid($"No data for {section}/{key}.");
        if (section is "Blueprints" or "CommonFunctions" or "General")
        {
            BlueprintValidationService validator = new(store, store.Metadata, store.BlueprintClasses);
            if (section == "Blueprints")
                checkErrors(validator.ValidateBlueprint(key, data).Errors);
            else if (section == "CommonFunctions")
                checkErrors(validator.ValidateFunctionGraph(key, data, false, out _).Errors);
            else
                checkErrors(validator.ValidateGeneralDataGraphs().SelectMany(result => result.Errors));
        }
        else if (section == "Animations")
            validateAnimation(data);
        else if (section == "Curves")
            validateCurve(data);
        else if (section == "UI")
            checkErrors(ui.ValidateAsset(key, data).Errors);
        else if (section == "WorldMaps")
        {
            WorldMapValidationResult world = store.Worlds.ValidateWorldMap(key);
            if (!world.IsValidForEditing)
                checkErrors(world.Issues.Select(issue => issue.Message));
        }
        else if (section == "Maps")
            checkErrors(store.getLoadedMapBlueprintErrors([(key, data)]).Values);
        checkErrors(ProjectDataStore.validateGameAssetPaths(section, key, data, store.GetReferenceSection("Materials")));
        if (section == "Particles")
            validateParticleReferences(store, data);
    }

    internal static void CheckKey(ProjectDataStore store, string section, string key)
    {
        if (!Sections.Contains(section) || section == "GameVariables" || key != key.Trim()
            || key.EndsWith(".json", StringComparison.OrdinalIgnoreCase)
            || !key.Split('/').All(McpFiles.ValidSegment)
            || section == "UI" && (key.Contains('.') || UiAssetSchema.NormalizeAssetKey(key) != key)
            || section == "Blueprints" && (key.Contains('.') || BlueprintReference.NormalizeKey(key) != key)
            || section == "WorldMaps" && !WorldDataService.isValidWorldKey(key)
            || section == "Maps" && (key.Count(c => c == '/') > 1 || !key.Split('/').All(WorldDataService.isValidMapChildName))
            || DataConfig.isAnimationCache(key + ".json"))
            throw new McpException("invalid_arguments", $"Invalid resource key for {section}.");
        string file = store.getSectionDataPath(section, key);
        if (!EditorPathSandbox.TryResolve(store.ProjectPath, file, out _, allowMissing: true)
            || section == "Maps" && !EditorPathSandbox.TryResolve(store.ProjectPath, store.Maps.getReadableMapDataPath(key), out _, allowMissing: true)
            || store.Documents.Find(section, key) is EditorDocument existing && existing.SavedState.InternalData is not null
                && !EditorPathSandbox.TryResolve(store.ProjectPath, existing.SavedPath, out _))
            throw new McpException("invalid_path", "The resource path must stay within this project without links.");
    }

    private static void checkVariablePaths(McpContext context)
    {
        GameVariableService variables = context.Session.GameVariables;
        if (!EditorPathSandbox.TryResolve(context.Data.ProjectPath, variables.RuntimePath, out _, allowMissing: true)
            || !EditorPathSandbox.TryResolve(context.Data.ProjectPath, variables.MetadataPath, out _, allowMissing: true))
            throw new McpException("invalid_path", "Game Variable paths cannot contain links.");
    }

    private static JsonObject objectSchema(string description) => new() { ["type"] = "object", ["description"] = description };
    private static JsonObject arraySchema(JsonObject item) => new() { ["type"] = "array", ["items"] = item, ["minItems"] = 1 };

    private static JsonObject[] items(JsonObject args, string field) =>
        args[field] is JsonArray { Count: > 0 } values && values.All(value => value is JsonObject)
            ? values.Cast<JsonObject>().ToArray() : throw invalid($"{field} requires a non-empty array of objects.");

    private static string text(JsonObject args, string field) =>
        args[field] is JsonValue value && value.TryGetValue(out string? result) && !string.IsNullOrWhiteSpace(result)
            ? result : throw invalid($"{field} requires a non-empty string.");

    private static int integer(JsonObject args, string field) =>
        args[field] is JsonValue value && value.TryGetValue(out int result) ? result : throw invalid($"{field} requires an integer.");

    private static void only(JsonObject fields, params string[] names)
    {
        foreach (string name in fields.Select(pair => pair.Key))
            if (!names.Contains(name))
                throw invalid($"Unexpected field: {name}. Supported fields: {string.Join(", ", names)}.");
    }

    private static void checkErrors(IEnumerable<string> errors)
    {
        string message = string.Join(Environment.NewLine, errors);
        if (message.Length != 0)
            throw invalid(message);
    }

    private static void require(bool condition, string reason)
    {
        if (!condition)
            throw invalid(reason);
    }

    private static McpException invalid(string message) => new("validation_failed", message);
}
