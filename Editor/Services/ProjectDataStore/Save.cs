using Ludork.Models;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Threading.Tasks;

namespace Ludork.Services;

public sealed partial class ProjectDataStore
{
    public SaveResult SaveAllModified() => SaveAllModified(false);

    internal IReadOnlyDictionary<string, JsonObject> GeneralSaveData => sections["General"];

    internal SaveResult SaveAllModified(bool schemasValidated, IProgress<EditorOperationProgress>? progress = null,
        Func<bool>? canWrite = null)
    {
        BreakHistoryGesture();
        CompleteDocumentChanges();
        if (!schemasValidated)
        {
            IReadOnlyList<string> blueprintErrors = ValidateBlueprintSchemas();
            if (blueprintErrors.Count != 0)
                return new SaveResult(false, string.Join(Environment.NewLine, blueprintErrors));
            ProjectEnumCatalog catalog = GetProjectEnumCatalog();
            LuaValidationReadCache reads = new(ProjectPath, catalog);
            IReadOnlyList<string> errors = GeneralDataSchemaValidation.Validate(sections["General"],
                reads.CreateEnums);
            if (errors.Count != 0)
                return new SaveResult(false, string.Join(Environment.NewLine, errors));
        }
        IReadOnlyList<string> pathErrors = validateGameAssetPaths();
        if (pathErrors.Count != 0)
            return new SaveResult(false, string.Join(Environment.NewLine, pathErrors));
        WorldMapMutationResult worldValidation = Worlds.ValidateAllWorldMaps();
        if (!worldValidation.Success)
            return new SaveResult(false, worldValidation.Details);
        EditorDocument[] modified = Documents.ModifiedDocuments
            .Where(document => sections.ContainsKey(document.Section)).ToArray();
        EditorDocument[] movedAssets = Documents.ModifiedDocuments
            .Where(document => document.Section == ProjectAssetPaths.Section).ToArray();
        EditorFileSaveBatch batch = new();
        ProjectAssetPathInputs assetInputs;
        Dictionary<Guid, JsonObject?> savedSources;
        try
        {
            AssetPaths.AddToSaveBatch(batch);
            assetInputs = AssetPaths.CaptureInputs();
            EditorDocument[] sources = modified.Where(document => BlueprintContent.IsSource(document.Section)
                && document.Exists && document.SavedState.InternalData is not null && document.SavedPath == document.Path).ToArray();
            savedSources = EditorValidationBatch.RunFiles(sources, document =>
                (document.Id, Data: File.Exists(document.Path) ? ProjectLoadFile.ParseObject(File.ReadAllBytes(document.Path)) : null))
                .ToDictionary(pair => pair.Id, pair => pair.Data);
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException or JsonException)
        {
            return new SaveResult(false, exception.Message);
        }
        List<(string Source, string Destination)> worldMoves = [];
        foreach (EditorDocument document in modified.Where(document => document.Section == "WorldMaps"))
        {
            if (document.SavedState.InternalData is not null && document.Path != document.SavedState.Path)
            {
                string source = Path.GetDirectoryName(document.SavedState.Path)!;
                string destination = Path.GetDirectoryName(document.Path)!;
                worldMoves.Add((source, destination));
                batch.MoveDirectory(source, destination);
            }
        }
        int generated = 0;
        foreach (EditorDocument document in modified)
        {
            progress?.Report(new EditorOperationProgress("EDIT_OPERATION_GENERATING", document.Path, generated++, modified.Length));
            IReadOnlyDictionary<string, byte[]> outputs = savedSources.TryGetValue(document.Id, out JsonObject? saved)
                ? SerializeDocument(document, saved) : document.PrepareSave();
            foreach (KeyValuePair<string, byte[]> output in outputs)
                batch.Write(output.Key, output.Value);
            if (document.SavedState.InternalData is not null)
            {
                string savedPath = document.SavedPath;
                foreach ((string source, string destination) in worldMoves)
                {
                    if (!isDocumentInsidePath(document.SavedPath, source))
                        continue;
                    savedPath = Path.Combine(destination, Path.GetRelativePath(source, document.SavedPath));
                    break;
                }
                if (document.IsDeleted || savedPath != document.Path)
                    batch.Delete(savedPath);
            }
        }
        MapOrder.AddToSaveBatch(batch);
        SaveResult result = batch.Execute(progress, canWrite: () =>
        {
            assetInputs.Validate();
            return canWrite?.Invoke() ?? true;
        });
        if (!result.Success)
            return result;
        using EditorDocumentNotificationBatch notifications = Documents.BeginNotificationBatch();
        foreach (EditorDocument document in modified)
            originData[document.SavedState.Section].Remove(document.SavedState.Key);
        foreach (EditorDocument document in modified)
        {
            if (document.CaptureState().InternalData is JsonObject data)
                originData[document.Section][document.Key] = data;
            MarkDocumentSaved(document.Section, document.Key);
            if (document.Section == "Maps" && document.InternalData is JsonObject map)
                Maps.updateLoadedMapMetadata(document.Key, map, document.Path);
        }
        foreach (EditorDocument document in movedAssets)
            Documents.MarkSaved(document);
        originData["MapCatalog"] = sections["MapCatalog"].ToDictionary(
            pair => pair.Key, pair => (JsonObject)pair.Value.DeepClone(), StringComparer.Ordinal);
        Worlds.ClearPendingDirectoryMoves();
        MapOrder.MarkSaved();
        refreshModifiedState();
        notifications.Commit();
        DataSaved?.Invoke(this, EventArgs.Empty);
        return new SaveResult(true, string.Join(Environment.NewLine,
            modified.Concat(movedAssets).Select(document => document.Path).Append(result.Details).Where(value => !string.IsNullOrEmpty(value))));
    }

