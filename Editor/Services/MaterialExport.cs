using Ludork.Models;
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;
using Document = Ludork.Services.EmbeddedContent.Document;

namespace Ludork.Services;

internal sealed class MaterialExport
{
    internal const string DefaultPath = RuntimeConstants.DefaultMaterialPath;
    internal sealed record Snapshot(string BuildId, SortedDictionary<string, string> Outputs);

    private readonly string projectPath;
    private readonly PreviewRuntimeSnapshot preview;
    private readonly Document[] documents;
    private readonly byte[]? defaultContent;
    private readonly Dictionary<string, byte[]?> writes = new(StringComparer.Ordinal);

    internal Snapshot Current { get; }

    internal MaterialExport(string projectPath, PreviewRuntimeSnapshot preview, Document[] documents)
    {
        this.projectPath = projectPath;
        this.preview = preview;
        this.documents = documents;
        if (!EditorPathSandbox.TryResolve(projectPath, DefaultPath, out string path, allowMissing: true)
            || Directory.Exists(path))
            throw new InvalidDataException("Invalid default material path: " + DefaultPath);
        defaultContent = File.Exists(path) ? File.ReadAllBytes(path) : null;
        SortedDictionary<string, string> outputs = new(StringComparer.Ordinal)
        {
            [DefaultPath] = defaultContent is null ? "missing" : Convert.ToHexStringLower(SHA256.HashData(defaultContent)),
        };
        foreach (Document document in documents)
        {
            if (!GameDataPath.TryGetMaterialKey(document.Path, out _))
                throw new InvalidDataException("Invalid material path: " + document.Path);
            outputs.Add(document.Path, document.Data["compiledContent"] is JsonObject content
                ? EmbeddedContent.Hash(content) : "missing");
        }
        Current = new Snapshot(preview.BuildId, outputs);
    }

    internal async Task<Snapshot> CompileAsync(IReadOnlyDictionary<string, string> inputs,
        IReadOnlyDictionary<string, string>? previousInputs, Snapshot? previous, EditorFileSaveBatch batch, CancellationToken token)
    {
        bool needsCompile(string path) => previous?.BuildId != Current.BuildId || Current.Outputs[path] == "missing"
            || previous.Outputs.GetValueOrDefault(path) != Current.Outputs[path];
        bool includeDefault = needsCompile(DefaultPath);
        Document[] pending = documents.Where(file => needsCompile(file.Path)
            || previousInputs?.GetValueOrDefault(file.Path) != inputs[file.Path]).OrderBy(file => file.Path, StringComparer.Ordinal).ToArray();
        if (!includeDefault && pending.Length == 0)
            return Current;

        Dictionary<string, JsonObject> materials = new(StringComparer.Ordinal);
        foreach (Document file in pending)
        {
            token.ThrowIfCancellationRequested();
            IReadOnlyList<string> errors = MaterialAssetSchema.Validate(file.Data, file.Key);
            if (errors.Count != 0)
                throw new AssetCompilationException(string.Join(Environment.NewLine, errors));
            materials.Add(file.Path, MaterialAssetSchema.EditableCopy(file.Data));
        }
        JsonObject results = await compileAsync(materials, includeDefault, token);
        SortedDictionary<string, string> updated = new(Current.Outputs, StringComparer.Ordinal);
        if (includeDefault)
        {
            JsonObject asset = new()
            {
                ["type"] = "material",
                ["version"] = 1,
                ["compiledContent"] = takeResult(results, DefaultPath),
            };
            byte[] content = EmbeddedContent.Serialize(asset, []);
            if (defaultContent is null || !defaultContent.AsSpan().SequenceEqual(content))
            {
                updated[DefaultPath] = Convert.ToHexStringLower(SHA256.HashData(content));
                writes.Add(DefaultPath, defaultContent);
                batch.Write(Path.Combine(projectPath, DefaultPath), content);
            }
        }
        foreach (Document file in pending)
        {
            token.ThrowIfCancellationRequested();
            JsonObject compiled = takeResult(results, file.Path);
            string hash = EmbeddedContent.Hash(compiled);
            if (hash == Current.Outputs[file.Path])
                continue;
            file.Data["compiledContent"] = compiled;
            updated[file.Path] = hash;
            writes.Add(file.Path, file.Content);
            batch.Write(Path.Combine(projectPath, file.Path), EmbeddedContent.Serialize(file.Data, file.Content));
        }
        if (results.Count != 0)
            throw new InvalidDataException("PreviewHost returned unexpected material programs.");
        return new Snapshot(Current.BuildId, updated);
    }

