using Ludork.Models;
using MoonSharp.Interpreter;
using System;
using System.Collections.Generic;
using System.ComponentModel;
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

internal sealed class BlueprintExport
{
    internal sealed record Snapshot(
        SortedDictionary<string, string> Inputs,
        SortedDictionary<string, string> Dependencies,
        SortedDictionary<string, string> Outputs,
        string? DebugHash = null);

    private sealed record Unit(Document File, string Id, string Key, JsonObject Source)
    {
        internal string Graph => File.Section + "/" + Key;
    }

    private readonly string projectPath;
    private readonly IReadOnlyDictionary<string, JsonObject> blueprints;
    private readonly InstancedSpriteValidation sprites;
    private readonly Dictionary<string, Unit> units = new(StringComparer.Ordinal);
    private readonly SortedDictionary<string, string> inputs = new(StringComparer.Ordinal);
    private readonly SortedDictionary<string, string> outputs = new(StringComparer.Ordinal);
    private readonly SortedDictionary<string, string> dependencies = new(StringComparer.Ordinal);
    private readonly HashSet<Document> writes = [];
    private BlueprintDebugCache? debugCache;

    internal BlueprintExport(string projectPath, Document[] documents, IReadOnlyDictionary<string, JsonObject> blueprints,
        IReadOnlyDictionary<string, JsonObject> materials)
    {
        this.projectPath = projectPath;
        this.blueprints = blueprints;
        sprites = new InstancedSpriteValidation(projectPath, materials);
        foreach (Document file in documents)
        {
            foreach ((string member, JsonObject source) in EmbeddedContent.Sources(file.Section, file.Data))
            {
                string id = file.Section == "General" ? file.Path + "#" + member : file.Path;
                string key = file.Section == "General" ? BlueprintDebugGraph.MemberKey(file.Key, member) : file.Key;
                Unit unit = new(file, id, key, source);
                units.Add(id, unit);
                inputs.Add(id, EmbeddedContent.InputHash(file.Section, source));
                outputs.Add(id, source["compiledContent"] is JsonObject content ? EmbeddedContent.Hash(content) : "missing");
            }
        }
    }

    internal bool HasModifiedOutputs(Snapshot previous) => outputs.Any(pair =>
        previous.Outputs.TryGetValue(pair.Key, out string? hash) && hash != pair.Value);

    internal static bool IsScriptDependency(string path) => path.EndsWith(RuntimeConstants.MetadataSourceSuffix, StringComparison.Ordinal)
        || path.StartsWith("Scripts/Enums/", StringComparison.Ordinal) && path.EndsWith(RuntimeConstants.LuaSourceExtension, StringComparison.Ordinal)
        || path.StartsWith("Scripts/stub/", StringComparison.Ordinal) && path.EndsWith(".d.lua", StringComparison.Ordinal);

    internal Snapshot Capture(IEnumerable<string> generatedPaths, CancellationToken token)
    {
        if (units.Count != 0)
        {
            HashSet<string> generated = generatedPaths.ToHashSet(StringComparer.OrdinalIgnoreCase);
            string scripts = Path.Combine(projectPath, RuntimeConstants.ScriptGroup);
            if (!EditorPathSandbox.TryResolve(projectPath, scripts, out _))
                throw new InvalidDataException("Missing or invalid Scripts directory: " + scripts);
            HashSet<string> castScripts = units.Values.SelectMany(unit => BlueprintCastCatalog.Targets(unit.Source))
                .Where(target => !BlueprintReference.IsReference(target)).Select(target => BlueprintCastCatalog.ScriptPath(LuaTypeReference.Parse(target)))
                .OfType<string>().ToHashSet(StringComparer.Ordinal);
            List<string> paths = [];
            collect(scripts);
            string[] hashes = EditorValidationBatch.RunFiles(paths, path =>
            {
                if (!IsScriptDependency(path))
                    return "present";
                using FileStream file = File.OpenRead(Path.Combine(projectPath, path));
                return Convert.ToHexStringLower(SHA256.HashData(file));
            }, token);
            for (int index = 0; index < paths.Count; index++)
                dependencies.Add(paths[index], hashes[index]);

            void collect(string directory)
            {
                token.ThrowIfCancellationRequested();
                foreach (string entry in Directory.EnumerateFileSystemEntries(directory))
                {
                    if (EditorPathSandbox.IsLink(entry))
                        throw new InvalidDataException("Blueprint export paths must not contain symbolic links: " + entry);
                    if (Directory.Exists(entry))
                    {
                        collect(entry);
                        continue;
                    }
                    string relative = Path.GetRelativePath(projectPath, entry).Replace('\\', '/');
                    if (!generated.Contains(relative) && (IsScriptDependency(relative) || castScripts.Contains(relative)
                        || relative.StartsWith(RuntimeConstants.MixinScriptPathPrefix, StringComparison.Ordinal) && relative.EndsWith(RuntimeConstants.LuaSourceExtension, StringComparison.Ordinal)))
                        paths.Add(relative);
                }
            }
        }
        return new Snapshot(inputs, dependencies, outputs);
    }

