using Ludork.Models;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Runtime.ExceptionServices;
using System.Text.Json;
using System.Text.Json.Nodes;

namespace Ludork.Services;

public sealed partial class ProjectDataStore
{
    private readonly Dictionary<string, string> invalidLoadErrors = new(StringComparer.Ordinal);
    private readonly object invalidLoadLock = new();

    public bool HasBlueprintSchemaLoadErrors { get; private set; }

    public IReadOnlyDictionary<string, string> InvalidLoadErrors
    {
        get
        {
            lock (invalidLoadLock)
                return new Dictionary<string, string>(invalidLoadErrors, StringComparer.Ordinal);
        }
    }

    public IReadOnlyList<string> InvalidLoadDetails
    {
        get
        {
            lock (invalidLoadLock)
                return invalidLoadPaths.Select(path => invalidLoadErrors.TryGetValue(path, out string? error)
                    ? path + ": " + error : path).ToArray();
        }
    }

    internal void rejectDataFile(string path, string error)
    {
        lock (invalidLoadLock)
        {
            addInvalidLoadPath(path);
            invalidLoadErrors[Path.GetRelativePath(ProjectPath, path).Replace('\\', '/')] = error;
        }
    }

    private void clearRejectedDataFile(string path)
    {
        lock (invalidLoadLock)
        {
            string relative = Path.GetRelativePath(ProjectPath, path).Replace('\\', '/');
            foreach (string rejected in invalidLoadPaths.Where(candidate => candidate == relative
                         || candidate.StartsWith(relative + "/", StringComparison.Ordinal)).ToArray())
            {
                invalidLoadPaths.Remove(rejected);
                invalidLoadErrors.Remove(rejected);
            }
        }
    }

    private BlueprintClassResolver createBlueprintSchemaResolver(IReadOnlyDictionary<string, JsonObject>? blueprints = null)
    {
        LuaMetadataService metadata = new(ProjectPath, strictReads: true, loadCancellationToken, enums: Enums);
        return new BlueprintClassResolver(metadata, key => blueprints is null
            ? sections["Blueprints"].GetValueOrDefault(key)
            : blueprints.GetValueOrDefault(key));
    }

    private Dictionary<string, string> getBlueprintSchemaErrors(IReadOnlyDictionary<string, JsonObject> blueprints,
        InstancedSpriteValidation? sprites = null)
    {
        KeyValuePair<string, JsonObject>[] entries = blueprints.ToArray();
        ProjectEnumCatalog enums = GetProjectEnumCatalog();
        LuaValidationReadCache reads = new(ProjectPath, enums, loadCancellationToken);
        string?[] results = EditorValidationBatch.RunFiles(entries,
            () => new BlueprintValidationWorker(ProjectPath, blueprints, enums, reads, true),
            (worker, entry) =>
            {
                try
                {
                    ResolvedBlueprintClass resolved = worker.Resolver.ResolveBlueprint(entry.Value, entry.Key);
                    worker.Resolver.ValidateChildActors(resolved);
                    if (sprites?.Validate(resolved) is { Count: > 0 } errors)
                        return string.Join(Environment.NewLine, errors);
                    return null;
                }
                catch (Exception exception) when (exception is InvalidDataException or IOException or UnauthorizedAccessException)
                {
                    return exception.Message;
                }
            }, worker => worker.Dispose(), loadCancellationToken);
        Dictionary<string, string> errors = new(StringComparer.Ordinal);
        for (int index = 0; index < entries.Length; index++)
            if (results[index] is string error)
                errors[entries[index].Key] = error;
        return errors;
    }

    private BlueprintMapValidationInput captureBlueprintMap(string key, JsonObject? candidate = null)
    {
        JsonObject? data = candidate ?? sections["Maps"].GetValueOrDefault(key);
        return new BlueprintMapValidationInput(key, data, data is null ? Maps.getReadableMapDataPath(key) : string.Empty);
    }

