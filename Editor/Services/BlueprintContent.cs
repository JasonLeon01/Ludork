using System;
using System.Collections.Generic;
using System.Linq;
using System.Security.Cryptography;
using System.Text.Encodings.Web;
using System.Text.Json;
using System.Text.Json.Nodes;

namespace Ludork.Services;

internal static class BlueprintContent
{
    internal static readonly JsonSerializerOptions WriteOptions = new(ProjectDataStore.WriteOptions)
    {
        Encoder = JavaScriptEncoder.UnsafeRelaxedJsonEscaping,
    };

    internal static bool IsSource(string section) => section is "Blueprints" or "CommonFunctions" or "General";

    internal static IEnumerable<(string Member, JsonObject Source)> Sources(string section, JsonObject data)
    {
        if (section is "Blueprints" or "CommonFunctions")
            yield return (string.Empty, data);
        if (section != "General" || data["members"] is not JsonObject members)
            yield break;
        foreach ((string key, JsonNode? member) in members)
            if (member is JsonObject value && value["_graph"] is JsonObject graph)
                yield return (key, graph);
    }

    internal static void Remove(string section, JsonObject data)
    {
        foreach ((_, JsonObject source) in Sources(section, data))
            source.Remove("compiledContent");
    }

    internal static void PreserveUnchanged(string section, JsonObject data, JsonObject saved)
    {
        Dictionary<string, JsonObject> previous = Sources(section, saved)
            .ToDictionary(pair => pair.Member, pair => pair.Source, StringComparer.Ordinal);
        foreach ((string member, JsonObject source) in Sources(section, data))
        {
            source.Remove("compiledContent");
            if (previous.TryGetValue(member, out JsonObject? original)
                && original["compiledContent"] is JsonObject { Count: 2 } content
                && isStringArray(content["lua"]) && isStringArray(content["meta"])
                && JsonNode.DeepEquals(semanticSource(section, source), semanticSource(section, original)))
                source["compiledContent"] = content.DeepClone();
        }
    }

    private static bool isStringArray(JsonNode? node) =>
        node is JsonArray { Count: > 0 } parts && parts.All(part =>
            part is JsonValue value && value.TryGetValue<string>(out _));

    internal static string InputHash(string section, JsonObject source) => Hash(semanticSource(section, source));

    internal static string GeneralHash(JsonObject data)
    {
        JsonObject copy = (JsonObject)data.DeepClone();
        foreach ((_, JsonObject graph) in Sources("General", copy))
            removeGeneratedAndLayout("General", graph);
        return Hash(copy);
    }

    internal static string Hash(JsonNode? data) =>
        Convert.ToHexStringLower(SHA256.HashData(JsonSerializer.SerializeToUtf8Bytes(data)));

    private static JsonObject semanticSource(string section, JsonObject data)
    {
        JsonObject source = (JsonObject)data.DeepClone();
        removeGeneratedAndLayout(section, source);
        return source;
    }

    private static void removeGeneratedAndLayout(string section, JsonObject source)
    {
        source.Remove("compiledContent");
        if (section != "General")
            source.Remove("type");
        JsonObject? graph = section == "Blueprints" ? source["graph"] as JsonObject : source;
        if (graph?["nodeGraph"] is not JsonObject events)
            return;
        foreach ((_, JsonNode? entry) in events)
            if (entry is JsonObject definition && definition["nodes"] is JsonArray nodes)
                foreach (JsonObject node in nodes.OfType<JsonObject>())
                    node.Remove("pos");
    }
}
