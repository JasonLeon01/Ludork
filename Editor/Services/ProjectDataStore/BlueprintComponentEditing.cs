using Ludork.Models;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json.Nodes;
using System.Threading.Tasks;

namespace Ludork.Services;

public sealed partial class ProjectDataStore
{
    public Task<BlueprintComponentRemoval> PreviewBlueprintComponentRemovalAsync(string key, string name,
        IProgress<EditorOperationProgress>? progress = null)
        => runResourceOperationAsync(store => store.inspectComponent(key, name), _ => false, progress, "EDIT_OPERATION_VALIDATING");

    public Task<bool> RemoveBlueprintComponentAsync(BlueprintComponentRemoval removal,
        IProgress<EditorOperationProgress>? progress = null)
        => runResourceOperationAsync(store => store.changeComponent(removal, null), result => result, progress, "EDIT_OPERATION_DELETING");

    public Task<bool> RenameBlueprintComponentAsync(string key, string name, string newName,
        IProgress<EditorOperationProgress>? progress = null)
        => runResourceOperationAsync(store => store.changeComponent(store.inspectComponent(key, name), newName),
            result => result, progress);

    internal string CreateBlueprintComponentName(string key, string preferred, IEnumerable<string> existingNames)
        => MapTagService.MakeUnique(preferred, componentNames(key, existingNames).Contains);

    private HashSet<string> componentNames(string key, IEnumerable<string> existingNames)
    {
        HashSet<string> names = new(existingNames, StringComparer.Ordinal);
        foreach (string child in blueprintFamily(normalizeJsonKey(key)))
            if (sections["Blueprints"][child]["components"] is JsonArray items)
                foreach (JsonObject item in items.OfType<JsonObject>())
                    if (JsonScalar.String(item["name"]) is string name)
                        names.Add(name);
        return names;
    }

    internal HashSet<string> blueprintFamily(string key)
    {
        HashSet<string> affected = new(StringComparer.Ordinal) { key };
        Dictionary<string, List<string>> children = new(StringComparer.Ordinal);
        foreach ((string child, JsonObject data) in sections["Blueprints"])
        {
            string? parent = JsonScalar.String(data["parent"]);
            if (!BlueprintReference.IsReference(parent))
                continue;
            string parentKey = BlueprintReference.NormalizeKey(parent);
            if (!children.TryGetValue(parentKey, out List<string>? list))
                children[parentKey] = list = [];
            list.Add(child);
        }
        Queue<string> pending = new();
        pending.Enqueue(key);
        while (pending.TryDequeue(out string? parentKey))
            if (children.TryGetValue(parentKey, out List<string>? list))
                foreach (string child in list)
                    if (affected.Add(child))
                        pending.Enqueue(child);

        return affected;
    }

    private BlueprintComponentRemoval inspectComponent(string key, string name)
    {
        key = normalizeJsonKey(key);
        JsonObject? blueprint = GetDocument("Blueprints", key)?.InternalData;
        if (blueprint?["components"] is not JsonArray components
            || components.OfType<JsonObject>().SingleOrDefault(item => JsonScalar.String(item["name"]) == name) is not JsonObject component)
            throw new InvalidDataException($"Blueprints/{key}: no local component '{name}'");
        HashSet<string> affected = blueprintFamily(key);
        List<ComponentOverrideTarget> targets = [];
        foreach (string child in affected.Order(StringComparer.Ordinal))
        {
            JsonObject data = sections["Blueprints"][child];
            if (child != key && data["componentOverrides"]?[name] is JsonObject values)
                targets.Add(new(child, null, JsonScalar.String(data["parent"])!, (JsonObject)values.DeepClone()));
        }
        BlueprintMapValidationInput[] inputs = getBlueprintMapKeys().Select(mapKey => captureBlueprintMap(mapKey)).ToArray();
        List<ComponentOverrideTarget>[] mapTargets = EditorValidationBatch.RunFiles(inputs, input =>
        {
            List<ComponentOverrideTarget> found = [];
            JsonObject map = input.Data ?? readMapBlueprintData(input.Path);
            if (map["BPClassVarChanged"] is not JsonObject changes)
                return found;
            foreach (MapDataService.MapActorCollection collection in WorldDataService.enumerateActorCollections(map))
            {
                foreach (JsonObject actor in collection.Actors.OfType<JsonObject>())
                {
                    string tag = JsonScalar.String(actor, "tag", string.Empty)!;
                    string? owner = JsonScalar.String(actor["bp"]);
                    if (BlueprintReference.IsReference(owner) && affected.Contains(BlueprintReference.NormalizeKey(owner))
                        && changes[tag]?["componentOverrides"]?[name] is JsonObject values)
                        found.Add(new(input.Key, tag, owner!, (JsonObject)values.DeepClone()));
                }
            }
            return found;
        }, loadCancellationToken);
        foreach (List<ComponentOverrideTarget> found in mapTargets)
            targets.AddRange(found.OrderBy(item => item.Tag, StringComparer.Ordinal));
        return new BlueprintComponentRemoval(key, name, component, targets);
    }