    private Exception?[] validateBlueprintMaps(IReadOnlyDictionary<string, JsonObject> blueprints,
        IReadOnlyList<BlueprintMapValidationInput> inputs, InstancedSpriteValidation? sprites = null,
        IReadOnlySet<string>? affected = null)
    {
        ProjectEnumCatalog enums = GetProjectEnumCatalog();
        LuaValidationReadCache reads = new(ProjectPath, enums, loadCancellationToken);
        return EditorValidationBatch.RunFiles(inputs,
            () => new BlueprintValidationWorker(ProjectPath, blueprints, enums, reads, true),
            (worker, input) =>
            {
                try
                {
                    validateMapBlueprintData(input.Key, input.Data ?? readMapBlueprintData(input.Path), worker.Resolver, sprites, affected);
                    return null;
                }
                catch (Exception exception) when (exception is InvalidDataException or IOException or UnauthorizedAccessException or JsonException)
                {
                    return exception;
                }
            }, worker => worker.Dispose(), loadCancellationToken);
    }

    private static void throwFirstBlueprintMapError(IReadOnlyList<Exception?> errors)
    {
        if (errors.FirstOrDefault(error => error is not null) is Exception exception)
            ExceptionDispatchInfo.Capture(exception).Throw();
    }

    private sealed record BlueprintMapValidationInput(string Key, JsonObject? Data, string Path);

    private void rejectInvalidBlueprints()
    {
        Dictionary<string, JsonObject> blueprints = sections["Blueprints"].ToDictionary(
            entry => entry.Key, entry => entry.Value, StringComparer.Ordinal);
        Dictionary<string, string> errors = getBlueprintSchemaErrors(blueprints);
        HasBlueprintSchemaLoadErrors = errors.Count != 0;
        foreach ((string key, string error) in errors)
        {
            sections["Blueprints"].Remove(key);
            rejectDataFile(getSectionDataPath("Blueprints", key), error);
        }
    }

    private bool isReadableBlueprintData(string section, string key, JsonObject data,
        IReadOnlyDictionary<string, JsonObject> blueprints)
    {
        try
        {
            using BlueprintClassResolver resolver = createBlueprintSchemaResolver(blueprints);
            if (section == "Blueprints")
                resolver.ValidateChildActors(resolver.ResolveBlueprint(data, key));
            else if (section == "Maps")
                validateMapBlueprintData(key, data, resolver);
            return true;
        }
        catch (Exception exception) when (exception is InvalidDataException or IOException or UnauthorizedAccessException)
        {
            return false;
        }
    }

    internal IReadOnlyList<string> ValidateBlueprintSchemas(bool includeRejectedFiles = true)
    {
        List<string> errors = [];
        if (includeRejectedFiles)
        {
            lock (invalidLoadLock)
                errors.AddRange(invalidLoadPaths
                    .Where(path => path.StartsWith("Data/Blueprints/", StringComparison.Ordinal)
                        || path.StartsWith("Data/Maps/", StringComparison.Ordinal))
                    .Select(path => path + ": " + invalidLoadErrors.GetValueOrDefault(path, "The data file could not be loaded.")));
        }
        Dictionary<string, JsonObject> blueprints = sections["Blueprints"].ToDictionary(
            entry => entry.Key, entry => entry.Value, StringComparer.Ordinal);
        InstancedSpriteValidation sprites = new(this);
        foreach ((string key, string error) in getBlueprintSchemaErrors(blueprints, sprites))
            errors.Add($"Data/Blueprints/{key}.json: {error}");
        BlueprintMapValidationInput[] maps = getBlueprintMapKeys().Select(key => captureBlueprintMap(key)).ToArray();
        Exception?[] mapErrors = validateBlueprintMaps(blueprints, maps, sprites);
        for (int index = 0; index < maps.Length; index++)
            if (mapErrors[index] is Exception exception)
                errors.Add($"Data/Maps/{maps[index].Key}.json: {exception.Message}");
        return errors;
    }

