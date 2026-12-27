using Ludork.Models;
using Ludork.Services;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.ViewModels;

public sealed partial class ActorInfoViewModel
{
    private IReadOnlyList<MapActorReference> projectActors = [];
    private MapActorReference? projectPrimary;
    private readonly Dictionary<MapActorReference, string?> displayedSelectionMaterials = [];

    public bool IsMultipleSelection => projectActors.Count > 1;
    public bool IsPositionXMixed { get; private set; }
    public bool IsPositionYMixed { get; private set; }
    public bool IsBlueprintMixed { get; private set; }

    public void setActors(string nextMapKey, IReadOnlyList<MapActorReference> actors, MapActorReference? primary,
        bool preservePositionDraft = false, bool preserveClassDraft = false)
    {
        if (isRuntime)
            return;
        bool sameSelection = mapKey == nextMapKey && projectActors.Count == actors.Count
            && projectActors.All(actors.Contains);
        if (!sameSelection)
            SelectedComponentName = null;
        mapKey = string.IsNullOrWhiteSpace(nextMapKey) ? null : nextMapKey;
        readMapSnapshot();
        string? selectedLayer = primary?.LayerName ?? actors.FirstOrDefault()?.LayerName;
        List<MapActorReference> validActors = actors.Where(actor => actor.LayerName == selectedLayer
            && findProjectActor(actor) is not null).Distinct().ToList();
        MapActorReference? selectedPrimary = primary is not null && validActors.Contains(primary)
            ? primary : validActors.LastOrDefault();
        if (validActors.Count == 1 && sameSelection && projectActors.Count == 1)
        {
            projectActors = validActors;
            projectPrimary = selectedPrimary;
            MapActorSnapshot? selectedActor = findProjectActor(validActors[0]);
            if (selectedActor is not null)
            {
                actorIndex = findProjectActorIndex(validActors[0]);
                actorTag = selectedActor.Tag;
                Tag = selectedActor.Tag;
                blueprintReference = selectedActor.Blueprint;
                BlueprintReference = selectedActor.Blueprint;
                if (!preservePositionDraft)
                {
                    updatePositionEditors(selectedActor);
                    HeaderChanged?.Invoke(this, EventArgs.Empty);
                }
                EditableStateChanged?.Invoke(this, EventArgs.Empty);
                if (!preserveClassDraft)
                    refreshClassDetail();
            }
            return;
        }
        if (validActors.Count <= 1)
        {
            MapActorReference? selected = validActors.FirstOrDefault();
            MapActorSnapshot? actor = selected is null ? null : findProjectActor(selected);
            int? index = selected is null ? null : findProjectActorIndex(selected);
            setActor(nextMapKey, selected?.LayerName, index, actor, preservePositionDraft, preserveClassDraft);
            projectActors = validActors;
            projectPrimary = selectedPrimary;
            return;
        }
        projectActors = validActors;
        projectPrimary = selectedPrimary;
        runtimeActorId = null;
        displayedRuntimeValues = null;
        displayedRuntimeSchema = null;
        layerName = selectedLayer;
        actorTag = selectedPrimary?.Tag;
        actorIndex = selectedPrimary is null ? null : findProjectActorIndex(selectedPrimary);
        HasSelection = true;
        if (!sameSelection || !preservePositionDraft)
            updateProjectSelectionHeader();
        EditableStateChanged?.Invoke(this, EventArgs.Empty);
        if (!sameSelection || !preserveClassDraft)
            refreshProjectSelectionFields();
    }

    public void SetPositionAxis(bool xAxis, int value)
    {
        readMapSnapshot();
        if (projectActors.Count <= 1)
        {
            MapActorSnapshot? actor = getActorData();
            if (actor?.TryGetGridPosition(out int x, out int y) == true)
                SetPosition(xAxis ? value : x, xAxis ? y : value);
            return;
        }
        readMapSnapshot();
        if (!canMoveActor || gameData is null || mapKey is null)
            return;
        List<MapActorPositionEdit> edits = [];
        foreach (MapActorReference reference in projectActors)
        {
            MapActorSnapshot? actor = findProjectActor(reference);
            if (actor is null || !actor.TryGetGridPosition(out int x, out int y))
            {
                refreshActorInfo();
                return;
            }
            edits.Add(new MapActorPositionEdit(reference, xAxis ? value : x, xAxis ? y : value));
        }
        if (!gameData.Maps.MoveMapActors(mapKey, edits))
            refreshActorInfo();
        else
        {
            readMapSnapshot();
            updateProjectSelectionHeader();
            RefreshSelectedActorRequested?.Invoke(this, EventArgs.Empty);
        }
    }

