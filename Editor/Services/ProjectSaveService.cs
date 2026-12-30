using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Linq;
using System.IO;
using System.Threading.Tasks;
using Ludork.Models;

namespace Ludork.Services;

public sealed record ProjectSaveAttempt(
    bool Success,
    bool ValidationBlocked,
    IReadOnlyList<BlueprintValidationResult> ValidationResults,
    SaveResult DataResult)
{
    public IReadOnlyList<UiAssetValidationResult> UiValidationResults { get; init; } = [];
    public GameVariableSaveResult GameVariableResult { get; init; } =
        GameVariableSaveResult.Completed(string.Empty);

    public SaveResult Result
    {
        get
        {
            string[] details =
            [
                DataResult.Success ? string.Empty : DataResult.Details,
                GameVariableResult.Success ? string.Empty : GameVariableResult.Detail,
            ];
            string detail = string.Join(
                Environment.NewLine,
                details.Where(value => !string.IsNullOrWhiteSpace(value)));
            return new SaveResult(Success, detail);
        }
    }
}

public interface IProjectSaveParticipant
{
    void FlushPendingChanges();
    IReadOnlyList<string> PendingInputErrors => [];
    IReadOnlyList<string> PendingInputPaths => [];
}

public sealed class ProjectSaveService
{
    private readonly ProjectDataStore gameData;
    private readonly ProjectConfigService projectConfig;
    private readonly GameVariableService gameVariables;
    private readonly UiControlRegistryService uiControlRegistry;
    private readonly UiAssetValidationService uiAssetValidation;
    private readonly List<IProjectSaveParticipant> participants = [];

    public ProjectSaveService(
        ProjectDataStore gameData,
        GameVariableService gameVariables,
        ProjectConfigService projectConfig,
        ProjectStateWorker stateWorker)
    {
        this.gameData = gameData;
        this.projectConfig = projectConfig;
        this.gameVariables = gameVariables;
        uiControlRegistry = new UiControlRegistryService(gameData, stateWorker);
        uiAssetValidation = new UiAssetValidationService(gameData, uiControlRegistry);
    }

    public event EventHandler? SavePreparing;
    public event EventHandler? PendingInputsChanged;
    public bool HasPendingInputErrors => participants.Any(participant => participant.PendingInputErrors.Count != 0);
    public IReadOnlyList<string> PendingInputErrors => participants.SelectMany(participant => participant.PendingInputErrors).ToArray();
    public IReadOnlyList<string> PendingInputPaths => participants.SelectMany(participant => participant.PendingInputPaths).Distinct(StringComparer.Ordinal).ToArray();
    public void NotifyPendingInputsChanged() => PendingInputsChanged?.Invoke(this, EventArgs.Empty);
    public UiControlRegistryService UiControlRegistry => uiControlRegistry;
    public UiAssetValidationService UiAssetValidation => uiAssetValidation;
    public GameVariableService GameVariables => gameVariables;
    public ProjectDataStore GameData => gameData;
    public Func<Task<bool>>? ExternalChangeCheck { get; set; }
    internal Func<Task<bool>>? SessionExternalChangeCheck { get; set; }
    internal ProjectExternalChangeService? ExternalChanges { get; set; }

    public void RegisterParticipant(IProjectSaveParticipant participant)
    {
        if (!participants.Contains(participant))
            participants.Add(participant);
    }

    public void UnregisterParticipant(IProjectSaveParticipant participant)
    {
        participants.Remove(participant);
        NotifyPendingInputsChanged();
    }

    public void FlushPendingChanges()
    {
        foreach (IProjectSaveParticipant participant in participants.ToArray())
            participant.FlushPendingChanges();
        SavePreparing?.Invoke(this, EventArgs.Empty);
        gameData.BreakHistoryGesture();
    }

    public Task<ProjectSaveAttempt> TrySaveAsync(
        bool allowInvalidBlueprints = false,
        bool beforeNativeBuild = false,
        IProgress<EditorOperationProgress>? progress = null)
        => TrySaveAsync(allowInvalidBlueprints, beforeNativeBuild, progress, externalChangesChecked: false);

