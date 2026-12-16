using Ludork.Models;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json;
using System.Text.Json.Nodes;

namespace Ludork.Services.Mcp;

internal static partial class McpAuthoring
{
    private static object editVariable(GameVariableService variables, string key, JsonObject changes, bool create, bool validate)
    {
        only(changes, "type", "initialValue", "remark");
        variables.TryGet(key, out GameVariableDefinition? current);
        string typeName = changes.ContainsKey("type") ? text(changes, "type")
            : current?.Type.ToString() ?? throw invalid("GameVariables require a type.");
        if (!Enum.TryParse(typeName, out GameVariableType type) || !Enum.IsDefined(type) || type.ToString() != typeName)
            throw invalid("Expected Bool, Int, Float, String, List or Dict.");
        if (!changes.TryGetPropertyValue("initialValue", out JsonNode? initial))
            initial = current?.Type == type ? current.InitialValue : GameVariableService.createDefault(type);
        string remark = changes.ContainsKey("remark")
            ? JsonScalar.String(changes["remark"]) ?? throw invalid("remark must be a string.") : current?.Remark ?? string.Empty;
        long revision = variables.Document.Revision;
        GameVariableSaveResult result = variables.ApplyDefinition(new GameVariableDefinition(key, type, initial, remark), create, validate);
        require(result.Success, result.Detail);
        return new { valid = true, applied = !validate, key, changed = revision != variables.Document.Revision };
    }

    private static void editConfig(ProjectDataStore store, string key, JsonObject changes)
    {
        JsonObject config = store.GetReferenceSection("Configs")[key];
        foreach ((string name, JsonNode? value) in changes)
        {
            if (!ConfigDataService.CanEditConfigField(key, name) || config[name] is not JsonObject field)
                throw invalid($"Unknown or read-only setting: {key}.{name}.");
            string type = text(field, "type");
            int bracket = type.IndexOf('[');
            if (bracket >= 0)
            {
                if (value is not JsonArray array || !type.EndsWith(']')
                    || type.Length != bracket + 2 && (!int.TryParse(type[(bracket + 1)..^1], out int count) || count != array.Count))
                    throw invalid($"{key}.{name} requires {type}.");
                foreach (JsonNode? item in array)
                    validateSetting(store, type[..bracket], item, field, name);
            }
            else
                validateSetting(store, type, value, field, name);
            if (!JsonNode.DeepEquals(field["value"], value))
                require(store.Configs.UpdateConfigValue(key, name, value), $"Cannot update {key}.{name}.");
        }
    }

    private static void validateSetting(ProjectDataStore store, string type, JsonNode? value, JsonObject field, string name)
    {
        bool valid = type switch
        {
            "int" => value is JsonValue scalar && scalar.TryGetValue(out int _),
            "float" => JsonScalar.TryGetFiniteNumber(value, out _),
            "bool" => value?.GetValueKind() is JsonValueKind.True or JsonValueKind.False,
            "string" => JsonScalar.TryGetString(value, out _),
            "file" => JsonScalar.TryGetString(value, out string path) && (path.Length == 0 || validSettingPath(store, field, path)),
            _ => false
        };
        require(valid, $"Invalid {type} value for {name}.");
    }

    private static bool validSettingPath(ProjectDataStore store, JsonObject field, string path)
    {
        string extension = Path.GetExtension(path);
        if (field["ext"] is JsonArray choices && !choices.Any(item => string.Equals(JsonScalar.String(item), extension, StringComparison.OrdinalIgnoreCase))
            || JsonScalar.String(field["ext"]) is string expected && !string.Equals(expected, extension, StringComparison.OrdinalIgnoreCase))
            return false;
        if (JsonScalar.String(field["root"]) != "Data")
            return GameAssetPath.TryToProjectFile(store.ProjectPath, path, out _);
        string file = "Data/" + text(field, "base") + "/" + path;
        return GameDataPath.IsCanonical(file) && EditorPathSandbox.TryResolve(store.ProjectPath, file, out _, allowMissing: true);
    }

