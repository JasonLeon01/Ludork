using Ludork.Models;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Runtime.CompilerServices;
using System.Text.Json.Nodes;

namespace Ludork.Services;

public sealed partial class BlueprintDebugSession
{
    private sealed record IndexChange(string Graph, string Event, int[] Forward, int[] Backward, object SavedAtEdit)
    {
        internal bool Applied;
    }

    private sealed class GraphEdit(BlueprintDebugSession session, EditorDocument resource, IndexChange change) : IDisposable
    {
        internal EditorDocument Resource => resource;
        internal IndexChange Change => change;
        internal DocumentHistoryEntry? Previous { get; } = resource.UndoEntries.LastOrDefault();
        private readonly long revision = resource.LastContentChangeRevision;

        public void Dispose()
        {
            session.pendingEdit = null;
            if (resource.LastContentChangeRevision == revision)
                return;
            if (resource.Gesture is null)
                session.remember(this);
            else
                session.pendingGesture = this;
            session.mapIndices(change, true);
            session.refreshBindings();
            session.notify();
        }
    }

    private readonly ConditionalWeakTable<DocumentHistoryEntry, IndexChange> indexChanges = new();
    private readonly ConditionalWeakTable<EditorDocumentState, object> savedVersions = new();
    private GraphEdit? pendingEdit;
    private GraphEdit? pendingGesture;

    internal IDisposable? TrackIndices(string graph, BlueprintGraphDocument view)
    {
        if (IsActive || disposed || view.GetIndexChanges() is not { } indices
            || indices.Forward.Length + indices.Backward.Length == 0 && bindings.Count + watches.Count == 0
            || document(graph, out _) is not EditorDocument resource)
            return null;
        return pendingEdit = new GraphEdit(this, resource,
            new IndexChange(graph, view.EventName, indices.Forward, indices.Backward,
                savedVersions.GetOrCreateValue(resource.SavedState)));
    }

    private void remember(GraphEdit edit)
    {
        if (edit.Resource.UndoEntries.LastOrDefault() is DocumentHistoryEntry entry && !ReferenceEquals(entry, edit.Previous))
            indexChanges.AddOrUpdate(entry, edit.Change);
    }

    private void onHistoryChanged(object? sender, EditorDocumentsChangedEventArgs args)
    {
        if (pendingGesture is GraphEdit edit && edit.Resource.Gesture is null)
        {
            pendingGesture = null;
            remember(edit);
        }
        foreach (EditorDocument resource in args.AffectedDocuments)
        {
            if (resource.IsModified || resource.Section is not ("Blueprints" or "General" or "CommonFunctions"))
                continue;
            EditorDocumentState saved = resource.SavedState;
            if (resource.UndoEntries.LastOrDefault() is DocumentHistoryEntry undo && !ReferenceEquals(undo.After, saved))
                savedVersions.AddOrUpdate(undo.After, savedVersions.GetOrCreateValue(saved));
            if (resource.RedoEntries.LastOrDefault() is DocumentHistoryEntry redo && !ReferenceEquals(redo.Before, saved))
                savedVersions.AddOrUpdate(redo.Before, savedVersions.GetOrCreateValue(saved));
        }
    }

    private void replayIndexChange(EditorDocument resource)
    {
        if (resource.RedoEntries.LastOrDefault() is DocumentHistoryEntry undo
            && indexChanges.TryGetValue(undo, out IndexChange? undone) && undone.Applied)
            mapIndices(undone, false);
        else if (resource.UndoEntries.LastOrDefault() is DocumentHistoryEntry redo
            && indexChanges.TryGetValue(redo, out IndexChange? redone) && !redone.Applied)
            mapIndices(redone, true);
    }

    private void mapIndices(IndexChange change, bool forward)
    {
        change.Applied = forward;
        int[] indices = forward ? change.Forward : change.Backward;
        foreach (BlueprintBreakpoint point in breakpoints)
            if (point.Position.Graph == change.Graph && point.Position.Event == change.Event)
                move(bindings[point.Id]);
        foreach (BlueprintDebugWatch watch in watches)
            if (watch.Graph == change.Graph && watch.Event == change.Event && watch.Node >= 0)
                move(watchBindings[watch]);

        void move(Binding binding)
        {
            if (ReferenceEquals(binding.RemovedBy, change))
            {
                binding.Current = binding.Current with { Removed = false };
                binding.RemovedBy = null;
                binding.Mapped = true;
                return;
            }
            int node = binding.Current.Node;
            if (!binding.HasNode || node < 0)
                return;
            if (change.Forward.Length + change.Backward.Length == 0)
            {
                binding.Mapped = true;
                return;
            }
            if (node >= indices.Length)
                return;
            int next = indices[node];
            if (next < 0)
            {
                binding.Current = binding.Current with { Removed = true };
                binding.RemovedBy = change;
            }
            else
                binding.Current = binding.Current with { Node = next };
            binding.Mapped = true;
        }
    }

    private Target savedTarget(EditorDocument resource, string key, string name, Target target)
    {
        if (!resource.IsModified || target.Node < 0)
            return target;
        JsonObject? source = resource.SavedState.InternalData;
        if (resource.Section == "Blueprints")
            source = source?["graph"] as JsonObject;
        else if (BlueprintDebugGraph.TrySplitMember(key, out _, out string member))
            source = source?["members"]?[member]?["_graph"] as JsonObject;
        Target absent = target with { Removed = true };
        if (source?["nodeGraph"]?[name]?["nodes"] is not JsonArray nodes)
            return absent;
        object savedVersion = savedVersions.GetOrCreateValue(resource.SavedState);
        bool createdSinceSave = false;
        int? index = previous(resource.UndoEntries, true) ?? previous(resource.RedoEntries, false);
        if (index < 0 || index is null && createdSinceSave)
            return absent;
        NodeList saved = new(nodes);
        Target? resolved = saved.locate(target with { Node = index ?? target.Node }, index.HasValue);
        return resolved is null ? absent : resolved with { Port = target.Port };

        int? previous(List<DocumentHistoryEntry> history, bool undo)
        {
            int node = target.Node;
            for (int i = history.Count - 1; i >= 0; i--)
            {
                DocumentHistoryEntry entry = history[i];
                if (node >= 0 && indexChanges.TryGetValue(entry, out IndexChange? change)
                    && change.Graph == key && change.Event == name
                    && change.Forward.Length + change.Backward.Length != 0)
                {
                    int[] indices = undo ? change.Backward : change.Forward;
                    if (node >= indices.Length)
                        return null;
                    node = indices[node];
                    if (node < 0 && undo)
                        createdSinceSave = ReferenceEquals(change.SavedAtEdit, savedVersion);
                }
                EditorDocumentState state = undo ? entry.Before : entry.After;
                if (ReferenceEquals(state, resource.SavedState)
                    || savedVersions.TryGetValue(state, out object? version) && ReferenceEquals(version, savedVersion))
                    return node;
            }
            return null;
        }
    }
}