    internal async Task<ProjectSaveAttempt> TrySaveAsync(bool allowInvalidBlueprints, bool beforeNativeBuild,
        IProgress<EditorOperationProgress>? progress, bool externalChangesChecked)
    {
        Stopwatch stopwatch = Stopwatch.StartNew();
        progress?.Report(new EditorOperationProgress("EDIT_OPERATION_PREPARING"));
        FlushPendingChanges();
        if (await projectConfig.FlushSaveAsync() is string configError)
        {
            EditorLog.Error("Save", $"Project config save failed for {gameData.ProjectPath}: {configError}");
            return new ProjectSaveAttempt(false, false, [], new SaveResult(false, configError));
        }
        if (!externalChangesChecked && ExternalChanges is not null && !await Task.Run(ExternalChanges.IsCurrent))
        {
            EditorLog.Warning("Save", $"Save aborted for {gameData.ProjectPath}: project files changed externally.");
            return new ProjectSaveAttempt(false, false, [], new SaveResult(false, LocaleService.Get("EDIT_OPERATION_INPUTS_CHANGED")));
        }
        IReadOnlyList<string> inputErrors = PendingInputErrors;
        if (inputErrors.Count != 0)
        {
            EditorLog.Warning("Save", $"Save blocked for {gameData.ProjectPath}: {inputErrors.Count} pending input error(s).");
            return new ProjectSaveAttempt(false, false, [],
                new SaveResult(false, LocaleService.Get("BLUEPRINT_TEXT_SAVE_BLOCKED") + Environment.NewLine + string.Join(Environment.NewLine, inputErrors)));
        }
        if (projectConfig.IsStandalone && !beforeNativeBuild)
            await uiControlRegistry.Runtime.RefreshAsync();
        ProjectOperationSnapshot snapshot = await gameData.CaptureOperationSnapshotAsync(progress);
        EditorDocument[] modified = gameData.Documents.ModifiedDocuments
            .Where(document => document.Section != "GameVariables").ToArray();
        Func<GameVariableSaveResult>? saveVariables = gameVariables.CapturePendingSave();
        EditorDocumentState variableState = gameVariables.Document.CaptureState();
        EditorLog.Info("Save", $"Saving project {gameData.ProjectPath} (modifiedDocuments={modified.Length}, hasGameVariables={saveVariables is not null}, allowInvalidBlueprints={allowInvalidBlueprints}, beforeNativeBuild={beforeNativeBuild}).");
        UiControlDescriptor[] controls = uiControlRegistry.SystemDescriptors.ToArray();
        bool registryReady = uiControlRegistry.IsReady;
        string registryStatus = uiControlRegistry.Runtime.StatusMessage;
        bool structuralOnly = beforeNativeBuild || !registryReady && !projectConfig.IsStandalone;
        string[] inputPaths = snapshot.Documents.SelectMany(document => new[] { document.Current.Path, document.Saved.Path })
            .Concat(snapshot.MapCatalog.Select(entry => Path.Combine(snapshot.ProjectPath, "Data", "Maps",
                entry.Key.Replace('/', Path.DirectorySeparatorChar) + (entry.Kind == MapCatalogEntryKind.WorldMap ? "/_world.json" : ".json"))))
            .Concat(new[] { gameVariables.RuntimePath, gameVariables.MetadataPath }).Distinct(StringComparer.Ordinal).ToArray();
        ReferenceInputFiles files = await Task.Run(() => ReferenceInputFiles.Capture(snapshot.ProjectPath, inputPaths));
        Dictionary<string, ReferenceInputFiles.Stamp> dataFiles = inputPaths
            .Where(path => !path.EndsWith(".lua", StringComparison.Ordinal))
            .ToDictionary(path => path, files.GetStamp, StringComparer.Ordinal);
        using ProjectDataStore captured = await Task.Run(snapshot.CreateStore);
        ProjectSaveAttempt attempt = await Task.Run(() =>
        {
            progress?.Report(new EditorOperationProgress("EDIT_OPERATION_VALIDATING"));
            LuaMetadataService metadata = new(captured.ProjectPath, enums: captured.Enums);
            using BlueprintClassResolver resolver = new(captured, metadata);
            BlueprintValidationService validation = new(captured, metadata, resolver);
            UiAssetValidationService uiValidation = new(captured, controls, registryReady, registryStatus);
            return validateCaptured(captured, validation, uiValidation, structuralOnly, allowInvalidBlueprints, progress);
        });
        if (!attempt.Success)
        {
            int invalidBlueprints = attempt.ValidationResults.Count(result => !result.IsValid);
            int invalidUi = attempt.UiValidationResults.Count(result => !result.IsValid);
            EditorLog.Warning("Save", $"Save validation failed for {gameData.ProjectPath} in {stopwatch.ElapsedMilliseconds} ms (blocked={attempt.ValidationBlocked}, invalidBlueprints={invalidBlueprints}, invalidUi={invalidUi}, detail={attempt.DataResult.Details}).");
            return attempt;
        }
        if (gameData.Documents.Revision != snapshot.Revision)
        {
            EditorLog.Warning("Save", $"Save aborted for {gameData.ProjectPath}: documents changed during validation.");
            return new ProjectSaveAttempt(false, false, [], new SaveResult(false, LocaleService.Get("EDIT_OPERATION_INPUTS_CHANGED")));
        }
        bool filesCurrent = await Task.Run(files.IsCurrent);
        if (!filesCurrent || gameData.Documents.Revision != snapshot.Revision
            || saveVariables is not null && ExternalChanges is not null && !await Task.Run(ExternalChanges.IsCurrent))
        {
            EditorLog.Warning("Save", $"Save aborted for {gameData.ProjectPath}: inputs changed before write.");
            return new ProjectSaveAttempt(false, false, [], new SaveResult(false, LocaleService.Get("EDIT_OPERATION_INPUTS_CHANGED")));
        }
        GameVariableSaveResult variableResult = await Task.Run(() =>
        {
            progress?.Report(new EditorOperationProgress("EDIT_OPERATION_GENERATING"));
            return saveVariables?.Invoke() ?? GameVariableSaveResult.Completed(string.Empty);
        });
        if (saveVariables is not null && variableResult.Success)
            gameVariables.CompletePendingSave(variableState);
        if (!variableResult.Success)
        {
            EditorLog.Error("Save", $"Game variables save failed for {gameData.ProjectPath} in {stopwatch.ElapsedMilliseconds} ms: {variableResult.Detail}");
            return attempt with { Success = false, GameVariableResult = variableResult };
        }
        SaveResult dataResult = await Task.Run(() => captured.SaveAllModified(true, progress,
            () => ReferenceInputFiles.ReadStamps(dataFiles.Keys).All(pair => dataFiles[pair.Key] == pair.Value)
                && (ExternalChanges?.IsCurrent() ?? true)));
        attempt = attempt with { Success = dataResult.Success, DataResult = dataResult, GameVariableResult = variableResult };
        if (attempt.Success)
        {
            await gameData.CompleteOperationSaveAsync(captured, modified, progress);
            EditorLog.Info("Save", $"Saved project {gameData.ProjectPath} in {stopwatch.ElapsedMilliseconds} ms (modifiedDocuments={modified.Length}).");
        }
        else
        {
            EditorLog.Error("Save", $"Save failed for {gameData.ProjectPath} in {stopwatch.ElapsedMilliseconds} ms: {dataResult.Details}");
        }
        if (attempt.Success && structuralOnly && attempt.UiValidationResults.Count != 0)
        {
            attempt = attempt with
            {
                DataResult = attempt.DataResult with
                {
                    Details = string.Join(Environment.NewLine,
                        new[] { attempt.DataResult.Details, LocaleService.Get("UI_SAVE_NATIVE_VALIDATION_PENDING") }
                            .Where(value => !string.IsNullOrWhiteSpace(value))),
                },
            };
        }
        return attempt;
    }