    private IEnumerable<string> getBlueprintMapKeys()
    {
        return sections["Maps"].Keys.Concat(Maps.getMapCatalogEntries()
                .Where(entry => entry.Kind != MapCatalogEntryKind.WorldMap).Select(entry => entry.Key))
            .Distinct(StringComparer.Ordinal).OrderBy(key => key, StringComparer.Ordinal);
    }

    internal void ValidateBlueprintDependents(string key, JsonObject candidate, IReadOnlySet<string>? affected,
        InstancedSpriteValidation? sprites, bool lostActorBase)
    {
        Dictionary<string, JsonObject> blueprints = sections["Blueprints"].ToDictionary(
            entry => entry.Key, entry => entry.Value, StringComparer.Ordinal);
        blueprints[key] = candidate;
        if (lostActorBase)
            validateBlueprintCandidates(blueprints, sprites);
        BlueprintMapValidationInput[] maps = getBlueprintMapKeys().Select(mapKey => captureBlueprintMap(mapKey)).ToArray();
        throwFirstBlueprintMapError(validateBlueprintMaps(blueprints, maps, sprites, affected));
    }

    private void validateBlueprintCandidates(IReadOnlyDictionary<string, JsonObject> blueprints, InstancedSpriteValidation? sprites)
    {
        Dictionary<string, string> errors = getBlueprintSchemaErrors(blueprints, sprites);
        if (errors.Count != 0)
            throw new InvalidDataException(string.Join(Environment.NewLine,
                errors.Select(entry => $"Data/Blueprints/{entry.Key}.json: {entry.Value}")));
    }

    internal bool tryValidateMapBlueprintData(string path, JsonObject map)
    {
        try
        {
            using BlueprintClassResolver resolver = createBlueprintSchemaResolver();
            validateMapBlueprintData(getDataKey(path) ?? path, map, resolver);
            return true;
        }
        catch (Exception exception) when (exception is InvalidDataException or IOException or UnauthorizedAccessException)
        {
            HasBlueprintSchemaLoadErrors = true;
            rejectDataFile(path, exception.Message);
            return false;
        }
    }

    internal Dictionary<string, string> getLoadedMapBlueprintErrors(
        IEnumerable<(string Key, JsonObject? Data)> maps, InstancedSpriteValidation? sprites = null)
    {
        BlueprintMapValidationInput[] inputs = maps.Where(map => map.Data is not null)
            .Select(map => new BlueprintMapValidationInput(map.Key, map.Data, string.Empty)).ToArray();
        if (inputs.Length == 0)
            return new(StringComparer.Ordinal);
        Dictionary<string, JsonObject> blueprints = sections["Blueprints"].ToDictionary(
            entry => entry.Key, entry => entry.Value, StringComparer.Ordinal);
        Exception?[] errors = validateBlueprintMaps(blueprints, inputs, sprites);
        Dictionary<string, string> result = new(StringComparer.Ordinal);
        for (int index = 0; index < inputs.Length; index++)
            if (errors[index] is Exception exception)
                result[inputs[index].Key] = exception.Message;
        HasBlueprintSchemaLoadErrors |= result.Count != 0;
        return result;
    }

    private static JsonObject readMapBlueprintData(string path)
    {
        using FileStream stream = File.OpenRead(path);
        using JsonDocument document = JsonDocument.Parse(stream);
        return projectMapBlueprintData(document.RootElement);
    }

    internal static JsonObject projectMapBlueprintData(JsonElement root)
    {
        if (root.ValueKind != JsonValueKind.Object)
            throw new InvalidDataException("Map data must be an object");
        JsonObject data = [];
        if (root.TryGetProperty("actors", out JsonElement actors))
            data["actors"] = JsonNode.Parse(actors.GetRawText());
        if (root.TryGetProperty("BPClassVarChanged", out JsonElement overrides))
            data["BPClassVarChanged"] = JsonNode.Parse(overrides.GetRawText());
        if (root.TryGetProperty("layers", out JsonElement layers) && layers.ValueKind == JsonValueKind.Object)
        {
            JsonObject projectedLayers = [];
            foreach (JsonProperty layer in layers.EnumerateObject())
            {
                if (layer.Value.ValueKind == JsonValueKind.Object
                    && layer.Value.TryGetProperty("actors", out JsonElement layerActors))
                {
                    projectedLayers[layer.Name] = new JsonObject
                    {
                        ["actors"] = JsonNode.Parse(layerActors.GetRawText()),
                    };
                }
            }
            data["layers"] = projectedLayers;
        }
        return data;
    }

