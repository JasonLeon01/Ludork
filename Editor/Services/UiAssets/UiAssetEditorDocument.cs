using Ludork.Models;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Runtime.CompilerServices;
using System.Text.Json.Nodes;

namespace Ludork.Services.UiAssets;

public sealed class UiAssetEditorDocument : IDisposable
{
    private static readonly ConditionalWeakTable<EditorDocument, GestureOwnership> gestureOwners = new();
    private readonly ProjectDataStore gameData;
    private readonly UiAssetEditingService editing;
    private JsonObject data;
    private JsonObject? gestureStart;
    private long gestureId;
    private readonly EditorDocument? resourceDocument;
    private readonly string initialAssetKey;
    private string assetKey => resourceDocument is null ? initialAssetKey : resourceDocument.Key;
    private bool gestureChanged;
    private bool committing;

    private UiAssetEditorDocument(
        ProjectDataStore gameData,
        UiControlRegistryService controlRegistry,
        string assetKey,
        JsonObject data)
    {
        this.gameData = gameData;
        editing = new UiAssetEditingService(gameData, controlRegistry);
        initialAssetKey = assetKey;
        resourceDocument = gameData.GetDocument("UI", assetKey);
        this.data = (JsonObject)data.DeepClone();
        if (resourceDocument is not null)
        {
            resourceDocument.Changed += onResourceChanged;
            resourceDocument.DiskReloaded += onDiskReloaded;
        }
        gameData.Documents.Changed += onRegistryChanged;
    }

    public event EventHandler? Changed;

    internal IReadOnlyList<JsonDataEdit>? LastEdits { get; private set; }

    public EditorDocument? ResourceDocument => resourceDocument;
    public string AssetKey => assetKey;
    public string DocumentKey => "UiAsset:" + assetKey;
    public string Title => assetKey;
    public JsonObject Data => data;
    public bool IsGestureActive => gestureStart is not null && gameData.IsHistoryGestureActive(gestureId);

    public static UiAssetEditorDocument? Create(
        ProjectDataStore gameData,
        UiControlRegistryService controlRegistry,
        string key)
    {
        string normalizedKey = NormalizeKey(key);
        return gameData.UiAssets.UiAssetsData.TryGetValue(normalizedKey, out UiAssetSnapshot? asset)
            ? new UiAssetEditorDocument(gameData, controlRegistry, normalizedKey, asset.ToJson())
            : null;
    }

    public static string NormalizeKey(string key)
    {
        return UiAssetSchema.NormalizeAssetKey(key);
    }

    public bool Rekey(string key)
    {
        string normalizedKey = NormalizeKey(key);
        if (normalizedKey.Length == 0
            || !gameData.UiAssets.UiAssetsData.ContainsKey(normalizedKey))
        {
            return false;
        }
        return string.Equals(assetKey, normalizedKey, StringComparison.Ordinal);
    }

    public bool Reload()
    {
        endGesture();
        if (resourceDocument?.Data is not JsonObject stored)
            return false;
        data = stored;
        editing.Invalidate();
        gestureStart = null;
        LastEdits = null;
        Changed?.Invoke(this, EventArgs.Empty);
        return true;
    }

    public void BeginGesture()
    {
        finishOtherGesture();
        if (IsGestureActive)
            return;
        gestureId = gameData.BeginHistoryGesture(clearGestureState);
        gestureStart = (JsonObject)data.DeepClone();
        gestureChanged = false;
        if (resourceDocument is not null)
            gestureOwners.GetOrCreateValue(resourceDocument).Owner = this;
    }

    public bool CommitGesture()
    {
        bool changed = gestureChanged && gestureStart is not null && !JsonNode.DeepEquals(gestureStart, data);
        endGesture();
        return changed;
    }

    public void CancelGesture()
    {
        if (IsGestureActive && gestureStart is JsonObject start)
        {
            data = start;
            commitWorking();
        }
        endGesture();
    }

    public bool Flush()
    {
        return CommitGesture();
    }

    private void finishOtherGesture()
    {
        if (resourceDocument is not null
            && gestureOwners.TryGetValue(resourceDocument, out GestureOwnership? ownership)
            && ownership.Owner is UiAssetEditorDocument owner && !ReferenceEquals(owner, this))
        {
            owner.CommitGesture();
        }
    }

    private void endGesture()
    {
        gameData.EndHistoryGesture(gestureId);
        clearGestureState();
    }