    private void refreshProjectSelectionHeader()
    {
        IReadOnlyDictionary<MapActorReference, MapActorSnapshot> resolved = resolveProjectSelectionActors();
        List<MapActorReference> remaining = projectActors.Where(resolved.ContainsKey).ToList();
        if (remaining.Count != projectActors.Count)
        {
            setActors(mapKey ?? string.Empty, remaining, projectPrimary);
            return;
        }
        updateProjectSelectionHeader(resolved);
    }

    private void updateProjectSelectionHeader()
        => updateProjectSelectionHeader(resolveProjectSelectionActors());

    private void updateProjectSelectionHeader(IReadOnlyDictionary<MapActorReference, MapActorSnapshot> resolved)
    {
        List<MapActorSnapshot> actors = projectActors.Select(reference => resolved.GetValueOrDefault(reference))
            .OfType<MapActorSnapshot>().ToList();
        if (actors.Count == 0)
            return;
        MapActorSnapshot actor = projectPrimary is null ? actors[0] : resolved.GetValueOrDefault(projectPrimary) ?? actors[0];
        updatePositionEditors(actor);
        IsPositionXMixed = actors.Any(item => item.Position.X != actor.Position.X);
        IsPositionYMixed = actors.Any(item => item.Position.Y != actor.Position.Y);
        IsBlueprintMixed = actors.Any(item => item.Blueprint != actor.Blueprint);
        blueprintReference = IsBlueprintMixed ? null : actor.Blueprint;
        BlueprintReference = IsBlueprintMixed ? LocaleService.Get("MULTIPLE_CHOICES") : actor.Blueprint;
        Tag = LocaleService.Get("MULTIPLE_CHOICES");
        HeaderChanged?.Invoke(this, EventArgs.Empty);
    }

    private IReadOnlyDictionary<MapActorReference, MapActorSnapshot> resolveProjectSelectionActors()
    {
        Dictionary<MapActorReference, MapActorSnapshot> resolved = [];
        foreach (IGrouping<string, MapActorReference> layer in projectActors.GroupBy(actor => actor.LayerName, StringComparer.Ordinal))
        {
            if (mapSnapshot is null || !mapSnapshot.Actors.TryGetValue(layer.Key, out IReadOnlyList<MapActorSnapshot>? actors))
                continue;
            Dictionary<string, MapActorSnapshot> actorsByTag = new(actors.Count, StringComparer.Ordinal);
            foreach (MapActorSnapshot actor in actors)
                actorsByTag.TryAdd(actor.Tag, actor);
            foreach (MapActorReference reference in layer)
                if (actorsByTag.TryGetValue(reference.Tag, out MapActorSnapshot? actor))
                    resolved.TryAdd(reference, actor);
        }
        return resolved;
    }

    private MapActorSnapshot? findProjectActor(MapActorReference reference)
        => mapSnapshot?.Actors.TryGetValue(reference.LayerName, out IReadOnlyList<MapActorSnapshot>? actors) == true
            ? actors.FirstOrDefault(actor => actor.Tag == reference.Tag) : null;

    private int? findProjectActorIndex(MapActorReference reference)
    {
        if (mapSnapshot is null || !mapSnapshot.Actors.TryGetValue(reference.LayerName, out IReadOnlyList<MapActorSnapshot>? actors))
            return null;
        for (int index = 0; index < actors.Count; index++)
            if (actors[index].Tag == reference.Tag)
                return index;
        return null;
    }

