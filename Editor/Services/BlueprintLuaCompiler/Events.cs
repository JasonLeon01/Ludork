using Ludork.Models;
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Services;

internal sealed partial class BlueprintLuaCompiler
{
    private sealed class Node(int index, BlueprintGraphNodeDefinition definition, JsonArray parameters)
    {
        public int Index { get; } = index;
        public BlueprintGraphNodeDefinition Definition { get; } = definition;
        public LuaNodeMemberMetadata? Member => Definition.Member;
        public bool IsOwner => Member?.RuntimePath == "GlobalFunctions.Utils.SELF";
        public string? Loop => Member?.LoopNode?.GetValue<string>();
        public string Label { get; } = (identifier(definition.MemberName) ? definition.MemberName : "node")
            + "_" + index.ToString(CultureInfo.InvariantCulture);
        public JsonArray Parameters { get; } = parameters;
        public SortedDictionary<int, (Node? Source, int Pin, string? Parameter)> Inputs { get; } = [];
        public SortedDictionary<int, Node> Outputs { get; } = [];
        public IEnumerable<Node> Dependencies => Inputs.Values.Select(input => input.Source).OfType<Node>();
        public int Incoming { get; set; }
        public int Readers { get; set; }
        public string[] Results { get; set; } = [];
    }

    private void compileEvents(BlueprintNodeDefinitionSet definitions)
    {
        JsonObject graph = isClass ? (JsonObject)source["graph"]! : source;
        JsonObject events = (JsonObject)graph["nodeGraph"]!;
        JsonObject starts = (JsonObject)graph["startNodes"]!;
        HashSet<string> chunkNames = new(names, StringComparer.Ordinal);
        foreach ((string name, JsonNode? raw) in events.OrderBy(entry => entry.Key, StringComparer.Ordinal))
        {
            JsonObject eventData = (JsonObject)raw!;
            Node[] nodes = readNodes(name, eventData, definitions);
            if (starts[name] is not JsonNode start)
                continue;
            IReadOnlyList<BlueprintGraphEventParameterDefinition> parameters = section == "General"
                ? [new BlueprintGraphEventParameterDefinition("default_0", "eventData", "GlobalCore.GameplayEventData", 0)]
                : definitions.EventParameters.GetValueOrDefault(name) ?? [];
            if (!debugging)
                writeSignature(name, parameters, definitions.RuntimeLookup.GetValueOrDefault("super." + name)?.Member);
            Node entry = nodes[integer(start)];
            entry.Incoming++;
            new EventEmitter(this, name, parameters).Emit(entry);
            names.IntersectWith(chunkNames);
            names.UnionWith(modules.Values);
        }
    }

    private Node[] readNodes(string name, JsonObject data, BlueprintNodeDefinitionSet definitions)
    {
        Node[] nodes = ((JsonArray)data["nodes"]!).Select((raw, index) =>
            new Node(index, definitions.RuntimeLookup[raw!["nodeFunction"]!.GetValue<string>()],
                raw["params"] as JsonArray ?? [])).ToArray();
        foreach (JsonObject link in ((JsonArray)data["links"]!).OfType<JsonObject>())
        {
            int from = integer(link["leftOutPin"]!);
            int to = integer(link["rightInPin"]!);
            Node target = nodes[integer(link["right"]!)];
            if (link["left"] is JsonValue left && left.TryGetValue(out string? parameter))
                target.Inputs.Add(to, (null, from, parameter));
            else
            {
                Node origin = nodes[integer(link["left"]!)];
                if (link["linkType"]!.GetValue<string>() == "Exec")
                {
                    origin.Outputs.Add(from, target);
                    target.Incoming++;
                }
                else
                {
                    origin.Readers++;
                    target.Inputs.Add(to, (origin, from, null));
                }
            }
        }
        int[] consumers = new int[nodes.Length];
        foreach (Node node in nodes)
        {
            if (node.Loop is not (null or "ForEach" or "ForLoop"))
                throw new InvalidDataException($"{section}/{key}.{name}: node {node.Index} uses unsupported loop '{node.Loop}'");
            foreach (Node dependency in node.Dependencies)
                consumers[dependency.Index]++;
        }
        Queue<Node> ready = new(nodes.Where(node => consumers[node.Index] == 0));
        while (ready.TryDequeue(out Node? node))
            foreach (Node dependency in node.Dependencies)
                if (--consumers[dependency.Index] == 0)
                    ready.Enqueue(dependency);
        int cycle = Array.FindIndex(consumers, count => count != 0);
        if (cycle >= 0)
            throw new InvalidDataException($"{section}/{key}.{name}: cyclic data dependency at node {cycle}");
        return nodes;
    }

