using System.Collections.Generic;
using System.Linq;

namespace Ludork.Services;

internal sealed partial class BlueprintLuaCompiler
{
    private sealed partial class EventEmitter
    {
        private string jump(Node node, string values = "cache") => $"flow.run_{node.Label}({values}{context})";

        private void emitBlocks(Node entry, HashSet<Node> execution, HashSet<Node> used)
        {
            line(0, "do");
            line(1, "local flow = {}");
            foreach (Node node in used.OrderBy(value => value.Index))
            {
                bool run = execution.Contains(node);
                if (node.Readers > 0)
                {
                    line(1, $"function flow.read_{node.Label}(cache{context})");
                    line(2, $"if cache.{node.Label} == nil then");
                    emitInvocation(node, 3);
                    line(2, "end");
                    line(2, $"return cache.{node.Label}");
                    line(1, "end");
                }
                if (!run)
                    continue;
                line(1, $"function flow.run_{node.Label}(cache{context})");
                emitStep(2);
                if (node.Readers > 0)
                    line(2, $"local result = flow.read_{node.Label}(cache{context})");
                else
                {
                    line(2, $"if cache.{node.Label} == nil then");
                    emitInvocation(node, 3);
                    line(2, "end");
                    line(2, $"local result = cache.{node.Label}");
                }
                if (node.Definition.IsLatent)
                    emitWatch(node, 2, "result[1]", true, (level, target) => line(level, jump(target)));
                else if (node.Loop is not null)
                    emitLoop(node, used);
                else
                    emitNext(node);
                line(1, "end");
            }
            line(1, signature);
            emitEntry(2, entry);
            line(2, "return " + jump(entry, "{}"));
            line(1, "end");
            line(0, "end");
        }

        private void emitInvocation(Node node, int depth)
        {
            foreach (Node dependency in node.Dependencies.Distinct())
                line(depth, $"flow.read_{dependency.Label}(cache{context})");
            foreach ((int inputIndex, (Node? upstream, int pin, _)) in node.Inputs)
            {
                if (upstream is not null && pin > 0)
                {
                    int count = System.Math.Max(node.Parameters.Count, node.Member?.Parameters.Count ?? 0);
                    string prepare = compiler.debugging ? $"Debug.Prepare(trace, {node.Index}, {count}, {inputIndex + 1}) " : "";
                    line(depth, $"if cache.{upstream.Label}.n < {pin + 1} then {prepare}error(\"Output pin out of range for {upstream.Label}\") end");
                }
            }
            string invoke = call(node, (source, pin) => $"cache.{source.Label}[{pin + 1}]");
            line(depth, $"cache.{node.Label} = table.pack({invoke})");
        }

        private void emitNext(Node node)
        {
            if (node.Outputs.Count > 0 && !hasBranches(node))
            {
                (int outputPin, Node outputNode) = node.Outputs.First();
                emitEdge(2, node, outputPin, outputNode);
                line(2, "return " + jump(outputNode));
                return;
            }
            Node? fallback = null;
            int fallbackPin = 0;
            if (node.Outputs.Count > 0)
            {
                line(2, "for index = 1, result.n == 0 and 1 or result.n do");
                foreach ((int pin, Node next) in node.Outputs)
                {
                    string output = pinName(node, pin);
                    if (output == "default")
                    {
                        fallback = next;
                        fallbackPin = pin;
                    }
                    string condition = match(node.Member!.ExecSplit, output, "result[index]");
                    line(3, $"if {condition} then");
                    emitEdge(4, node, pin, next);
                    line(4, "return " + jump(next));
                    line(3, "end");
                }
                line(2, "end");
            }
            if (fallback is not null)
                emitEdge(2, node, fallbackPin, fallback);
            line(2, fallback is null ? "return table.unpack(result, 1, result.n)" : "return " + jump(fallback));
        }

        private void emitLoop(Node node, HashSet<Node> used)
        {
            Node? body = null;
            Node? completed = null;
            foreach ((int pin, Node next) in node.Outputs)
            {
                if (pinName(node, pin) == "LoopBody")
                    body = next;
                else if (pinName(node, pin) == "Completed")
                    completed = next;
            }
            bool each = node.Loop == "ForEach";
            string inputs = each ? "result[1]" : "result[1], result[2], result[3]";
            string outputs = each ? "item, index" : "index";
            line(2, $"return Runtime.{node.Loop}({inputs},");
            if (body is null)
                line(3, "nil,");
            else
            {
                HashSet<Node> reset = iterationReset(node, body);
                line(3, $"function({outputs})");
                emitLoopProgress(4, node, body, outputs, reset);
                line(4, $"local iteration = {{ {node.Label} = table.pack({outputs}) }}");
                foreach (Node source in used.OrderBy(value => value.Index))
                    if (source != node && !reset.Contains(source))
                        line(4, $"iteration.{source.Label} = cache.{source.Label}");
                line(4, "return " + jump(body, "iteration"));
                line(3, "end,");
            }
            line(3, $"function({outputs})");
            emitLoopProgress(4, node, completed, outputs);
            line(4, $"cache.{node.Label} = table.pack({outputs})");
            line(4, "return " + (completed is null ? outputs : jump(completed)));
            line(3, "end)");
        }

        private static HashSet<Node> iterationReset(Node loop, Node body)
        {
            HashSet<Node> bodyNodes = collect(body, node => node.Outputs.Values);
            HashSet<Node> dependencies = [];
            foreach (Node node in bodyNodes)
                dependencies.UnionWith(collect(node, current => current.Dependencies));
            HashSet<Node> preserved = collect(loop, node => node.Dependencies);
            foreach (Node external in dependencies.Where(node => node.Loop is not null && !bodyNodes.Contains(node)))
                preserved.UnionWith(collect(external, node => node.Dependencies));
            dependencies.ExceptWith(preserved);
            dependencies.UnionWith(bodyNodes);
            return dependencies;
        }
    }
}