    private bool changeComponent(BlueprintComponentRemoval original, string? newName)
    {
        if (newName == original.Name)
            return false;
        if (newName is not null && componentNames(original.Key, BlueprintClasses.Resolve(
            BlueprintReference.ToReference(original.Key)).Components.Select(component => component.Name)).Contains(newName))
            throw BlueprintAttributeSchema.Error(original.Key, $"duplicate component name '{newName}'");
        if (newName is null && !original.Matches(inspectComponent(original.Key, original.Name)))
            throw componentInputsChanged();
        JsonObject candidate = GetDocument("Blueprints", original.Key)!.Data!;
        JsonArray entries = candidate["components"]!.AsArray();
        JsonObject local = entries.OfType<JsonObject>().Single(item => JsonScalar.String(item["name"]) == original.Name);
        if (newName is null)
            entries.Remove(local);
        else
            local["name"] = newName;
        return commitResourceChange("Blueprints", original.Key, original.Key, candidate,
            componentEdit: new BlueprintComponentEdit(original, newName));
    }

    private static InvalidOperationException componentInputsChanged() =>
        new(LocaleService.Get("EDIT_OPERATION_INPUTS_CHANGED"));

    private void applyComponentReferences(BlueprintComponentEdit edit, bool replaying, bool undo,
        Dictionary<EditorDocument, (string Key, JsonObject Data)> changes)
    {
        BlueprintComponentRemoval original = edit.Original;
        string? from = undo ? edit.NewName : original.Name;
        string? to = undo ? original.Name : edit.NewName;
        IReadOnlyList<ComponentOverrideTarget> targets = original.Targets;
        if (edit.NewName is not null && replaying)
            targets = inspectComponent(original.Key, from!).Targets;
        string[] maps = targets.Where(item => item.Tag is not null).Select(item => item.Key)
            .Distinct(StringComparer.Ordinal).ToArray();
        Maps.LoadMaps(maps, (_, map) =>
        {
            if (map is null)
                throw componentInputsChanged();
        });
        foreach (ComponentOverrideTarget target in targets)
        {
            EditorDocument document = GetDocument(target.Tag is null ? "Blueprints" : "Maps", target.Key)
                ?? throw componentInputsChanged();
            if (!changes.TryGetValue(document, out (string Key, JsonObject Data) change))
                changes[document] = change = (target.Key, document.Data ?? throw componentInputsChanged());
            JsonObject data = change.Data;
            JsonObject container = data;
            if (target.Tag is string tag)
            {
                if (!WorldDataService.enumerateActorCollections(data).SelectMany(group => group.Actors.OfType<JsonObject>())
                    .Any(actor => JsonScalar.String(actor["tag"]) == tag && JsonScalar.String(actor["bp"]) == target.Owner))
                    throw componentInputsChanged();
                JsonObject root = (data["BPClassVarChanged"] ??= new JsonObject()).AsObject();
                container = (root[tag] ??= new JsonObject()).AsObject();
            }
            else if (JsonScalar.String(data["parent"]) != target.Owner)
                throw componentInputsChanged();
            JsonObject overrides = (container["componentOverrides"] ??= new JsonObject()).AsObject();
            if (from is not null && (!JsonNode.DeepEquals(overrides[from], target.Values) || !overrides.Remove(from)))
                throw componentInputsChanged();
            if (to is not null)
            {
                if (overrides.ContainsKey(to))
                    throw componentInputsChanged();
                overrides[to] = target.Values.DeepClone();
            }
            if (overrides.Count == 0)
                container.Remove("componentOverrides");
            if (target.Tag is string actor && container.Count == 0)
            {
                JsonObject root = data["BPClassVarChanged"]!.AsObject();
                root.Remove(actor);
                if (root.Count == 0)
                    data.Remove("BPClassVarChanged");
            }
        }
    }
}