    internal async Task<Snapshot> CompileAsync(GeneralDataExport general, Snapshot? previous,
        EditorFileSaveBatch batch, CancellationToken token)
    {
        LuaValidationReadCache reads = new(projectPath, general.Catalog, token);
        IReadOnlyList<string> errors = GeneralDataSchemaValidation.Validate(general.General, reads.CreateEnums);
        if (errors.Count != 0)
            throw new AssetCompilationException(string.Join(Environment.NewLine, errors));
        HashSet<string> changed = dependencies.Keys.Concat(previous?.Dependencies.Keys ?? Enumerable.Empty<string>())
            .Where(path => previous?.Dependencies.GetValueOrDefault(path) != dependencies.GetValueOrDefault(path))
            .ToHashSet(StringComparer.Ordinal);
        bool all = previous is null || changed.Any(path => !path.StartsWith(RuntimeConstants.MixinScriptPathPrefix, StringComparison.Ordinal));
        debugCache = new BlueprintDebugCache(projectPath, previous?.DebugHash);
        Unit[] pending = units.Values.Where(unit => all || !debugCache.Programs.ContainsKey(unit.Graph) || outputs[unit.Id] == "missing"
            || previous!.Outputs.GetValueOrDefault(unit.Id) != outputs[unit.Id]
            || inputsChanged(unit, previous, changed)).OrderBy(unit => unit.Id, StringComparer.Ordinal).ToArray();
        Unit[] cachedBlueprints = units.Values.Except(pending).Where(unit => unit.File.Section == "Blueprints").ToArray();
        string[] invalidSprites = EditorValidationBatch.RunFiles(cachedBlueprints,
            () => new BlueprintValidationWorker(projectPath, blueprints, general.Catalog, reads),
            (worker, unit) => sprites.Validate(worker.Resolver.Resolve(BlueprintReference.ToReference(unit.Key)), unit.Id + "."),
            worker => worker.Dispose(), token).SelectMany(messages => messages).ToArray();
        if (invalidSprites.Length != 0)
            throw new AssetCompilationException(string.Join(Environment.NewLine, invalidSprites));
        if (pending.Length == 0)
            return new Snapshot(inputs, dependencies, outputs, debugCache.Stage(units.Values.Select(unit => unit.Graph), batch));

        BlueprintLuaCompiler.Output[] compiled = EditorValidationBatch.Run(pending,
            () => new BlueprintValidationWorker(projectPath, blueprints, general.Catalog, reads, generalData: general.General),
            (worker, unit) =>
            {
                try
                {
                    return BlueprintLuaCompiler.Compile(unit.File.Section, unit.Key, unit.Source, worker, sprites);
                }
                catch (Exception exception) when (exception is InvalidDataException or InterpreterException
                    or InvalidOperationException or ArgumentException or KeyNotFoundException or JsonException)
                {
                    throw new AssetCompilationException(unit.Id + ": " + exception.Message);
                }
            }, worker => worker.Dispose(), token);

        string executable = OperatingSystem.IsWindows() ? "luac.exe" : "luac";
        string luac = EditorRuntimePaths.FindBuildTool(executable) ?? EditorRuntimePaths.FindFile(".tools", "Lua", executable)
            ?? throw new FileNotFoundException("The editor Lua compiler was not found: " + executable);
        (string Id, string Lua)[] chunks = pending.SelectMany((unit, index) => validationChunks(unit.Id, compiled[index])).ToArray();
        await EditorValidationBatch.ForEachFileAsync(chunks, (chunk, cancellation) =>
            validateAsync(luac, chunk.Id, chunk.Lua, cancellation), token);

        SortedDictionary<string, string> updated = new(outputs, StringComparer.Ordinal);
        for (int index = 0; index < pending.Length; index++)
        {
            Unit unit = pending[index];
            debugCache.Programs[unit.Graph] = compiled[index].Debug;
            if (JsonNode.DeepEquals(unit.Source["compiledContent"], compiled[index].Content))
                continue;
            unit.Source["compiledContent"] = compiled[index].Content;
            updated[unit.Id] = EmbeddedContent.Hash(compiled[index].Content);
            writes.Add(unit.File);
        }
        foreach (Document file in writes.OrderBy(file => file.Path, StringComparer.Ordinal))
            batch.Write(Path.Combine(projectPath, file.Path), EmbeddedContent.Serialize(file.Data, file.Content));
        return new Snapshot(inputs, dependencies, updated, debugCache.Stage(units.Values.Select(unit => unit.Graph), batch));
    }