    private static void validateMapBlueprintData(string key, JsonObject map, BlueprintClassResolver resolver,
        InstancedSpriteValidation? sprites = null, IReadOnlySet<string>? affected = null)
    {
        using IDisposable metadataRead = resolver.BeginBatch();
        JsonObject? overrides = map["BPClassVarChanged"] as JsonObject;
        if (map.ContainsKey("BPClassVarChanged") && overrides is null)
            throw new InvalidDataException($"Maps/{key}.BPClassVarChanged must be an object");
        HashSet<string> actorTags = new(StringComparer.Ordinal);
        foreach (MapDataService.MapActorCollection collection in WorldDataService.enumerateActorCollections(map))
        {
            foreach (JsonObject actor in collection.Actors.OfType<JsonObject>())
            {
                string tag = JsonScalar.String(actor, "tag", string.Empty);
                string? reference = JsonScalar.String(actor["bp"]);
                actorTags.Add(tag);
                JsonNode? values = overrides?[tag];
                if (overrides?.ContainsKey(tag) == true && values is not JsonObject)
                    throw new InvalidDataException($"Maps/{key}.BPClassVarChanged.{tag} must be an object");
                if (string.IsNullOrWhiteSpace(reference))
                    throw new InvalidDataException($"Maps/{key}.actors.{tag}.bp must be a class reference");
                if (affected is not null && (values is null || !BlueprintReference.IsReference(reference)
                    || !affected.Contains(BlueprintReference.NormalizeKey(reference))))
                    continue;
                try
                {
                    ResolvedBlueprintClass resolved = resolver.Resolve(reference, values as JsonObject);
                    if (values?["componentOverrides"] is JsonObject componentOverrides)
                        resolver.ValidateMapComponents(resolved, componentOverrides, sprites);
                }
                catch (InvalidDataException exception)
                {
                    throw new InvalidDataException($"Maps/{key}.actors.{tag}: {exception.Message}", exception);
                }
            }
        }
        if (overrides is null)
            return;
        foreach (string tag in overrides.Select(entry => entry.Key))
            if (!actorTags.Contains(tag))
                throw new InvalidDataException($"Maps/{key}.BPClassVarChanged.{tag} has no matching actor");
    }