    internal async Task<ProjectSaveAttempt> ValidateProjectAsync()
    {
        ProjectOperationSnapshot snapshot = await gameData.CaptureOperationSnapshotAsync();
        UiControlDescriptor[] controls = uiControlRegistry.SystemDescriptors.ToArray();
        bool ready = uiControlRegistry.IsReady;
        string status = uiControlRegistry.Runtime.StatusMessage;
        return await Task.Run(() =>
        {
            using ProjectDataStore captured = snapshot.CreateStore();
            BlueprintValidationService validation = new(captured, captured.Metadata, captured.BlueprintClasses);
            UiAssetValidationService ui = new(captured, controls, ready, status);
            List<string> errors = [.. captured.InvalidLoadDetails, .. captured.validateGameAssetPaths()];
            LuaValidationReadCache reads = new(captured.ProjectPath, captured.GetProjectEnumCatalog());
            errors.AddRange(GeneralDataSchemaValidation.Validate(captured.GeneralSaveData, reads.CreateEnums));
            foreach ((string key, System.Text.Json.Nodes.JsonObject graph) in captured.GetReferenceSection("CommonFunctions"))
                errors.AddRange(validation.ValidateFunctionGraph(key, graph, false, out _).Errors
                    .Select(message => $"CommonFunctions/{key}: {message}"));
            WorldMapMutationResult worlds = captured.Worlds.ValidateAllWorldMaps();
            if (!worlds.Success)
                errors.Add(worlds.Details);
            if (errors.Count > 0)
                return new ProjectSaveAttempt(false, true, [], new SaveResult(false, string.Join(Environment.NewLine, errors)));
            return validateCaptured(captured, validation, ui, !ready && !projectConfig.IsStandalone, false, null, true);
        });
    }