    internal bool CanWrite(ProjectExternalChangeService? externalChanges, CancellationToken token) =>
        EditorValidationBatch.RunFiles(writes.ToArray(), entry =>
            EmbeddedContent.CanWrite(projectPath, entry.Key, entry.Value, externalChanges), token).All(current => current);

    private async Task<JsonObject> compileAsync(Dictionary<string, JsonObject> materials, bool includeDefault, CancellationToken token)
    {
        ProcessStartInfo start = new(preview.HostPath)
        {
            WorkingDirectory = projectPath,
            UseShellExecute = false,
            CreateNoWindow = true,
            RedirectStandardInput = true,
            RedirectStandardOutput = true,
            RedirectStandardError = true,
            StandardInputEncoding = new UTF8Encoding(false),
            StandardOutputEncoding = Encoding.UTF8,
            StandardErrorEncoding = Encoding.UTF8,
        };
        start.ArgumentList.Add("--export-materials");
        string request = JsonSerializer.Serialize(new { materials, includeDefault });
        string? response = null;
        StringBuilder errors = new();
        ToolProcessResult result = await ToolProcessRunner.StreamAsync(start,
            (writer, cancellation) => writer.WriteLineAsync(request.AsMemory(), cancellation),
            line => response = line, line => errors.AppendLine(line), token);
        if (string.IsNullOrEmpty(response) || JsonNode.Parse(response) is not JsonObject reply)
            throw new InvalidDataException("Missing material export response. " + errors.ToString().Trim());
        if (reply["error"] is JsonValue error)
        {
            string detail = error.GetValue<string>();
            if (result.ExitCode == 0 && reply["materialPath"] is JsonValue path
                && path.TryGetValue(out string? source) && materials.ContainsKey(source))
                throw new AssetCompilationException(detail);
            throw new InvalidDataException(detail);
        }
        if (result.ExitCode != 0 || reply["materials"] is not JsonObject programs)
            throw new InvalidDataException("Material export failed. " + errors.ToString().Trim());
        return programs;
    }

    private static JsonObject takeResult(JsonObject results, string path)
    {
        if (!results.Remove(path, out JsonNode? node) || node is not JsonObject content
            || content["usesLocalPosition"] is not JsonValue flag || !flag.TryGetValue<bool>(out _)
            || content.ContainsKey("usesSpriteFrame") && (content["usesSpriteFrame"] is not JsonValue frame || !frame.TryGetValue<bool>(out _))
            || content["analysis"] is not JsonObject analysis || analysis["version"] is not JsonValue version
            || !version.TryGetValue<int>(out int analysisVersion) || analysisVersion != RuntimeConstants.MaterialAnalysisVersion
            || content["uniforms"] is not JsonObject uniforms)
            throw new InvalidDataException("Invalid material program: " + path);
        foreach (string stage in new[] { "vertex", "color", "transmission", "source" })
        {
            if (content[stage] is not JsonArray { Count: > 0 } lines
                || lines.Any(line => line is not JsonValue value || !value.TryGetValue(out string? text)
                    || text.Contains('\n') || text.Contains('\r'))
                || stage != "vertex" && uniforms[stage] is not JsonArray)
                throw new InvalidDataException($"Invalid material program: {path}.{stage}");
        }
        orderFields(content, "vertex", "usesLocalPosition", "usesSpriteFrame", "analysis", "uniforms", "source", "color", "transmission");
        orderFields(analysis, "version", "instructions", "outputs");
        if (analysis["instructions"] is JsonArray instructions)
            foreach (JsonObject instruction in instructions.OfType<JsonObject>())
                orderFields(instruction, "operation", "width", "parameter", "inputs", "time", "zero", "channels", "constant");
        orderFields(uniforms, "source", "color", "transmission");
        foreach (JsonArray bindings in uniforms.Select(entry => entry.Value).OfType<JsonArray>())
            foreach (JsonObject binding in bindings.OfType<JsonObject>())
                orderFields(binding, "name", "parameter", "type");
        return content;
    }

    private static void orderFields(JsonObject data, params ReadOnlySpan<string> fields)
    {
        int index = 0;
        foreach (string field in fields)
            if (data.Remove(field, out JsonNode? value))
                data.Insert(index++, field, value);
    }
}