    private void validateExternalBlueprintChanges(IDictionary<(string Section, string Key), JsonObject?> changes)
    {
        if (!changes.Keys.Any(location => location.Section is "Blueprints" or "Maps"))
            return;
        List<(string Path, string Section, string Key)> rejected = [];
        foreach (string path in InvalidLoadPaths)
        {
            string absolutePath = Path.Combine(ProjectPath, path);
            if (!tryGetDataLocation(absolutePath, out string section, out string relative) || section is not ("Blueprints" or "Maps"))
                continue;
            string key = normalizeJsonKey(relative);
            if (!changes.ContainsKey((section, key)))
                rejected.Add((absolutePath, section, key));
        }
        JsonObject?[] recovered = EditorValidationBatch.RunFiles(rejected,
            input => File.Exists(input.Path) ? readExternalDataFile(input.Path, input.Section) : null,
            loadCancellationToken);
        for (int index = 0; index < rejected.Count; index++)
            if (recovered[index] is JsonObject data)
                changes.TryAdd((rejected[index].Section, rejected[index].Key), data);
        Dictionary<string, JsonObject> blueprints = sections["Blueprints"].ToDictionary(
            entry => entry.Key, entry => entry.Value, StringComparer.Ordinal);
        foreach (KeyValuePair<(string Section, string Key), JsonObject?> change in changes)
        {
            if (change.Key.Section != "Blueprints")
                continue;
            if (change.Value is JsonObject data)
                blueprints[change.Key.Key] = data;
            else
                blueprints.Remove(change.Key.Key);
        }
        foreach ((string key, string error) in getBlueprintSchemaErrors(blueprints))
        {
            changes[("Blueprints", key)] = null;
            rejectDataFile(getSectionDataPath("Blueprints", key), error);
            blueprints.Remove(key);
        }
        string[] mapKeys = getBlueprintMapKeys().Concat(changes.Keys
                .Where(location => location.Section == "Maps").Select(location => location.Key))
            .Distinct(StringComparer.Ordinal).ToArray();
        List<BlueprintMapValidationInput> maps = [];
        foreach (string key in mapKeys)
        {
            if (changes.TryGetValue(("Maps", key), out JsonObject? changed) && changed is null)
                continue;
            maps.Add(captureBlueprintMap(key, changed));
        }
        Exception?[] mapErrors = validateBlueprintMaps(blueprints, maps);
        for (int index = 0; index < maps.Count; index++)
        {
            if (mapErrors[index] is Exception exception)
            {
                string key = maps[index].Key;
                changes[("Maps", key)] = null;
                rejectDataFile(getSectionDataPath("Maps", key), exception.Message);
            }
        }
        foreach (KeyValuePair<(string Section, string Key), JsonObject?> change in changes)
            if (change.Value is not null && change.Key.Section is "Blueprints" or "Maps")
                clearRejectedDataFile(getSectionDataPath(change.Key.Section, change.Key.Key));
    }

    private void validateBlueprintResourceChanges(
        IReadOnlyDictionary<EditorDocument, (string Key, JsonObject Data)> changes,
        bool restoring = false, bool componentHistory = false)
    {
        bool blueprintChanged = changes.Keys.Any(document => document.Section == "Blueprints");
        if (!blueprintChanged && !changes.Keys.Any(document => document.Section == "Maps"))
            return;
        Dictionary<string, JsonObject> blueprints = sections["Blueprints"].ToDictionary(
            entry => entry.Key, entry => entry.Value, StringComparer.Ordinal);
        Dictionary<string, BlueprintMapValidationInput> maps = new(StringComparer.Ordinal);
        HashSet<string> removedMapKeys = new(StringComparer.Ordinal);
        foreach (KeyValuePair<EditorDocument, (string Key, JsonObject Data)> change in changes)
        {
            if (change.Key.Section == "Blueprints")
            {
                blueprints.Remove(change.Key.Key);
                blueprints[change.Value.Key] = change.Value.Data;
            }
            else if (change.Key.Section == "Maps")
            {
                removedMapKeys.Add(change.Key.Key);
                maps[change.Value.Key] = captureBlueprintMap(change.Value.Key, change.Value.Data);
            }
        }
        InstancedSpriteValidation? sprites = restoring ? new InstancedSpriteValidation(this) : null;
        if (blueprintChanged)
        {
            validateBlueprintCandidates(blueprints, sprites);
            BlueprintMapValidationInput[] existing = getBlueprintMapKeys().Where(key => !removedMapKeys.Contains(key))
                .Select(key => captureBlueprintMap(key)).ToArray();
            BlueprintMapValidationInput[] prepared = EditorValidationBatch.RunFiles(existing,
                input => input with { Data = input.Data ?? readMapBlueprintData(input.Path) }, loadCancellationToken);
            foreach (BlueprintMapValidationInput input in prepared)
                maps.TryAdd(input.Key, input);
        }
        throwFirstBlueprintMapError(validateBlueprintMaps(blueprints, maps.Values.ToArray(), sprites));
        if (componentHistory)
        {
            using BlueprintClassResolver resolver = new(Metadata, key => blueprints.GetValueOrDefault(key));
            DocumentReferenceScanner scanner = new(Metadata, resolver, GetProjectEnumCatalog);
            foreach ((EditorDocument document, (string key, JsonObject data)) in changes)
                validateHistoryReferences(scanner.Scan(document.Section, key, data));
        }
    }
}