    private void clearGestureState()
    {
        gestureId = 0;
        gestureStart = null;
        gestureChanged = false;
        if (resourceDocument is not null && gestureOwners.TryGetValue(resourceDocument, out GestureOwnership? ownership)
            && ReferenceEquals(ownership.Owner, this))
        {
            ownership.Owner = null;
        }
    }

    public JsonObject? FindNode(string nodeName)
    {
        return findNode(getRoot(), nodeName);
    }

    public JsonObject? FindParent(string nodeName)
    {
        JsonObject? root = getRoot();
        return root is null ? null : findParent(root, nodeName);
    }

    public string? AddControl(
        string? selectedNodeName,
        string controlId,
        out UiAssetEditingService.Failure failure,
        int? index = null)
    {
        gameData.BreakHistoryGesture();
        if (!editing.TryCreateControl(
                this,
                selectedNodeName,
                controlId,
                out JsonObject? parent,
                out JsonObject? node,
                out failure)
            || parent is null
            || node is null)
        {
            return null;
        }
        string name = createUniqueName(JsonScalar.String(node, "name", string.Empty));
        node["name"] = name;
        JsonArray children = ensureArray(parent, "children");
        children.Insert(Math.Clamp(index ?? children.Count, 0, children.Count), node);
        commitWorking();
        return name;
    }

    public bool DeleteNode(string nodeName)
    {
        gameData.BreakHistoryGesture();
        JsonObject? root = getRoot();
        JsonObject? target = FindNode(nodeName);
        if (root is null
            || target is null
            || string.Equals(JsonScalar.String(root, "name", string.Empty), nodeName, StringComparison.Ordinal))
        {
            return false;
        }
        HashSet<string> removedNames = enumerateNodes(target)
            .Select(node => JsonScalar.String(node, "name", string.Empty))
            .ToHashSet(StringComparer.Ordinal);
        bool removed = removeNode(root, nodeName, out _);
        if (!removed)
            return false;
        removeAnimationsForTargets(removedNames);
        commitWorking();
        return true;
    }

    public string? DuplicateNode(string nodeName)
    {
        gameData.BreakHistoryGesture();
        if (!CanDuplicateNode(nodeName))
            return null;
        JsonObject? source = FindNode(nodeName);
        JsonObject? parent = FindParent(nodeName);
        if (source is null
            || parent is null
            || parent["children"] is not JsonArray children)
        {
            return null;
        }
        int sourceIndex = children.IndexOf(source);
        if (sourceIndex < 0)
            return null;
        JsonObject copy = (JsonObject)source.DeepClone();
        HashSet<string> names = enumerateNodes()
            .Select(node => JsonScalar.String(node, "name", string.Empty))
            .Where(name => name.Length != 0)
            .ToHashSet(StringComparer.Ordinal);
        Dictionary<string, string> replacements = new Dictionary<string, string>(StringComparer.Ordinal);
        replaceCloneNames(copy, names, replacements);
        children.Insert(sourceIndex + 1, copy);
        duplicateAnimationsForTargets(replacements);
        commitWorking();
        return JsonScalar.String(copy, "name", string.Empty);
    }

    public bool CanDuplicateNode(string nodeName)
    {
        return editing.CanDuplicateNode(this, nodeName);
    }

    public bool MoveNode(string nodeName, string parentName, int index, JsonObject? reparentSlot = null)
    {
        gameData.BreakHistoryGesture();
        if (!editing.TryGetMoveLocation(this, nodeName, parentName, index, out int targetIndex))
        {
            return false;
        }
        JsonObject node = FindNode(nodeName)!;
        JsonObject sourceParent = FindParent(nodeName)!;
        JsonObject destination = FindNode(parentName)!;
        JsonArray sourceChildren = (JsonArray)sourceParent["children"]!;
        bool changedParent = !ReferenceEquals(sourceParent, destination);
        if (changedParent && reparentSlot is null)
            return false;
        sourceChildren.Remove(node);
        if (changedParent)
            node["slot"] = reparentSlot!.DeepClone();
        JsonArray children = ensureArray(destination, "children");
        children.Insert(targetIndex, node);
        commitWorking();
        return true;
    }

    public bool MoveWithinParent(string nodeName, int direction)
    {
        return editing.TryGetSiblingMoveLocation(this, nodeName, direction, out string parentName, out int index)
            && MoveNode(nodeName, parentName, index);
    }