    internal async Task CompleteOperationSaveAsync(
        ProjectDataStore savedStore,
        IReadOnlyList<EditorDocument> savedDocuments,
        IProgress<EditorOperationProgress>? progress)
    {
        Dictionary<Guid, EditorDocumentState> states = savedStore.Documents.All
            .ToDictionary(document => document.Id, document => document.SavedState);
        using EditorDocumentNotificationBatch notifications = Documents.BeginNotificationBatch();
        foreach (EditorDocument document in savedDocuments)
            if (document.Section != ProjectAssetPaths.Section)
                originData[document.SavedState.Section].Remove(document.SavedState.Key);
        EditorUiBatch batch = new();
        int completed = 0;
        foreach (EditorDocument document in savedDocuments)
        {
            EditorDocumentState state = states[document.Id];
            progress?.Report(new EditorOperationProgress("EDIT_OPERATION_APPLYING", state.Path, completed++, savedDocuments.Count));
            if (state.Section != ProjectAssetPaths.Section
                && savedStore.originData[state.Section].TryGetValue(state.Key, out JsonObject? data))
                originData[state.Section][state.Key] = data;
            Documents.MarkSaved(document, state);
            if (document.Section == "Maps" && document.InternalData is JsonObject map)
                Maps.updateLoadedMapMetadata(document.Key, map, state.Path);
            await batch.YieldIfNeededAsync();
        }
        originData["MapCatalog"] = savedStore.originData["MapCatalog"];
        Worlds.ClearPendingDirectoryMoves();
        foreach (EditorDocument world in Documents.All.Where(document => document.Section == "WorldMaps"))
            if (world.SavedState.InternalData is not null && world.SavedPath != world.Path)
                Worlds.UpdatePendingDirectoryMove(world.Key, world.Key, Path.GetDirectoryName(world.SavedPath));
        MapOrder.CompleteSave(savedStore.MapOrder);
        refreshModifiedState();
        notifications.Commit();
        DataSaved?.Invoke(this, EventArgs.Empty);
    }

    internal IReadOnlyDictionary<string, byte[]> SerializeDocument(EditorDocument document, JsonObject? saved = null)
    {
        if (document.InternalData is not JsonObject data)
            return new Dictionary<string, byte[]>();
        JsonObject payload = document.Section == "Subtitles"
            ? SubtitleAssetSchema.SortSections(data) : (JsonObject)data.DeepClone();
        if (document.Section == "Tilesets" && payload["materials"] is JsonObject materials)
            payload["materials"] = new JsonObject(materials.OrderBy(pair => int.TryParse(pair.Key, out int index) ? index : int.MaxValue)
                .Select(pair => new KeyValuePair<string, JsonNode?>(pair.Key, pair.Value?.DeepClone())));
        EditorDocumentCollection section = sections[document.Section];
        if (section.WriteType && section.ExpectedType is not null)
            payload["type"] = section.ExpectedType;
        if (saved is not null)
            BlueprintContent.PreserveUnchanged(document.Section, payload, saved);
        else
            BlueprintContent.Remove(document.Section, payload);
        return new Dictionary<string, byte[]>
        {
            [document.Path] = Encoding.UTF8.GetBytes(payload.ToJsonString(
                BlueprintContent.Sources(document.Section, payload).Any(pair => pair.Source.ContainsKey("compiledContent"))
                    ? BlueprintContent.WriteOptions : WriteOptions) + "\n"),
        };
    }