    private List<ProjectActorFields>? readProjectSelectionFields(bool refreshComponents = false)
    {
        if (classResolver is null || fieldBuilder is null)
            return null;
        IReadOnlyDictionary<MapActorReference, MapActorSnapshot> actors = resolveProjectSelectionActors();
        using IDisposable batch = classResolver.BeginBatch();
        List<(MapActorReference Reference, ResolvedBlueprintClass Resolved)> resolvedActors = [];
        foreach (MapActorReference reference in projectActors)
        {
            MapActorSnapshot? actor = actors.GetValueOrDefault(reference);
            if (actor is null)
                return null;
            ResolvedBlueprintClass resolved = classResolver.Resolve(actor.Blueprint, mapSnapshot?.ReadActorOverrides(actor.Tag));
            resolvedActors.Add((reference, resolved));
        }
        if (refreshComponents)
        {
            ResolvedBlueprintField[] common = resolvedActors[0].Resolved.Components.Where(component => resolvedActors
                .All(actor => actor.Resolved.Components.Any(other => other.Name == component.Name && other.Type == component.Type))).ToArray();
            setComponents(common, resolvedActors.All(actor => actor.Resolved.SupportsComponents));
            if (SelectedComponentName is string selected && common.Any(component =>
                component.Name == selected && BlueprintComponentOverrides.IsSprite(component)))
            {
                foreach ((MapActorReference reference, ResolvedBlueprintClass resolved) in resolvedActors)
                    displayedSelectionMaterials[reference] = selectedMaterial(resolved, selected);
            }
        }
        else if (SelectedComponentName is string name)
        {
            LuaTypeReference? type = Components.FirstOrDefault(component => component.Name == name)?.Type;
            if (resolvedActors.Any(actor => !actor.Resolved.Components.Any(field => field.Name == name && field.Type == type)))
                return null;
        }
        return resolvedActors.Select(actor => new ProjectActorFields(actor.Reference, actor.Resolved,
            buildProjectFields(actor.Resolved, SelectedComponentName))).ToList();
    }

    private void refreshProjectSelectionFields()
    {
        List<ProjectActorFields>? selections = readProjectSelectionFields(refreshComponents: true);
        if (selections is null || selections.Count != projectActors.Count)
        {
            clearClassDetail();
            return;
        }
        FormFields = BlueprintMultiSelectionFields.Build(selections.Select(selection => selection.Fields).ToArray());
        cacheProjectFields(selections);
        defaultValues.Clear();
        fieldsWithDefaults.Clear();
        updateProjectOverriddenFields(selections);
        FieldsChanged?.Invoke(this, EventArgs.Empty);
        OverridesChanged?.Invoke(this, EventArgs.Empty);
        SetClassDetailVisible(SupportsComponents || FormFields.Count > 0);
    }

    private void updateProjectOverriddenFields(IReadOnlyList<ProjectActorFields> selections, IReadOnlySet<string>? names = null)
    {
        if (names is null)
            overriddenFields.Clear();
        else
            overriddenFields.ExceptWith(names);
        foreach (BlueprintVariableField common in FormFields)
        {
            if (names is not null && !names.Contains(common.Name))
                continue;
            IReadOnlyList<BlueprintVariableField> leaves = BlueprintMultiSelectionFields.EditableLeaves(common).ToArray();
            if (leaves.Count == 0)
                continue;
            foreach (ProjectActorFields selection in selections)
            {
                JsonObject? changes = mapSnapshot?.Data["BPClassVarChanged"]?[selection.Reference.Tag] as JsonObject;
                if (SelectedComponentName is string component)
                    changes = changes?["componentOverrides"]?[component] as JsonObject;
                if (changes?.ContainsKey(common.Name) != true)
                    continue;
                BlueprintVariableField? field = selection.Fields.FirstOrDefault(item => item.Name == common.Name);
                JsonNode? current = field is null ? null : BlueprintMultiSelectionFields.EffectiveValue(field);
                if (SurfacePropertyFields.IsActorField(common.Name, common.SourceClass) || leaves.Any(leaf => leaf.EditPath.Count == 0
                    || !BlueprintMultiSelectionFields.TryRead(field?.DefaultValue, leaf.EditPath, out JsonNode? defaultValue)
                    || !BlueprintMultiSelectionFields.TryRead(current, leaf.EditPath, out JsonNode? currentValue)
                    || !JsonNode.DeepEquals(currentValue, defaultValue)))
                {
                    overriddenFields.Add(common.Name);
                    break;
                }
            }
        }
    }

    private static string? selectedMaterial(ResolvedBlueprintClass resolved, string component)
        => JsonScalar.String(resolved.Components.First(field => field.Name == component).Value?["material"]);