    public bool TryGetIndentLocation(string nodeName, out string parentName, out int index)
    {
        return editing.TryGetIndentLocation(this, nodeName, out parentName, out index);
    }

    public bool TryGetOutdentLocation(string nodeName, out string parentName, out int index)
    {
        return editing.TryGetOutdentLocation(this, nodeName, out parentName, out index);
    }

    public bool TryGetDropLocation(
        string nodeName,
        string targetNodeName,
        UiAssetEditingService.DropPosition position,
        out string parentName,
        out int index)
    {
        return editing.TryGetDropLocation(this, nodeName, targetNodeName, position, out parentName, out index);
    }

    public bool TryGetControlDropLocation(
        string controlId,
        string targetNodeName,
        UiAssetEditingService.DropPosition position,
        out string parentName,
        out int index,
        out UiAssetEditingService.Failure failure)
    {
        return editing.TryGetControlDropLocation(this, controlId, targetNodeName, position,
            out parentName, out index, out failure);
    }

    public bool RenameNode(string nodeName, string name)
    {
        gameData.BreakHistoryGesture();
        JsonObject? node = FindNode(nodeName);
        string value = name.Trim();
        if (node is null
            || value.Length == 0
            || string.Equals(JsonScalar.String(node, "name", string.Empty), value, StringComparison.Ordinal)
            || enumerateNodes()
                .Any(candidate => !ReferenceEquals(candidate, node)
                    && string.Equals(JsonScalar.String(candidate, "name", string.Empty), value, StringComparison.Ordinal)))
        {
            return false;
        }
        node["name"] = value;
        renameAnimationTarget(nodeName, value);
        commitWorking();
        return true;
    }

    public bool SetNodeProperty(string nodeName, string propertyId, JsonNode? value)
    {
        JsonObject? node = FindNode(nodeName);
        if (node is null || isNestedAsset(node))
            return false;
        List<JsonDataEdit> edits = [createNodeEdit(node, ["properties", propertyId], value)];
        if (propertyId == "material" && !JsonNode.DeepEquals(node["properties"]?[propertyId], value))
            edits.Add(createNodeEdit(node, ["properties", "materialParameters"], new JsonObject()));
        return applyEdits(edits);
    }

    public bool SetNodeEditorProperty(string nodeName, string propertyId, JsonNode? value)
    {
        JsonObject? node = FindNode(nodeName);
        return node is not null && !isNestedAsset(node)
            && applyEdits([createNodeEdit(node, ["editor", propertyId], value)]);
    }

    public bool SetNodeSlot(string nodeName, JsonObject slot)
    {
        JsonObject? node = FindNode(nodeName);
        return node is not null && !ReferenceEquals(node, getRoot())
            && applyEdits([createNodeEdit(node, ["slot"], slot)]);
    }

    public bool SetDesignSize(double width, double height)
    {
        if (!double.IsFinite(width) || !double.IsFinite(height) || width <= 0 || height <= 0)
            return false;
        width = Math.Round(width);
        height = Math.Round(height);
        if (width < 1 || height < 1 || width > int.MaxValue || height > int.MaxValue)
            return false;
        int logicalWidth = (int)width;
        int logicalHeight = (int)height;
        List<JsonDataEdit> edits =
        [
            new(JsonDataEdit.Operation.Set, ["designSize"], new JsonObject
            {
                ["width"] = logicalWidth,
                ["height"] = logicalHeight,
            }),
        ];
        JsonObject? root = getRoot();
        if (root is not null && string.Equals(JsonScalar.String(root, "controlId", string.Empty), "Engine.Canvas", StringComparison.Ordinal))
            edits.Add(createNodeEdit(root, ["properties", "size"], new JsonArray(logicalWidth, logicalHeight)));
        return applyEdits(edits);
    }

    public bool SetPalette(bool exposed, string displayName, string category)
    {
        return applyEdits([new(JsonDataEdit.Operation.Set, ["palette"], new JsonObject
        {
            ["exposed"] = exposed,
            ["displayName"] = displayName.Trim(),
            ["category"] = category.Trim(),
        })]);
    }

    public bool SetAnimations(JsonArray animations)
    {
        gameData.BreakHistoryGesture();
        return applyEdits([new(JsonDataEdit.Operation.Set, ["animations"], animations)]);
    }