    private static int integer(JsonNode value) => ((JsonValue)value).TryGetValue(out int number)
        ? number : checked((int)value.GetValue<long>());

    private sealed partial class EventEmitter
    {
        private readonly BlueprintLuaCompiler compiler;
        private readonly string name;
        private readonly Dictionary<string, string> arguments = new(StringComparer.Ordinal);
        private readonly string signature;
        private readonly string owner;
        private readonly string context;
        private readonly string? debugEntry;
        private readonly Dictionary<(Node Node, int Pin), string> literals = [];

        internal EventEmitter(BlueprintLuaCompiler compiler, string name,
            IReadOnlyList<BlueprintGraphEventParameterDefinition> parameters)
        {
            this.compiler = compiler;
            this.name = name;
            foreach (BlueprintGraphEventParameterDefinition parameter in parameters)
                arguments.Add(parameter.ExternalKey, compiler.allocate(parameter.Name, "argument"));
            string args = string.Join(", ", arguments.Values);
            string all = compiler.isClass ? "self" + (args.Length == 0 ? "" : ", " + args) : args;
            context = all.Length == 0 ? "" : ", " + all;
            if (compiler.debugging)
            {
                context = ", trace" + context;
                string graph = stringLiteral(compiler.section + "/" + compiler.key);
                string names = debugArray("parameterNames", parameters.Select(parameter => stringLiteral(parameter.Name)));
                string values = args.Length == 0 ? "" : ", " + args;
                debugEntry = $"local trace <close> = Debug.Enter({graph}, {stringLiteral(name)}, Runtime.Owner(), Runtime.Locals(), {names}{values})";
            }
            owner = compiler.section switch
            {
                "Blueprints" => "self",
                "General" => arguments["default_0"],
                _ => string.Empty,
            };
            string prefix = compiler.isClass ? ":" : ".";
            signature = identifier(name)
                ? $"function {compiler.className}{prefix}{name}({args})"
                : $"{compiler.className}{field(name)} = function({all})";
        }

        private void line(int depth, string source) =>
            compiler.methods.Append(' ', depth * 4).Append(source).Append('\n');

        private static HashSet<Node> collect(Node start, Func<Node, IEnumerable<Node>> next)
        {
            HashSet<Node> result = [];
            Stack<Node> stack = new();
            stack.Push(start);
            while (stack.TryPop(out Node? node))
                if (result.Add(node))
                    foreach (Node adjacent in next(node))
                        stack.Push(adjacent);
            return result;
        }

        private static bool loopsInScope(Node node, HashSet<Node> loops)
        {
            foreach (Node source in collect(node, value => value.Dependencies))
                if (source != node && source.Loop is not null && !loops.Contains(source))
                    return false;
            if (node.Loop is not null)
                loops.Add(node);
            bool valid = node.Outputs.Values.All(target => loopsInScope(target, loops));
            loops.Remove(node);
            return valid;
        }

        internal void Emit(Node entry)
        {
            HashSet<Node> execution = collect(entry, node => node.Outputs.Values);
            HashSet<Node> used = new(execution);
            foreach (Node node in execution)
                used.UnionWith(collect(node, value => value.Dependencies));
            bool suspended = used.Any(node => node.Definition.IsLatent || node.Loop != null);
            bool structured = used.Count <= 48 && arguments.Count <= 64
                && used.All(node => node.Incoming <= 1
                    && (node.Loop is not null || node.Member?.Returns.Count is not > 1)
                    && (!suspended || node.IsOwner || node.Loop is not null || node.Readers + node.Incoming <= 1)
                    && !(node.Outputs.Count > 1 && node.Member?.ExecutionOutputs.Contains("default") == true))
                && (compiler.section != "CommonFunctions" || execution.Count == 1 && !suspended)
                && (!suspended || loopsInScope(entry, []));
            compiler.methods.Append('\n');
            if (!structured)
            {
                emitBlocks(entry, execution, used);
                return;
            }
            line(0, signature);
            emitEntry(1, entry);
            emitBranch(entry, 1, []);
            line(0, "end");
        }
    }
}
