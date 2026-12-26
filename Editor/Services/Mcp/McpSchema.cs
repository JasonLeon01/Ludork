using System;
using System.Linq;
using System.Text.Json;
using System.Text.Json.Nodes;

namespace Ludork.Services.Mcp;

internal static class McpSchema
{
    internal static JsonObject Object(params (string Name, JsonObject Schema, bool Required)[] fields)
    {
        JsonObject properties = [];
        JsonArray required = [];
        foreach ((string name, JsonObject schema, bool mandatory) in fields)
        {
            properties.Add(name, schema.DeepClone());
            if (mandatory)
                required.Add(name);
        }
        return new JsonObject
        {
            ["type"] = "object", ["additionalProperties"] = false, ["properties"] = properties, ["required"] = required
        };
    }

    internal static JsonObject String(string description, params string[] choices)
    {
        JsonObject schema = new() { ["type"] = "string", ["description"] = description };
        if (choices.Length > 0)
            schema["enum"] = JsonSerializer.SerializeToNode(choices);
        return schema;
    }

    internal static JsonObject Integer(string description) => new() { ["type"] = "integer", ["description"] = description };
    internal static JsonObject Int64(string description) => new()
        { ["type"] = "integer", ["format"] = "int64", ["description"] = description };
    internal static JsonObject Boolean(string description) => new() { ["type"] = "boolean", ["description"] = description };

    internal static void CheckPluginInput(JsonObject schema)
    {
        if (schema["type"]?.GetValue<string>() != "object" || schema["properties"] is not JsonObject fields
            || fields.ContainsKey("revision") || fields.ContainsKey("confirmation"))
            throw new ArgumentException("Expected an object schema without reserved revision or confirmation fields.");
        checkField(schema);
    }

    private static void checkField(JsonObject schema)
    {
        string? type = schema["type"]?.GetValue<string>();
        foreach (string key in schema.Select(pair => pair.Key))
            if (key is not ("type" or "description" or "enum")
                && !(type == "object" && key is "properties" or "required" or "additionalProperties")
                && !(type == "array" && key == "items"))
                throw new ArgumentException($"Unsupported schema keyword: {key}.");
        if (type == "object" && schema["properties"] is JsonObject fields
            && schema["additionalProperties"]?.GetValueKind() == JsonValueKind.False)
        {
            schema["required"] ??= new JsonArray();
            JsonArray required = schema["required"]!.AsArray();
            if (required.Any(item => item is null || !fields.ContainsKey(item.GetValue<string>()))
                || required.Select(item => item!.GetValue<string>()).Distinct().Count() != required.Count)
                throw new ArgumentException("Invalid required fields.");
            foreach (JsonNode? field in fields.Select(pair => pair.Value))
                checkField(field!.AsObject());
        }
        else if (type == "array" && schema["items"] is JsonObject items)
            checkField(items);
        else if (type is not ("string" or "integer" or "boolean" or "number"))
            throw new ArgumentException("Expected a supported field type, closed object or array with items.");
        if (schema.ContainsKey("enum") && schema["enum"] is not JsonArray { Count: > 0 })
            throw new ArgumentException("Expected a nonempty enum.");
    }

    internal static void Validate(JsonObject schema, JsonNode? value, string name)
    {
        bool valid = schema["type"]?.GetValue<string>() switch
        {
            "string" => value?.GetValueKind() == JsonValueKind.String,
            "integer" => value is JsonValue number && (number.TryGetValue(out int _)
                || schema["format"]?.GetValue<string>() == "int64" && number.TryGetValue(out long _)),
            "boolean" => value?.GetValueKind() is JsonValueKind.True or JsonValueKind.False,
            "number" => value?.GetValueKind() == JsonValueKind.Number,
            "object" => value is JsonObject,
            "array" => value is JsonArray,
            _ => true
        };
        if (!valid || schema["enum"] is JsonArray choices && !choices.Any(item => JsonNode.DeepEquals(item, value)))
            throw new McpException("invalid_arguments", $"Invalid value for {name}.");
        if (value is JsonObject obj && schema["properties"] is JsonObject fields)
        {
            if (schema["required"] is JsonArray required)
                foreach (JsonNode? item in required)
                    if (!obj.ContainsKey(item!.GetValue<string>()))
                        throw new McpException("invalid_arguments", $"Missing {name}.{item}.");
            foreach ((string key, JsonNode? child) in obj)
            {
                if (fields[key] is JsonObject field)
                    Validate(field, child, name + "." + key);
                else if (schema["additionalProperties"]?.GetValueKind() == JsonValueKind.False)
                    throw new McpException("invalid_arguments", $"Unknown argument {name}.{key}.");
            }
        }
        if (value is JsonArray items && schema["items"] is JsonObject itemSchema)
            foreach (JsonNode? item in items)
                Validate(itemSchema, item, name + "[]");
    }
}