    private List<ProjectActorFields>? readSelectionForEdit(string? name)
    {
        List<ProjectActorFields>? selections = readProjectSelectionFields();
        if (selections is null)
        {
            refreshActorInfo();
            return null;
        }
        if (name == "materialParameters" && SelectedComponentName is string component && displayedSelectionMaterials.Count != 0
            && selections.Any(selection => !displayedSelectionMaterials.TryGetValue(selection.Reference, out string? displayed)
                || displayed != selectedMaterial(selection.Resolved, component)))
        {
            rejectStaleMaterial();
            return null;
        }
        return selections;
    }

    private void setProjectSelectionVariable(string name, JsonNode? nextValue, IReadOnlyList<string> path, bool requiresRefresh)
    {
        readMapSnapshot();
        if (!canEditActor || gameData is null || mapKey is null || readSelectionForEdit(name) is not { } selections)
            return;
        IReadOnlyList<BlueprintVariableField> commonFields = BlueprintMultiSelectionFields.Build(selections.Select(selection => selection.Fields).ToArray());
        BlueprintVariableField? common = commonFields.FirstOrDefault(field => field.Name == name);
        if (common is null || BlueprintMultiSelectionFields.HasMixedSpriteValues(common, commonFields)
            || !BlueprintMultiSelectionFields.EditableLeaves(common).Any(leaf => leaf.EditPath.SequenceEqual(path)))
            return;
        List<MapActorOverrideEdit> edits = [];
        foreach (ProjectActorFields selection in selections)
        {
            if (SurfacePropertyFields.IsActorField(name, common.SourceClass) && path.Count == 1)
            {
                JsonNode? current = mapSnapshot?.Data["BPClassVarChanged"]?[selection.Reference.Tag]?[name];
                JsonObject? next = SurfacePropertyFields.EditOverride(current, path[0], nextValue);
                edits.Add(new MapActorOverrideEdit(selection.Reference, name, next, next is null));
                continue;
            }
            BlueprintVariableField field = selection.Fields.First(item => item.Name == name);
            JsonNode? value = BlueprintMultiSelectionFields.Replace(BlueprintMultiSelectionFields.EffectiveValue(field), path, nextValue);
            if (SelectedComponentName is string component)
            {
                JsonObject overrides = componentOverrides(selection.Reference.Tag);
                ResolvedBlueprintField target = selection.Resolved.Components.First(item => item.Name == component);
                bool remove = BlueprintComponentOverrides.MatchesDefault(target, name, value, target.BlueprintDefaultValue);
                if (BlueprintComponentOverrides.Set(overrides, target, name, value, remove))
                    edits.Add(new MapActorOverrideEdit(selection.Reference, "componentOverrides", overrides, overrides.Count == 0));
            }
            else
                edits.Add(new MapActorOverrideEdit(selection.Reference, name, value,
                    name != "material" && field.HasDefaultValue && JsonNode.DeepEquals(value, field.DefaultValue)));
        }
        if (edits.Count == 0)
            return;
        if (!gameData.Maps.ApplyMapActorOverrides(mapKey, edits, SelectedComponentName is null ? null : this))
        {
            if (SelectedComponentName is string failedComponent)
                rejectComponentEdit(failedComponent, name);
            else
                refreshActorInfo();
            return;
        }
        if (SelectedComponentName is null && isTransformField(name))
            return;
        if (common.IsInstancedSpriteMember && name == "material")
        {
            refreshClassDetail();
            RefreshSelectedActorRequested?.Invoke(this, EventArgs.Empty);
            return;
        }
        readMapSnapshot();
        List<ProjectActorFields>? updated = readProjectSelectionFields();
        if (updated is not null)
        {
            FormFields = BlueprintMultiSelectionFields.Build(updated.Select(selection => selection.Fields).ToArray());
            cacheProjectFields(updated);
            updateProjectOverriddenFields(updated);
        }
        RefreshSelectedActorRequested?.Invoke(this, EventArgs.Empty);
        OverridesChanged?.Invoke(this, EventArgs.Empty);
        FieldStatesChanged?.Invoke(this, EventArgs.Empty);
        if (requiresRefresh || SelectedComponentName is null && name == "material"
            || common.IsInstancedSpriteMember && name == "texture")
            ClassRefreshRequested?.Invoke(this, EventArgs.Empty);
    }

