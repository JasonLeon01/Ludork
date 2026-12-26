using Ludork.Models;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Services;

public sealed partial class BlueprintDebugSession
{
    private EditorDocument? document(string graph, out string? member)
    {
        member = null;
        int split = graph.IndexOf('/');
        if (split <= 0 || graph.Contains('\\') || graph.Split('/').Any(part => part is "" or "." or ".."))
            return null;
        string section = graph[..split];
        string key = graph[(split + 1)..];
        if (section == "General")
            return BlueprintDebugGraph.TrySplitMember(graph, out key, out member) ? data.Documents.Find(section, key) : null;
        else if (section is not ("Blueprints" or "CommonFunctions"))
            return null;
        return data.Documents.Find(section, key);
    }

    private JsonObject? graphData(string graph, out EditorDocument? resource)
    {
        resource = document(graph, out string? member);
        if (resource?.InternalData is not JsonObject source)
            return null;
        return resource.Section switch
        {
            "Blueprints" => source["graph"] as JsonObject,
            "General" => ((source["members"] as JsonObject)?[member!] as JsonObject)?["_graph"] as JsonObject,
            _ => source
        };
    }

    internal bool HasGraph(string graph) => graphData(graph, out EditorDocument? resource) is not null
        && resource is not null && isGraphMode(resource);

    private bool isGraphMode(EditorDocument resource) => resource.Section != "Blueprints"
        || !data.BlueprintClasses.ResolveBlueprint(resource.InternalData!, resource.Key).ScriptMixin;

    private static HashSet<int> reachableNodes(JsonObject body, int start)
    {
        if (start < 0 || body["links"] is not JsonArray links)
            return [];
        Dictionary<int, List<int>> execution = [];
        Dictionary<int, List<int>> inputs = [];
        foreach (JsonObject link in links.OfType<JsonObject>())
        {
            if (!JsonScalar.TryGetInt32(link["left"], out int from)
                || !JsonScalar.TryGetInt32(link["right"], out int to))
                continue;
            string? kind = JsonScalar.String(link["linkType"]);
            if (kind is not ("Exec" or "Params"))
                continue;
            bool exec = kind == "Exec";
            Dictionary<int, List<int>> edges = exec ? execution : inputs;
            if (!exec)
                (from, to) = (to, from);
            if (!edges.TryGetValue(from, out List<int>? destinations))
                edges[from] = destinations = [];
            destinations.Add(to);
        }
        HashSet<int> visited = [];
        Stack<int> pending = new();
        pending.Push(start);
        visit(execution);
        foreach (int node in visited)
            pending.Push(node);
        visited.Clear();
        visit(inputs);
        return visited;

        void visit(Dictionary<int, List<int>> edges)
        {
            while (pending.TryPop(out int current))
                if (visited.Add(current) && edges.TryGetValue(current, out List<int>? next))
                    foreach (int index in next)
                        pending.Push(index);
        }
    }

    private BlueprintNodeDefinitionSet definitionsFor(EditorDocument resource)
    {
        BlueprintGraphContext? context = resource.Section == "Blueprints"
            ? new BlueprintGraphContext(resource.InternalData!, resource.Key) : null;
        return catalog.GetNodeDefinitionSet(context);
    }

    private sealed record Target(int Node, string Function, string? Port = null, int Copies = 1,
        int Ordinal = 0, string? Hint = null, bool Removed = false);

    private sealed class Binding(Target target)
    {
        internal Target Current = target;
        internal Target Saved = target;
        internal bool HasNode;
        internal bool Located;
        internal bool Bound;
        internal bool Mapped;
        internal IndexChange? RemovedBy;
    }

    private sealed class NodeList(JsonArray nodes)
    {
        private readonly Dictionary<string, int[]> indices = nodes
            .Select((item, index) => (Name: JsonScalar.String((item as JsonObject)?["nodeFunction"]) ?? "", Index: index))
            .GroupBy(item => item.Name, StringComparer.Ordinal)
            .ToDictionary(group => group.Key, group => group.Select(item => item.Index).ToArray(), StringComparer.Ordinal);
        private readonly Dictionary<int, string> hints = [];
        private readonly Dictionary<string, int> unique = new(StringComparer.Ordinal);

        private void collectHints(int[] copies)
        {
            if (hints.ContainsKey(copies[0]))
                return;
            foreach (int index in copies)
            {
                string hint = EmbeddedContent.Hash(nodes[index]);
                hints[index] = hint;
                if (!unique.TryAdd(hint, index))
                    unique[hint] = -1;
            }
        }

        internal Target? at(int index)
        {
            if (index < 0 || index >= nodes.Count || nodes[index] is not JsonObject node
                || JsonScalar.String(node["nodeFunction"]) is not string function)
                return null;
            int[] copies = indices[function];
            collectHints(copies);
            string? identity = unique[hints[index]] == index ? hints[index] : null;
            return new Target(index, function, Copies: copies.Length, Ordinal: Array.BinarySearch(copies, index), Hint: identity);
        }