    internal bool SetAnimationValue(int animationIndex, IReadOnlyList<object> path, JsonNode? value)
    {
        if (data["animations"] is not JsonArray animations || animationIndex < 0 || animationIndex >= animations.Count)
            return false;
        if (path.Count == 0)
            gameData.BreakHistoryGesture();
        return applyEdits([new(JsonDataEdit.Operation.Set, new object[] { "animations", animationIndex }.Concat(path), value)]);
    }

    private JsonDataEdit createNodeEdit(JsonObject node, IReadOnlyList<object> path, JsonNode? value)
    {
        return new JsonDataEdit(JsonDataEdit.Operation.Set, EditorJsonEdits.Path(data, node).Concat(path), value);
    }

    private bool applyEdits(IReadOnlyList<JsonDataEdit> edits)
    {
        finishOtherGesture();
        JsonDataEdit[] changed = edits.Where(edit => edit.Changes(data)).ToArray();
        if (changed.Length == 0)
            return false;
        committing = true;
        bool applied;
        try
        {
            applied = gameData.UiAssets.ApplyUiAssetEdits(assetKey, changed, this);
            if (applied)
            {
                foreach (JsonDataEdit edit in changed)
                    edit.Apply(data);
            }
        }
        finally
        {
            committing = false;
        }
        if (!applied)
            return false;
        gestureChanged |= IsGestureActive;
        editing.Invalidate();
        LastEdits = changed;
        Changed?.Invoke(this, EventArgs.Empty);
        return true;
    }

    private bool commitWorking()
    {
        if (resourceDocument?.InternalData is not JsonObject stored
            || JsonNode.DeepEquals(stored, data))
        {
            return false;
        }
        finishOtherGesture();
        gestureChanged |= IsGestureActive;
        editing.Invalidate();
        committing = true;
        try
        {
            gameData.UiAssets.UpdateUiAsset(assetKey, data);
        }
        finally
        {
            committing = false;
        }
        LastEdits = null;
        Changed?.Invoke(this, EventArgs.Empty);
        return true;
    }

    public void Dispose()
    {
        endGesture();
        gameData.Documents.Changed -= onRegistryChanged;
        if (resourceDocument is not null)
        {
            resourceDocument.Changed -= onResourceChanged;
            resourceDocument.DiskReloaded -= onDiskReloaded;
        }
    }

    private void onDiskReloaded(object? sender, EventArgs args) => Reload();

    private void onResourceChanged(object? sender, EventArgs args)
    {
        if (committing || resourceDocument?.LastChange is not EditorDocumentLiveChange change
            || ReferenceEquals(change.Origin, this))
            return;
        endGesture();
        if (change.Edits is IReadOnlyList<JsonDataEdit> edits)
        {
            foreach (JsonDataEdit edit in edits)
                edit.Apply(data);
            editing.Invalidate();
            LastEdits = edits;
            Changed?.Invoke(this, EventArgs.Empty);
        }
        else if (!Reload())
        {
            data = [];
            editing.Invalidate();
            LastEdits = null;
            Changed?.Invoke(this, EventArgs.Empty);
        }
    }

    private void onRegistryChanged(object? sender, EditorDocumentsChangedEventArgs args)
    {
        if (args.AffectsSection("UI"))
            editing.Invalidate();
        if (!committing && gestureStart is not null && !IsGestureActive)
            endGesture();
    }

    private sealed class GestureOwnership
    {
        public UiAssetEditorDocument? Owner { get; set; }
    }

    private JsonObject? getRoot()
    {
        return data["root"] as JsonObject;
    }

    private IEnumerable<JsonObject> enumerateNodes()
    {
        JsonObject? root = getRoot();
        return root is null ? [] : enumerateNodes(root);
    }

    private static IEnumerable<JsonObject> enumerateNodes(JsonObject node)
    {
        yield return node;
        if (node["children"] is not JsonArray children)
            yield break;
        foreach (JsonObject child in children.OfType<JsonObject>())
        {
            foreach (JsonObject nested in enumerateNodes(child))
                yield return nested;
        }
    }

    private string createUniqueName(string preferredName)
    {
        HashSet<string> names = enumerateNodes()
            .Select(node => JsonScalar.String(node, "name", string.Empty))
            .Where(name => name.Length != 0)
            .ToHashSet(StringComparer.Ordinal);
        return createUniqueName(preferredName, names);
    }