    internal IReadOnlyList<string> validateGameAssetPaths()
    {
        string[] sectionNames = ["Subtitles", "Materials", "Particles", "Tilesets", "AutoTiles", "Animations",
            "Configs", "Maps", "WorldMaps", "TextConfigs"];
        (string Section, string Key, JsonObject Data)[] inputs = sectionNames
            .SelectMany(section => sections[section].Select(pair => (section, pair.Key, pair.Value))).ToArray();
        IReadOnlyList<string>[] results = EditorValidationBatch.Run(inputs, input =>
            validateGameAssetPaths(input.Section, input.Key, input.Data));
        return results.SelectMany(errors => errors).ToArray();
    }

    private static IReadOnlyList<string> validateGameAssetPaths(string section, string key, JsonObject data)
    {
        List<string> errors = [];
        switch (section)
        {
            case "Subtitles":
                return SubtitleAssetSchema.Validate(data, key);
            case "Materials":
                return MaterialAssetSchema.Validate(data, key);
            case "Particles":
                return ParticleAssetSchema.Validate(data, key);
            case "Tilesets":
                validateAssetPath(data["fileName"], $"Tilesets/{key}.fileName", errors);
                if (data["materials"] is not JsonObject materials)
                    errors.Add($"Tilesets/{key}.materials must be a sparse object");
                else
                {
                    foreach ((string index, JsonNode? material) in materials)
                    {
                        if (!int.TryParse(index, out int parsed) || parsed < 0 || parsed.ToString(System.Globalization.CultureInfo.InvariantCulture) != index)
                            errors.Add($"Tilesets/{key}.materials contains an invalid tile index: {index}");
                        MaterialAssetSchema.ValidateReference(material, $"Tilesets/{key}.materials.{index}", errors);
                    }
                }
                break;
            case "AutoTiles":
                validateAssetPath(data["fileName"], $"AutoTiles/{key}.fileName", errors);
                MaterialAssetSchema.ValidateReference(data["material"], $"AutoTiles/{key}.material", errors);
                break;
            case "Animations":
                if (data["assets"] is JsonArray assets)
                    for (int index = 0; index < assets.Count; index++)
                        validateAssetPath(assets[index], $"Animations/{key}.assets[{index}]", errors);
                break;
            case "Configs":
                validateConfigAssetPaths(key, data, errors);
                break;
            case "Maps":
                validateMapAssetPaths(key, data, errors);
                break;
            case "WorldMaps":
                validateAssetPath(data["fog"], $"Maps/{key}/_world.fog", errors);
                validateAssetPath(data["panorama"], $"Maps/{key}/_world.panorama", errors);
                break;
            case "TextConfigs":
                validateAssetPath(data["font"], $"TextConfigs/{key}.font", errors);
                break;
        }
        return errors;
    }

    internal static void validateConfigAssetPaths(
        string key,
        JsonObject config,
        ICollection<string> errors)
    {
        foreach (KeyValuePair<string, JsonNode?> entry in config)
        {
            if (entry.Value is not JsonObject setting
                || getString(setting["type"])?.StartsWith("file", StringComparison.Ordinal) != true)
            {
                continue;
            }
            string? root = getString(setting["root"]);
            if (!string.IsNullOrWhiteSpace(root)
                && !string.Equals(root, "Assets", StringComparison.Ordinal))
            {
                continue;
            }
            if (setting["value"] is JsonArray values)
            {
                for (int index = 0; index < values.Count; index++)
                    validateAssetPath(values[index], $"Configs/{key}.{entry.Key}[{index}]", errors);
            }
            else
            {
                validateAssetPath(setting["value"], $"Configs/{key}.{entry.Key}", errors);
            }
        }
    }

    internal static void validateMapAssetPaths(
        string key,
        JsonObject map,
        ICollection<string> errors)
    {
        validateAssetPath(map["bgm"], $"Maps/{key}.bgm", errors);
        validateAssetPath(map["bgs"], $"Maps/{key}.bgs", errors);
        validateAssetPath(map["fog"], $"Maps/{key}.fog", errors);
        validateAssetPath(map["panorama"], $"Maps/{key}.panorama", errors);
        if (map["layers"] is not JsonObject layers)
            return;
        foreach (KeyValuePair<string, JsonNode?> entry in layers)
        {
            if (entry.Value is JsonObject layer)
            {
                MaterialAssetSchema.ValidateReference(layer["material"], $"Maps/{key}.layers.{entry.Key}.material", errors);
            }
        }
    }

