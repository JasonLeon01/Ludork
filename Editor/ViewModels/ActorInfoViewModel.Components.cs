using Ludork.Models;
using Ludork.Services;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.ViewModels;

public sealed partial class ActorInfoViewModel
{
    internal IReadOnlyList<ResolvedBlueprintField> Components { get; private set; } = [];
    internal bool SupportsComponents { get; private set; }
    internal string? SelectedComponentName { get; private set; }
    internal bool MaterialRefreshPending { get; private set; }
    internal event Action<string>? ComponentEditRejected;

    internal void SelectComponent(string? name)
    {
        if (SelectedComponentName == name || name is not null && !Components.Any(field => field.Name == name))
            return;
        SelectedComponentName = name;
        displayedRuntimeValues = null;
        refreshClassDetail();
    }

    private void setComponents(IReadOnlyList<ResolvedBlueprintField> components, bool supported)
    {
        MaterialRefreshPending = false;
        displayedSelectionMaterials.Clear();
        SupportsComponents = supported;
        Components = components;
        if (!components.Any(field => field.Name == SelectedComponentName))
            SelectedComponentName = null;
    }

    private IReadOnlyList<BlueprintVariableField> buildProjectFields(ResolvedBlueprintClass resolved, string? componentName)
    {
        if (componentName is null)
            return fieldBuilder!.Build(resolved)
                .Where(field => field.Name != "tag" && !isBlueprintOnly(field.Meta["BlueprintOnly"])).ToArray();
        ResolvedBlueprintField component = resolved.Components.First(field => field.Name == componentName);
        return fieldBuilder!.BuildComponent(component, component.BlueprintDefaultValue as JsonObject)
            .Where(field => !isBlueprintOnly(field.Meta["BlueprintOnly"])).ToArray();
    }

    private bool hasComponentOverrides()
    {
        if (isRuntime || mapSnapshot?.Data["BPClassVarChanged"] is not JsonObject overrides)
            return false;
        if (!IsMultipleSelection)
            return SelectedComponentName is not null && actorTag is not null && overrides[actorTag] is JsonObject { Count: > 0 };
        return cachedProjectFields.Count == projectActors.Count && projectSelectionResetEdits(cachedProjectFields, null).Count != 0;
    }

    private JsonObject componentOverrides(string tag)
        => mapSnapshot?.Data["BPClassVarChanged"]?[tag]?["componentOverrides"]?.DeepClone() as JsonObject ?? [];

    private void rejectStaleMaterial()
    {
        refreshClassDetail();
        ComponentEditRejected?.Invoke(LocaleService.Get("COMPONENT_MATERIAL_CHANGED"));
    }

    private ResolvedBlueprintField? currentMaterialTarget(MapActorSnapshot actor, ResolvedBlueprintField displayed)
    {
        ResolvedBlueprintField? current = classResolver?.Resolve(actor.Blueprint, getClassVarChanges(actor))
            .Components.FirstOrDefault(field => field.Name == displayed.Name);
        if (current is not null && current.Type == displayed.Type
            && JsonNode.DeepEquals(displayed.Value?["material"], current.Value?["material"]))
            return current;
        rejectStaleMaterial();
        return null;
    }

    internal void CheckMaterialDraft()
    {
        if (isRuntime || !canEditActor || SelectedComponentName is not string component
            || Components.FirstOrDefault(field => field.Name == component) is not { } displayed
            || !BlueprintComponentOverrides.IsSprite(displayed))
            return;
        readMapSnapshot();
        if (IsMultipleSelection)
            readSelectionForEdit("materialParameters");
        else if (getEditableActorData() is MapActorSnapshot actor)
            currentMaterialTarget(actor, displayed);
    }

    private void editComponentOverride(string component, string member, JsonNode? value, bool reset, bool refresh)
    {
        readMapSnapshot();
        if (!canEditActor || isRuntime || gameData is null || mapKey is null || layerName is null
            || actorTag is null || getEditableActorData() is not MapActorSnapshot actor
            || !FormFields.Any(field => field.Name == member && !field.IsReadOnly))
            return;
        ResolvedBlueprintField target = Components.First(field => field.Name == component);
        if (member == "materialParameters" && BlueprintComponentOverrides.IsSprite(target))
        {
            if (currentMaterialTarget(actor, target) is not ResolvedBlueprintField current)
                return;
            target = current;
        }
        JsonObject overrides = componentOverrides(actorTag);
        reset |= BlueprintComponentOverrides.MatchesDefault(target, member, value, target.BlueprintDefaultValue);
        if (!BlueprintComponentOverrides.Set(overrides, target, member, value, reset))
            return;
        MapActorOverrideEdit edit = new(new MapActorReference(layerName, actorTag),
            "componentOverrides", overrides, overrides.Count == 0);
        if (!gameData.Maps.ApplyMapActorOverrides(mapKey, [edit], this))
        {
            rejectComponentEdit(component, member, reset);
            return;
        }
        readMapSnapshot();
        if (reset)
            overriddenFields.Remove(member);
        else
            overriddenFields.Add(member);
        RefreshSelectedActorRequested?.Invoke(this, EventArgs.Empty);
        OverridesChanged?.Invoke(this, EventArgs.Empty);
        if (refresh || member == "material" && BlueprintComponentOverrides.IsSprite(target))
            refreshClassDetail();
    }

    private void rejectComponentEdit(string component, string member, bool reset = false)
    {
        IReadOnlyList<LuaTypeReference> bases = Components.FirstOrDefault(field => field.Name == component)?.Metadata?.ComponentBases ?? [];
        bool childActor = member == "className" && bases.Any(type => type.QualifiedName == BlueprintClassResolver.ChildActorType);
        bool texture = reset && member == "texture" && bases.Any(type => type.QualifiedName == InstancedSpriteFields.ComponentType);
        refreshClassDetail();
        string message = LocaleService.Get(childActor ? "INVALID_CHILD_ACTOR_CLASS"
            : texture ? "INVALID_COMPONENT_TEXTURE_RESET" : "COMPONENT_OVERRIDE_FAILED");
        ComponentEditRejected?.Invoke(message.Replace("{name}", component, StringComparison.Ordinal));
    }

    private void setRuntimeComponentMember(string component, string member, JsonNode? value)
    {
        readMapSnapshot();
        string key = "__component:" + component;
        if (!canEditActor || editingContext is null || mapKey is null || layerName is null || runtimeActorId is null
            || getEditableActorData() is null || !FormFields.Any(field => field.Name == member && !field.IsReadOnly)
            || getMapData()?.ReadRuntimeInfo(runtimeActorId)?["schema"]?[key] is not JsonObject descriptor
            || !JsonScalar.Bool(descriptor, "component") || JsonScalar.Bool(descriptor, "readOnly")
            || JsonScalar.String(descriptor["componentName"]) != component)
            return;
        displayedRuntimeValues = null;
        if (!editingContext.SetActorVariable(mapKey, layerName, runtimeActorId, key,
            new JsonObject { [member] = value?.DeepClone() }))
            refreshRuntimeClassDetail();
    }
}
