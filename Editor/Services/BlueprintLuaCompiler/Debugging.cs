using System.Collections.Generic;
using System.Globalization;
using System.Linq;

namespace Ludork.Services;

internal sealed partial class BlueprintLuaCompiler
{
    private sealed partial class EventEmitter
    {
        private void emitEntry(int depth, Node entry)
        {
            if (debugEntry is null)
                return;
            line(depth, debugEntry);
            emitEdge(depth, null, 0, entry);
        }

        private void emitEdge(int depth, Node? source, int pin, Node target)
        {
            if (compiler.debugging)
                line(depth, $"Debug.Edge(trace, {source?.Index ?? -1}, {pin}, {target.Index})");
        }

        private string debugInput(int pin, string value) =>
            compiler.debugging ? $"Debug.Input(trace, Debug.Pin({pin + 1}), {value})" : value;

        private static string before(Node node, List<string> args)
        {
            string pure = node.Member?.Pure == true ? "true" : "false";
            string values = args.Count == 0 ? "" : ", " + string.Join(", ", args);
            string trace = $"Debug.Prepare(trace, {node.Index}, {args.Count})";
            return $"Debug.Before({trace}, {node.Index}, {pure}{values})";
        }

        private string after(Node node, string invocation) => compiler.debugging && node.Loop is null
            ? $"Debug.After(trace, {node.Index}, {invocation})" : invocation;

        private void emitResume(int depth)
        {
            if (compiler.debugging)
                line(depth, "local scope <close> = Debug.Resume(trace)");
        }

        private string debugArray(string suffix, IEnumerable<string> values)
        {
            string reference = "constants" + access(uniqueName(compiler.constantNames, name + "_" + suffix));
            compiler.constants.Append(reference).Append(" = ").Append(array(values)).Append('\n');
            return reference;
        }

        private void emitLoopProgress(int depth, Node node, Node? target, string outputs, HashSet<Node>? reset = null)
        {
            if (!compiler.debugging)
                return;
            emitResume(depth);
            if (reset is not null)
            {
                string indices = debugArray(node.Label + "_reset", reset.Select(value => value.Index).Order()
                    .Select(index => index.ToString(CultureInfo.InvariantCulture)));
                line(depth, $"Debug.Iteration(trace, {node.Index}, {indices})");
            }
            line(depth, $"Debug.After(trace, {node.Index}, {outputs})");
            if (target is not null)
            {
                string output = reset is null ? "Completed" : "LoopBody";
                emitEdge(depth, node, node.Outputs.Keys.First(pin => pinName(node, pin) == output), target);
            }
        }
    }
}