    internal static void validateAssetPath(
        JsonNode? value,
        string path,
        ICollection<string> errors)
    {
        string? text = getString(value);
        if (!string.IsNullOrEmpty(text) && !GameAssetPath.IsCanonical(text))
            errors.Add(path + " must use a canonical /Game/Assets/ path");
    }

    public SaveResult ReplaceMapLayerAndSave(
        string mapKey,
        string layerName,
        JsonArray tiles,
        JsonArray autoTiles)
    {
        EditorDocumentCollection maps = sections["Maps"];
        if (!maps.TryGetValue(mapKey, out JsonObject? current)
            || current["layers"]?[layerName] is not JsonObject)
        {
            return new SaveResult(false, "The map or layer no longer exists.");
        }
        JsonObject candidate = (JsonObject)current.DeepClone();
        if (candidate["layers"]?[layerName] is not JsonObject candidateLayer)
            return new SaveResult(false, "The map layer could not be copied.");
        candidateLayer["tiles"] = tiles.DeepClone();
        candidateLayer["autoTiles"] = autoTiles.DeepClone();
        return SaveMapCandidate(mapKey, candidate);
    }

    internal SaveResult SaveMapCandidate(string mapKey, JsonObject candidate)
    {
        EditorDocument? document = GetDocument("Maps", mapKey);
        EditorDocumentCollection maps = sections["Maps"];
        if (document is null || !maps.ContainsKey(mapKey))
            return new SaveResult(false, "The map no longer exists.");
        if (hasPendingPathDependencies(document))
            return new SaveResult(false, "This map has unsaved related resource paths. Save all before running this plug-in operation.");

        string mapsDirectory = Path.GetFullPath(Path.Combine(
            ProjectPath,
            "Data",
            "Maps"));
        string path = Path.GetFullPath(Path.Combine(
            mapsDirectory,
            mapKey.Replace('/', Path.DirectorySeparatorChar) + ".json"));
        StringComparison pathComparison = OperatingSystem.IsWindows()
            ? StringComparison.OrdinalIgnoreCase
            : StringComparison.Ordinal;
        if (!path.StartsWith(
            Path.TrimEndingDirectorySeparator(mapsDirectory)
                + Path.DirectorySeparatorChar,
            pathComparison))
        {
            return new SaveResult(false, "The map path is outside the project Maps directory.");
        }
        BreakHistoryGesture();
        CompleteDocumentChanges();
        using EditorDocumentTransaction transaction = Documents.BeginTransaction([document]);
        RecordMapSnapshot(mapKey);
        maps[mapKey] = candidate;
        CompleteDocumentChanges();
        EditorFileSaveBatch batch = new();
        foreach (KeyValuePair<string, byte[]> output in document.PrepareSave())
            batch.Write(output.Key, output.Value);
        SaveResult result = batch.Execute();
        if (!result.Success)
            return result;
        Maps.updateLoadedMapMetadata(mapKey, candidate, path);
        originData["Maps"][mapKey] = (JsonObject)candidate.DeepClone();
        MarkDocumentSaved("Maps", mapKey);
        transaction.Commit();
        refreshModifiedState();
        Maps.NotifyMapActorsChanged(mapKey);
        Maps.NotifyMapContentChanged(mapKey);
        DataSaved?.Invoke(this, EventArgs.Empty);
        return result;
    }

    internal bool hasPendingPathDependencies(EditorDocument document)
    {
        if (document.SavedState.InternalData is not null && document.Path != document.SavedPath)
            return true;
        EditorDocument[] changedPaths = Documents.ModifiedDocuments.Where(candidate =>
            candidate.Path != candidate.SavedPath || candidate.SavedState.InternalData is null).ToArray();
        if (changedPaths.Length == 0)
            return false;
        ReferenceIndexService references = ReferenceIndex;
        string? source = references.GetNodeIdForPath(document.Path);
        return source is not null && references.GetOutgoing(source).Any(reference =>
            changedPaths.Any(candidate => pathsEqual(candidate.Path, references.GetNodePath(reference.Target))));
    }

}