    private static void editGeneral(ProjectDataStore store, string key, JsonObject changes)
    {
        only(changes, "params", "events", "members");
        GeneralDataService service = store.General;
        JsonObject data = store.GetReferenceSection("General")[key];
        JsonObject parameters = data["params"]!.AsObject();
        if (changes.ContainsKey("params"))
        {
            foreach ((string name, JsonNode? input) in objectField(changes, "params"))
            {
                if (input is null)
                {
                    require(service.DeleteGeneralParameter(key, name), $"Missing parameter {name}.");
                    continue;
                }
                if (input is not JsonObject definition || definition["type"] is null || name == "_graph")
                    throw invalid($"Invalid parameter {name}. Supply a definition with a type.");
                validateGeneralValue(store, definition, definition["defaultValue"], name, true);
                if (parameters[name] is not JsonObject current)
                    require(service.AddGeneralParameter(key, name, definition), $"Cannot add parameter {name}.");
                else if (!JsonNode.DeepEquals(current, definition))
                    require(service.UpdateGeneralParameter(key, name, name, definition, false), $"Cannot update parameter {name}.");
            }
        }
        if (changes.ContainsKey("events"))
        {
            JsonArray events = changes["events"] as JsonArray ?? throw invalid("events must be an array of names.");
            string[] previous = (data["events"] as JsonArray ?? []).Select(node => node!.GetValue<string>()).ToArray();
            string[] names = events.Select(node => JsonScalar.String(node) ?? throw invalid("Expected an event name.")).ToArray();
            require(names.Distinct().Count() == names.Length && names.All(name => name == name.Trim()), "Invalid or duplicate event name.");
            foreach (string name in previous.Except(names))
                require(service.DeleteGeneralEvent(key, name), $"Cannot remove event {name}.");
            foreach (string name in names.Except(previous))
                require(service.AddGeneralEvent(key, name), $"Cannot add event {name}.");
            if (names.Length != 0 && !JsonNode.DeepEquals(data["events"], events))
                require(store.ApplyDocumentEdits("General", key, [new JsonDataEdit(JsonDataEdit.Operation.Set, ["events"], events)]),
                    "Cannot reorder events.");
        }
        JsonObject members = data["members"]!.AsObject();
        if (changes.ContainsKey("members"))
        {
            foreach ((string id, JsonNode? input) in objectField(changes, "members"))
            {
                if (input is null)
                {
                    require(service.DeleteGeneralMember(key, id), $"Missing member {id}.");
                    continue;
                }
                if (input is not JsonObject values)
                    throw invalid($"Expected field values for {id}.");
                if (!members.ContainsKey(id))
                    require(service.CreateGeneralMember(key, id), $"Cannot add member {id}.");
                foreach ((string name, JsonNode? value) in values)
                {
                    if (name == "_graph")
                    {
                        JsonObject graph = objectField(values, name);
                        only(graph, "nodeGraph", "startNodes");
                        JsonObject starts = objectField(graph, "startNodes");
                        JsonObject nodes = objectField(graph, "nodeGraph");
                        require(starts.All(entry => nodes.ContainsKey(entry.Key)), $"A start node on {id} has no matching event.");
                        foreach ((string eventName, JsonNode? body) in nodes)
                        {
                            if (body is not JsonObject eventGraph || data["events"] is not JsonArray defined
                                || !defined.Any(item => JsonScalar.String(item) == eventName))
                                throw invalid($"Invalid event {eventName} on {id}.");
                            service.UpdateGeneralMemberEventGraph(key, id, eventName,
                                new BlueprintGraphSaveResult(eventGraph, starts[eventName]));
                        }
                    }
                    else
                    {
                        if (parameters[name] is not JsonObject definition)
                            throw invalid($"Unknown parameter {name}.");
                        validateGeneralValue(store, definition, value, $"{id}.{name}", false);
                        if (!JsonNode.DeepEquals(members[id]![name], value))
                            require(service.UpdateGeneralMemberValue(key, id, name, value), $"Cannot update {id}.{name}.");
                    }
                }
            }
        }
        if (changes.ContainsKey("params"))
            foreach ((string id, JsonNode? member) in members)
                foreach ((string name, JsonNode? entry) in parameters)
                    if (entry is JsonObject parameter && member is JsonObject fields && fields.ContainsKey(name))
                        validateGeneralValue(store, parameter, fields[name], $"{id}.{name}", false);
    }

    private static void validateGeneralValue(ProjectDataStore store, JsonObject definition, JsonNode? value, string path, bool optional)
    {
        LuaMetadataType schema = GeneralDataParameterSchema.GetValueSchema(definition);
        if (optional)
            checkType(store, schema);
        if (optional && value is null)
            return;
        List<string> errors = [];
        LuaMetadataLiteralValidation.ValidateLiteral(schema, value, path, errors, store.Enums.Read);
        checkErrors(errors);
    }

    private static JsonObject objectField(JsonObject owner, string name) =>
        owner[name] as JsonObject ?? throw invalid($"{name} requires an object.");
}