    private static ProjectSaveAttempt validateCaptured(
        ProjectDataStore captured,
        BlueprintValidationService validation,
        UiAssetValidationService uiValidation,
        bool structuralOnly,
        bool allowInvalidBlueprints,
        IProgress<EditorOperationProgress>? progress, bool all = false)
    {
        IReadOnlyList<string> blueprintSchemaErrors = captured.ValidateBlueprintSchemas();
        if (blueprintSchemaErrors.Count != 0)
        {
            return new ProjectSaveAttempt(false, false, [],
                new SaveResult(false, string.Join(Environment.NewLine, blueprintSchemaErrors)));
        }
        IReadOnlyList<UiAssetValidationResult> uiValidationResults = uiValidation.ValidateAll(structuralOnly);
        if (uiValidationResults.Any(result => !result.IsValid))
        {
            string detail = string.Join(Environment.NewLine, uiValidationResults
                .Where(result => !result.IsValid)
                .SelectMany(result => result.Errors.Select(error => $"UI/{result.AssetKey}: {error}")));
            return new ProjectSaveAttempt(false, true, [], new SaveResult(false, detail))
            {
                UiValidationResults = uiValidationResults,
            };
        }
        IReadOnlyList<BlueprintValidationResult> blueprintResults =
            validation.ValidateBlueprints(all ? captured.Blueprints.BlueprintsData.Keys : captured.Blueprints.GetModifiedBlueprintKeys(), progress);
        IReadOnlyList<BlueprintValidationResult> generalResults =
            validation.ValidateGeneralDataGraphs(captured.GeneralSaveData, progress);
        BlueprintValidationResult[] results = blueprintResults.Concat(generalResults).ToArray();
        if (generalResults.Any(result => !result.IsValid)
            || !allowInvalidBlueprints && blueprintResults.Any(result => !result.IsValid))
        {
            return new ProjectSaveAttempt(false, true, results, new SaveResult(false, string.Empty))
            {
                UiValidationResults = uiValidationResults,
            };
        }
        return new ProjectSaveAttempt(true, false, results, new SaveResult(true, string.Empty))
        {
            UiValidationResults = uiValidationResults,
        };
    }
}