    internal bool CanWrite(ProjectExternalChangeService? externalChanges, CancellationToken token) =>
        debugCache is not null && debugCache.CanWrite() && EditorValidationBatch.RunFiles(writes.ToArray(), file =>
            EmbeddedContent.CanWrite(projectPath, file.Path, file.Content, externalChanges), token).All(current => current);

    private bool inputsChanged(Unit unit, Snapshot previous, HashSet<string> changed)
    {
        if (definitionChanged(unit, previous, changed))
            return true;
        foreach (string target in BlueprintCastCatalog.Targets(unit.Source).Where(BlueprintReference.IsReference).Distinct(StringComparer.Ordinal))
        {
            string id = "Data/Blueprints/" + BlueprintReference.NormalizeKey(target) + ".json";
            if (!units.TryGetValue(id, out Unit? dependency) || definitionChanged(dependency, previous, changed))
                return true;
        }
        return false;
    }

    private bool definitionChanged(Unit unit, Snapshot previous, HashSet<string> changed)
    {
        HashSet<string> visited = new(StringComparer.Ordinal);
        while (visited.Add(unit.Id))
        {
            if (previous.Inputs.GetValueOrDefault(unit.Id) != inputs[unit.Id])
                return true;
            if (unit.File.Section != "Blueprints")
                return false;
            if (changed.Count != 0 && unit.Source["attrs"] is JsonObject attrs
                && attrs["scriptPath"] is JsonValue script && script.TryGetValue(out string? localPath))
            {
                string path;
                try
                {
                    path = ScriptMixinPaths.Normalize(localPath);
                }
                catch (InvalidDataException)
                {
                    return true;
                }
                if (path.Length != 0 && (changed.Contains(RuntimeConstants.MixinScriptPathPrefix + path)
                    || changed.Contains(RuntimeConstants.MixinScriptPathPrefix + path[..^RuntimeConstants.LuaSourceExtension.Length] + RuntimeConstants.MetadataSourceSuffix)))
                    return true;
            }
            if (unit.Source["parent"] is not JsonValue parent || !parent.TryGetValue(out string? reference)
                || !BlueprintReference.IsReference(reference))
                return false;
            string parentId = "Data/Blueprints/" + BlueprintReference.NormalizeKey(reference) + ".json";
            if (!units.TryGetValue(parentId, out Unit? ancestor))
                return true;
            unit = ancestor;
        }
        return true;
    }

    private static IEnumerable<(string Id, string Lua)> validationChunks(string id, BlueprintLuaCompiler.Output compiled)
    {
        yield return (id + ".lua", compiled.Lua);
        yield return (id + ".meta", compiled.Meta);
        if (compiled.Debug.Source != compiled.Lua)
            yield return (id + ".debug.lua", compiled.Debug.Source);
    }

    private static async ValueTask validateAsync(string luac, string id, string lua, CancellationToken token)
    {
        ProcessStartInfo start = new(luac)
        {
            CreateNoWindow = true,
            UseShellExecute = false,
            RedirectStandardInput = true,
            RedirectStandardOutput = true,
            RedirectStandardError = true,
            StandardInputEncoding = new UTF8Encoding(false),
        };
        start.ArgumentList.Add("-p");
        start.ArgumentList.Add("-");
        StringBuilder errors = new();
        try
        {
            ToolProcessResult result = await ToolProcessRunner.StreamAsync(start,
                (writer, cancellation) => writer.WriteAsync(lua.AsMemory(), cancellation), _ => { },
                line => errors.AppendLine(line), token);
            if (result.ExitCode != 0)
                throw new AssetCompilationException(id + ": " + errors.ToString().Trim());
        }
        catch (Exception exception) when (exception is Win32Exception or IOException)
        {
            throw new AssetCompilationException(id + ": " + (errors.Length == 0 ? exception.Message : errors.ToString().Trim()));
        }
    }
}