    private static string createUniqueName(string preferredName, ISet<string> names)
    {
        string baseName = new string((preferredName ?? string.Empty)
            .Where(character => char.IsLetterOrDigit(character) || character == '_')
            .ToArray());
        if (baseName.Length == 0)
            baseName = "Widget";
        if (!names.Contains(baseName))
            return baseName;
        int suffix = 2;
        while (names.Contains(baseName + suffix))
            suffix++;
        return baseName + suffix;
    }

    private static void replaceCloneNames(
        JsonObject node,
        ISet<string> names,
        IDictionary<string, string> replacements)
    {
        string previous = JsonScalar.String(node, "name", string.Empty);
        string name = createUniqueName(previous, names);
        node["name"] = name;
        names.Add(name);
        replacements[previous] = name;
        if (node["children"] is not JsonArray children)
            return;
        foreach (JsonObject child in children.OfType<JsonObject>())
            replaceCloneNames(child, names, replacements);
    }

    private JsonArray animations()
    {
        return ensureArray(data, "animations");
    }

    private void renameAnimationTarget(string previous, string next)
    {
        foreach (JsonObject animation in animations().OfType<JsonObject>())
        {
            if (string.Equals(JsonScalar.String(animation, "target", string.Empty), previous, StringComparison.Ordinal))
                animation["target"] = next;
        }
    }

    private void removeAnimationsForTargets(ISet<string> targets)
    {
        JsonArray values = animations();
        for (int index = values.Count - 1; index >= 0; index--)
        {
            if (values[index] is JsonObject animation
                && targets.Contains(JsonScalar.String(animation, "target", string.Empty)))
            {
                values.RemoveAt(index);
            }
        }
    }

    private void duplicateAnimationsForTargets(IReadOnlyDictionary<string, string> replacements)
    {
        JsonArray values = animations();
        JsonArray copies = new JsonArray();
        foreach (JsonObject animation in values.OfType<JsonObject>())
        {
            string target = JsonScalar.String(animation, "target", string.Empty);
            if (!replacements.TryGetValue(target, out string? replacement))
                continue;
            JsonObject copy = (JsonObject)animation.DeepClone();
            copy["target"] = replacement;
            copies.Add(copy);
        }
        foreach (JsonNode? copy in copies)
            values.Add(copy?.DeepClone());
    }

    private static JsonObject? findNode(JsonObject? node, string nodeName)
    {
        if (node is null)
            return null;
        if (string.Equals(JsonScalar.String(node, "name", string.Empty), nodeName, StringComparison.Ordinal))
            return node;
        if (isNestedAsset(node) || node["children"] is not JsonArray children)
            return null;
        foreach (JsonObject child in children.OfType<JsonObject>())
        {
            JsonObject? result = findNode(child, nodeName);
            if (result is not null)
                return result;
        }
        return null;
    }

    private static JsonObject? findParent(JsonObject node, string nodeName)
    {
        if (isNestedAsset(node) || node["children"] is not JsonArray children)
            return null;
        foreach (JsonObject child in children.OfType<JsonObject>())
        {
            if (string.Equals(JsonScalar.String(child, "name", string.Empty), nodeName, StringComparison.Ordinal))
                return node;
            JsonObject? result = findParent(child, nodeName);
            if (result is not null)
                return result;
        }
        return null;
    }

    private static bool removeNode(
        JsonObject parent,
        string nodeName,
        out JsonObject? removed)
    {
        if (isNestedAsset(parent) || parent["children"] is not JsonArray children)
        {
            removed = null;
            return false;
        }
        for (int index = 0; index < children.Count; index++)
        {
            if (children[index] is not JsonObject child)
                continue;
            if (string.Equals(JsonScalar.String(child, "name", string.Empty), nodeName, StringComparison.Ordinal))
            {
                children.RemoveAt(index);
                removed = child;
                return true;
            }
            if (removeNode(child, nodeName, out removed))
                return true;
        }
        removed = null;
        return false;
    }

    private static bool isNestedAsset(JsonObject node)
    {
        return JsonScalar.String(node, "controlId", string.Empty).StartsWith("Project:", StringComparison.Ordinal);
    }

    private static JsonArray ensureArray(JsonObject parent, string name)
    {
        if (parent[name] is JsonArray value)
            return value;
        JsonArray result = new();
        parent[name] = result;
        return result;
    }
}
