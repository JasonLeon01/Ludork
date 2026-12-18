using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.Encodings.Web;
using System.Text.Json;
using System.Text.Json.Nodes;

namespace Ludork.Services;

internal static class EmbeddedContent
{
    internal sealed record Document(string Section, string Key, string Path, JsonObject Data, byte[] Content);

    internal static readonly JsonSerializerOptions WriteOptions = new(ProjectDataStore.WriteOptions)
    {
        Encoder = JavaScriptEncoder.UnsafeRelaxedJsonEscaping,
    };

    internal static bool IsSource(string section) => section is "Materials" or "Blueprints" or "CommonFunctions" or "General";

    internal static IEnumerable<(string Member, JsonObject Source)> Sources(string section, JsonObject data)
    {
        if (section is "Materials" or "Blueprints" or "CommonFunctions")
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
        if (section == "Materials")
        {
            data.Remove("compiledContent");
            if (saved["compiledContent"] is JsonObject compiled && MaterialAssetSchema.ContentEquals(data, saved))
                data["compiledContent"] = compiled.DeepClone();
            return;
        }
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
        JsonObject source = section == "Materials" ? MaterialAssetSchema.EditableCopy(data) : (JsonObject)data.DeepClone();
        removeGeneratedAndLayout(section, source);
        return source;
    }

    private static void removeGeneratedAndLayout(string section, JsonObject source)
    {
        source.Remove("compiledContent");
        if (section != "General")
            source.Remove("type");
        if (section == "Materials")
        {
            source.Remove("editor");
            return;
        }
        JsonObject? graph = section == "Blueprints" ? source["graph"] as JsonObject : source;
        if (graph?["nodeGraph"] is not JsonObject events)
            return;
        foreach ((_, JsonNode? entry) in events)
            if (entry is JsonObject definition && definition["nodes"] is JsonArray nodes)
                foreach (JsonObject node in nodes.OfType<JsonObject>())
                    node.Remove("pos");
    }

    internal static bool CanWrite(string projectPath, string relative, byte[]? content, ProjectExternalChangeService? externalChanges)
    {
        if (!EditorPathSandbox.TryResolve(projectPath, relative, out string path, allowMissing: content is null))
            return false;
        return content is null ? !Path.Exists(path)
            : (externalChanges?.MatchesSavedFile(path, content) ?? true) && File.ReadAllBytes(path).AsSpan().SequenceEqual(content);
    }

    internal static byte[] Serialize(JsonObject data, ReadOnlySpan<byte> content)
    {
        int newline = content.IndexOf((byte)'\n');
        JsonSerializerOptions format = new(WriteOptions);
        if (newline >= 0 && newline + 1 < content.Length)
        {
            ReadOnlySpan<byte> line = content[(newline + 1)..];
            if (line[0] is (byte)' ' or (byte)'\t')
            {
                format.IndentCharacter = (char)line[0];
                format.IndentSize = Math.Clamp(line.IndexOfAnyExcept(line[0]), 1, 127);
            }
        }
        return Encoding.UTF8.GetBytes(data.ToJsonString(format) + "\n");
    }
}