    private void resetProjectSelectionOverrides(string? name)
    {
        readMapSnapshot();
        if (!canEditActor || gameData is null || mapKey is null || readSelectionForEdit(name) is not { } selections)
            return;
        List<MapActorOverrideEdit> edits = projectSelectionResetEdits(selections, name);
        if (edits.Count == 0)
            return;
        if (!gameData.Maps.ApplyMapActorOverrides(mapKey, edits))
        {
            if (name is not null && SelectedComponentName is string component)
                rejectComponentEdit(component, name, true);
            else
            {
                refreshActorInfo();
                ComponentEditRejected?.Invoke(LocaleService.Get("COMPONENT_OVERRIDE_RESET_FAILED"));
            }
            return;
        }
        RefreshSelectedActorRequested?.Invoke(this, EventArgs.Empty);
        refreshClassDetail();
    }

    private List<MapActorOverrideEdit> projectSelectionResetEdits(IReadOnlyList<ProjectActorFields> selections, string? name)
    {
        List<MapActorOverrideEdit> edits = [];
        Dictionary<MapActorReference, JsonObject> componentEdits = [];
        void resetFields(string? component)
        {
            JsonObject? stored(MapActorReference reference)
            {
                JsonObject? changes = mapSnapshot?.Data["BPClassVarChanged"]?[reference.Tag] as JsonObject;
                return component is null ? changes : changes?["componentOverrides"]?[component] as JsonObject;
            }
            if (!selections.Any(selection => stored(selection.Reference)?.Any(pair => component is not null || pair.Key != "componentOverrides") == true))
                return;
            IReadOnlyList<BlueprintVariableField>[] fields = selections.Select(selection => component == SelectedComponentName
                ? selection.Fields : buildProjectFields(selection.Resolved, component)).ToArray();
            IReadOnlyList<BlueprintVariableField> commonFields = BlueprintMultiSelectionFields.Build(fields);
            for (int index = 0; index < selections.Count; index++)
            {
                MapActorReference reference = selections[index].Reference;
                if (stored(reference) is not JsonObject changes)
                    continue;
                IReadOnlyList<BlueprintVariableField> targetFields = BlueprintMultiSelectionFields.Build([fields[index]]);
                foreach (BlueprintVariableField common in commonFields)
                {
                    if (name is not null && common.Name != name || !changes.TryGetPropertyValue(common.Name, out JsonNode? current)
                        || !BlueprintMultiSelectionFields.EditableLeaves(common).Any())
                        continue;
                    BlueprintVariableField field = targetFields.First(item => item.Name == common.Name);
                    (JsonNode? value, bool remove) = BlueprintMultiSelectionFields.ResetCommonValue(field, common,
                        field.DefaultValue, field.HasDefaultValue);
                    remove |= field.HasDefaultValue && JsonNode.DeepEquals(value, field.DefaultValue);
                    if (!remove && JsonNode.DeepEquals(current, value))
                        continue;
                    if (component is null)
                        edits.Add(new MapActorOverrideEdit(reference, common.Name, value, remove));
                    else
                    {
                        if (!componentEdits.TryGetValue(reference, out JsonObject? overrides))
                            componentEdits[reference] = overrides = componentOverrides(reference.Tag);
                        if (overrides[component] is JsonObject members && members.ContainsKey(common.Name))
                        {
                            ResolvedBlueprintField target = selections[index].Resolved.Components.First(item => item.Name == component);
                            BlueprintComponentOverrides.Set(overrides, target, common.Name, value, remove);
                        }
                    }
                }
            }
        }
        if (name is not null)
            resetFields(SelectedComponentName);
        else
        {
            resetFields(null);
            foreach (ResolvedBlueprintField component in Components)
                resetFields(component.Name);
        }
        foreach ((MapActorReference reference, JsonObject overrides) in componentEdits)
            edits.Add(new MapActorOverrideEdit(reference, "componentOverrides", overrides, overrides.Count == 0));
        HashSet<MapActorReference> materialChanges = new(edits.Where(edit => edit.Name == "material"
            && !JsonNode.DeepEquals(selections.First(selection => selection.Reference == edit.Actor)
                .Resolved.GetValue("material"), edit.Value)).Select(edit => edit.Actor));
        edits.RemoveAll(edit => edit.Name == "materialParameters" && materialChanges.Contains(edit.Actor));
        return edits;
    }

    private sealed record ProjectActorFields(MapActorReference Reference, ResolvedBlueprintClass Resolved,
        IReadOnlyList<BlueprintVariableField> Fields);
}