        internal Target? locate(Target target, bool mapped)
        {
            if (target.Removed || !indices.TryGetValue(target.Function, out int[]? copies))
                return null;
            if (mapped)
                return at(target.Node) is Target current && current.Function == target.Function ? current : null;
            if (copies.Length == 1 && target.Copies == 1)
                return at(copies[0]);
            if (target.Hint is not null)
            {
                collectHints(copies);
                if (unique.TryGetValue(target.Hint, out int match) && match >= 0 && Array.BinarySearch(copies, match) >= 0)
                    return at(match);
            }
            return copies.Length == target.Copies && target.Ordinal >= 0 && target.Ordinal < copies.Length
                && copies[target.Ordinal] == target.Node ? at(target.Node) : null;
        }
    }

    private sealed record BindingGraph(EditorDocument Resource, string Event, NodeList Nodes,
        HashSet<int> Reachable, BlueprintNodeDefinitionSet Definitions)
    {
        internal string? port(Target target, BlueprintDebugWatch? watch)
        {
            if (target.Node < 0)
            {
                if (watch?.Scope != "parameter")
                    return watch?.Scope;
                if (Resource.Section == "General")
                    return watch.Name == "eventData" && watch.Pin == 0 ? "eventData" : null;
                BlueprintGraphEventParameterDefinition? parameter = Definitions.EventParameters.GetValueOrDefault(Event)?
                    .FirstOrDefault(item => item.Index == watch.Pin && item.Name == watch.Name);
                return parameter?.TypeName;
            }

            if (!Definitions.RuntimeLookup.TryGetValue(target.Function, out BlueprintGraphNodeDefinition? definition))
                return null;
            if (watch is null)
                return definition.Member?.Pure != true && definition.Ports.Any(item =>
                    item.Kind == BlueprintGraphPortKind.Exec && item.Direction == BlueprintGraphPortDirection.Input)
                    ? "Exec" : null;

            BlueprintGraphPortDirection direction = watch.Scope == "input"
                ? BlueprintGraphPortDirection.Input : BlueprintGraphPortDirection.Output;
            BlueprintGraphPortDefinition? pin = definition.Ports.FirstOrDefault(item =>
                item.Direction == direction && item.Kind == BlueprintGraphPortKind.Params && item.PinIndex == watch.Pin);
            return pin is null ? null : EmbeddedContent.Hash(new JsonArray(pin.Name, pin.TypeName));
        }

        internal bool reachable(int index) => index < 0 ? Reachable.Count > 0 : Reachable.Contains(index);
    }

    private BindingGraph? bindingGraph(string graph, string name)
    {
        JsonObject? source = graphData(graph, out EditorDocument? resource);
        if ((source?["nodeGraph"] as JsonObject)?[name] is not JsonObject body || body["nodes"] is not JsonArray nodes
            || resource is null || !isGraphMode(resource))
            return null;
        int start = JsonScalar.Int32((source?["startNodes"] as JsonObject)?[name], -1);
        return new BindingGraph(resource, name, new NodeList(nodes),
            reachableNodes(body, start >= nodes.Count ? -1 : start), definitionsFor(resource));
    }

    internal bool IsExecutable(BlueprintDebugPosition position)
    {
        BindingGraph? graph = bindingGraph(position.Graph, position.Event);
        return graph is not null && graph.Reachable.Contains(position.Node)
            && graph.Nodes.at(position.Node) is Target target && graph.port(target, null) is not null;
    }

    private Binding? createBinding(string key, string name, int index, BlueprintDebugWatch? watch = null)
    {
        BindingGraph? graph = bindingGraph(key, name);
        if (graph is null)
            return null;
        Target? target = index < 0 && watch is not null ? new Target(-1, "") : graph.Nodes.at(index);
        if (target is null || graph.port(target, watch) is not string port)
            return null;
        target = target with { Port = port };
        return new Binding(target)
        {
            HasNode = true,
            Located = true,
            Bound = graph.reachable(index),
            Saved = savedTarget(graph.Resource, key, name, target)
        };
    }

    private static bool refreshTarget(Binding binding, BindingGraph? graph, BlueprintDebugWatch? watch = null)
    {
        Target original = binding.Current;
        Target? resolved = original.Node < 0 ? original : graph?.Nodes.locate(original, binding.Mapped);
        binding.Mapped = false;
        if (graph is null || resolved is null)
        {
            binding.HasNode = binding.Located = binding.Bound = false;
            if (graph is null)
                return false;
        }
        else
        {
            binding.HasNode = true;
            binding.Located = graph.port(resolved, watch) == original.Port;
            binding.Bound = binding.Located && graph.reachable(resolved.Node);
            binding.Current = resolved with { Port = original.Port };
        }
        if (graph.Resource.IsModified || binding.Saved == binding.Current)
            return false;
        binding.Saved = binding.Current;
        return true;
    }
}
