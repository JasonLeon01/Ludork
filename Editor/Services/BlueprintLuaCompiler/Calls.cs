using Ludork.Models;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json;
using System.Text.Json.Nodes;
using static Ludork.Plugin.Abstractions.LuaStringLiteral;

namespace Ludork.Services;

internal sealed partial class BlueprintLuaCompiler
{
    private sealed partial class EventEmitter
    {
        private string call(Node node, Func<Node, int, string> output)
        {
            if (node.IsOwner && owner.Length != 0)
                return after(node, owner);
            LuaNodeMemberMetadata? member = node.Member;
            string module = member?.DeclaringType.ModuleName ?? "";
            bool parent = node.Definition.RuntimePath.StartsWith("super.", StringComparison.Ordinal);
            bool implicitSelf = false;
            List<string> args = [];
            int count = Math.Max(node.Parameters.Count, member?.Parameters.Count ?? 0);
            for (int index = 0; index < count; index++)
            {
                LuaNodeParameterMetadata? parameter = member?.Parameters.ElementAtOrDefault(index);
                LuaMetadataType type = parameter?.Type.Schema ?? LuaMetadataType.Parse("any");
                bool receiver = !parent && index == 0 && parameter?.Name == "self";
                if (node.Inputs.TryGetValue(index, out (Node? Source, int Pin, string? Parameter) link))
                {
                    string value = link.Source is null ? arguments[link.Parameter!] : output(link.Source, link.Pin);
                    args.Add(input(debugInput(index, value), type, module, receiver));
                    continue;
                }
                JsonNode? raw = node.Parameters.ElementAtOrDefault(index) ?? parameter?.DefaultValue;
                if (receiver && raw is null || raw is JsonValue valueNode
                    && valueNode.TryGetValue(out string? text) && text == "self")
                {
                    string target = owner.Length > 0 ? owner : compiler.moduleAlias("GlobalFunctions.Utils") + ".SELF()";
                    if (receiver && compiler.isClass && node.Definition.IsParent)
                        implicitSelf = true;
                    string argument = debugInput(index, target);
                    args.Add(receiver && compiler.isClass && node.Definition.IsParent
                        ? argument : input(argument, type, module, receiver));
                    continue;
                }
                string constant = debugInput(index, stored(node, index, raw, type, module));
                args.Add(receiver ? input(constant, type, module, true) : constant);
            }

            string method = node.Definition.MemberName;
            if (parent)
            {
                string parameters = compiler.debugging ? array([before(node, args)]) : array(args);
                return after(node, $"Runtime.Parent({owner}, {Quote(method)}, {parameters})");
            }
            if (member is null || module.Length == 0)
                throw new InvalidDataException($"{name}: node {node.Index} has no declaring module");
            if (BlueprintCastCatalog.Target(node.Definition.RuntimePath) is string typeName)
            {
                string target = BlueprintReference.IsReference(typeName) ? Quote(typeName) : typeReference(member.Returns[0].Type);
                string value = compiler.debugging ? before(node, args) : args[0];
                return after(node, $"Runtime.Cast({value}, {target})");
            }
            if (implicitSelf && identifier(method))
                return compiler.debugging ? after(node, $"self.{method}({before(node, args)})")
                    : $"self:{method}({string.Join(", ", args.Skip(1))})";
            string targetModule = compiler.moduleAlias(module);
            string path = member.RuntimePath[(module.Length + 1)..];
            string targetFunction = targetModule + string.Concat(path.Split('.').Select(access));
            string argumentsList = compiler.debugging ? before(node, args) : string.Join(", ", args);
            return after(node, $"{targetFunction}({argumentsList})");
        }

        private static string input(string value, LuaMetadataType type, string module, bool receiver) =>
            type.IsAny && !receiver ? value
                : $"Runtime.Input({value}, {schemaLiteral(type)}, {Quote(module)}, {(receiver ? "true" : "false")})";

        private string stored(Node node, int pin, JsonNode? raw, LuaMetadataType type, string module)
        {
            if (raw is null)
                return "nil";
            if (type.Kind == LuaMetadataTypeKind.Named && type.Name is "string" or "file" or "int" or "bool")
                return literal(raw);
            if (literals.TryGetValue((node, pin), out string? reference))
                return reference;
            reference = "constants" + access(uniqueName(compiler.constantNames, name + "_" + node.Label + "_" + pin));
            compiler.constants.Append(reference).Append(" = Runtime.Literal(").Append(literal(raw))
                .Append(", ").Append(schemaLiteral(type)).Append(", ").Append(Quote(module)).Append(")\n");
            if (type.Kind == LuaMetadataTypeKind.Named && type.Name is "sf.Color" or "sf.IntRect" or "sf.FloatRect"
                or "sf.Vector2f" or "sf.Vector2i" or "sf.Vector2u" or "sf.Vector3f" or "sf.Vector3i" or "sf.Vector3u")
                reference += ":copy()";
            else if (requiresCopy(type, raw))
                reference = $"Runtime.CopyLiteral({reference})";
            literals.Add((node, pin), reference);
            return reference;
        }

        private static bool requiresCopy(LuaMetadataType type, JsonNode raw)
        {
            if (type.Kind == LuaMetadataTypeKind.Enum)
                return false;
            if (type.Kind != LuaMetadataTypeKind.Named)
                return true;
            if (type.IsAny)
                return raw.GetValueKind() is JsonValueKind.Array or JsonValueKind.Object or JsonValueKind.String;
            return type.Name is not ("float" or "double" or "number" or "function" or "event" or "nil");
        }

        private static string match(JsonObject mappings, string pin, string result)
        {
            JsonNode? raw = mappings[pin];
            IEnumerable<JsonNode?> values = raw switch
            {
                JsonArray items => items,
                JsonObject map when map["n"] is JsonNode size => Enumerable.Range(1, integer(size))
                    .Select(index => map[index.ToString(System.Globalization.CultureInfo.InvariantCulture)]),
                JsonObject => [],
                _ => [raw],
            };
            string[] conditions = values.Select(value =>
                result + " == " + (value is JsonValue scalar && scalar.TryGetValue(out string? text) && text == "nil"
                    ? "nil" : literal(value, "nil"))).ToArray();
            return conditions.Length == 0 ? "false" : string.Join(" or ", conditions);
        }

        private static string pinName(Node node, int pin) => node.Definition.Ports.First(port =>
            port.Direction == BlueprintGraphPortDirection.Output && port.Kind == BlueprintGraphPortKind.Exec
            && port.PinIndex == pin).Name;

        private static bool hasBranches(Node node) => node.Member?.ExecutionOutputs.Count > 0
            && node.Outputs.Keys.Any(index => pinName(node, index) != "default");

        private void emitStep(int depth)
        {
            line(depth, "if not Runtime.Step() then");
            line(depth + 1, "return");
            line(depth, "end");
        }

        private void emitBranch(Node node, int depth, HashSet<Node> evaluated)
        {
            emitStep(depth);
            string invoke = expression(node, depth, evaluated);
            if (node.Definition.IsLatent)
            {
                emitWatch(node, depth, invoke, false, (level, target) =>
                    emitBranch(target, level, new HashSet<Node>(evaluated)));
                return;
            }
            if (node.Loop is not null)
            {
                emitIteration(node, depth, evaluated, invoke);
                return;
            }
            if (compiler.section == "CommonFunctions")
            {
                line(depth, "return " + invoke);
                return;
            }
            bool branch = hasBranches(node);
            bool inline = branch && node.Outputs.Count == 1 && node.Readers == 0
                && node.Member!.ExecSplit[pinName(node, node.Outputs.Keys.First())] is JsonValue or JsonArray { Count: 1 };
            if (!inline && evaluated.Add(node))
                emitValue(node, depth, invoke);
            if (node.Outputs.Count == 0)
                return;
            if (!branch)
            {
                (int outputPin, Node outputNode) = node.Outputs.First();
                emitEdge(depth, node, outputPin, outputNode);
                emitBranch(outputNode, depth, evaluated);
                return;
            }

            bool first = true;
            foreach ((int pin, Node target) in node.Outputs)
            {
                string output = pinName(node, pin);
                string condition = match(node.Member!.ExecSplit, output, inline ? invoke : node.Results[0]);
                line(depth, (first ? "if " : "elseif ") + condition + " then");
                emitEdge(depth + 1, node, pin, target);
                emitBranch(target, depth + 1, new HashSet<Node>(evaluated));
                first = false;
            }
            line(depth, "end");
        }

        private void emitWatch(Node node, int depth, string operation, bool returnResult, Action<int, Node> emitTarget)
        {
            LuaNodeMemberMetadata member = node.Member!;
            JsonObject states = member.LatentStates.Count > 0 ? member.LatentStates : member.Latent as JsonObject ?? [];
            string prefix = returnResult ? "return " : string.Empty;
            if (node.Outputs.Count == 0)
            {
                line(depth, $"{prefix}Runtime.Watch({operation}, function() end)");
                return;
            }
            string args = compiler.debugging || node.Outputs.Count > 1 ? "state, operation" : "state";
            line(depth, $"{prefix}Runtime.Watch({operation}, function({args})");
            if (compiler.debugging)
                line(depth + 1, "local scope <close> = Debug.Resume(trace, operation)");
            if (node.Outputs.Count > 1)
                line(depth + 1, "local matched = false");
            int emitted = 0;
            foreach ((int pin, Node target) in node.Outputs)
            {
                string condition = match(states, pinName(node, pin), "state");
                line(depth + 1, $"if {condition} then");
                if (emitted > 0)
                {
                    line(depth + 2, "if matched and not Runtime.CanContinue(operation) then");
                    line(depth + 3, "return");
                    line(depth + 2, "end");
                }
                if (++emitted < node.Outputs.Count)
                    line(depth + 2, "matched = true");
                emitEdge(depth + 2, node, pin, target);
                emitTarget(depth + 2, target);
                line(depth + 1, "end");
            }
            line(depth, "end)");
        }

        private void emitIteration(Node node, int depth, HashSet<Node> evaluated, string invoke)
        {
            bool each = node.Loop == "ForEach";
            string item = compiler.allocate("element", "element");
            string index = compiler.allocate("loopIndex", "loopIndex");
            node.Results = each ? [item, index] : [index];
            evaluated.Add(node);
            string outputs = string.Join(", ", node.Results);
            if (!each)
            {
                line(depth, $"local first, last, step = {invoke}");
                invoke = "first, last, step";
            }
            line(depth, $"Runtime.{node.Loop}({invoke},");
            Dictionary<string, Node> branches = node.Outputs.ToDictionary(pair => pinName(node, pair.Key), pair => pair.Value);
            if (branches.TryGetValue("LoopBody", out Node? body))
            {
                line(depth + 1, $"function({outputs})");
                if (compiler.debugging)
                    emitLoopProgress(depth + 2, node, body, outputs, iterationReset(node, body));
                emitBranch(body, depth + 2, new HashSet<Node>(evaluated));
                line(depth + 1, "end,");
            }
            else
                line(depth + 1, "nil,");
            if (branches.TryGetValue("Completed", out Node? completed))
            {
                line(depth + 1, $"function({outputs})");
                emitLoopProgress(depth + 2, node, completed, outputs);
                emitBranch(completed, depth + 2, new HashSet<Node>(evaluated));
                line(depth + 1, "end)");
            }
            else
                line(depth + 1, "function() end)");
        }

        private string expression(Node node, int depth, HashSet<Node> evaluated)
        {
            foreach (Node dependency in node.Dependencies)
                if (evaluated.Add(dependency))
                    emitValue(dependency, depth, expression(dependency, depth, evaluated));
            return call(node, (source, pin) => source.Results[pin]);
        }

        private void emitValue(Node node, int depth, string invoke)
        {
            if (node.IsOwner && owner.Length != 0 && !compiler.debugging)
                node.Results = [owner];
            else if (node.Readers > 0 || hasBranches(node))
            {
                string resultName = node.Member?.Returns.FirstOrDefault()?.Name ?? "";
                node.Results = [compiler.allocate(resultName, node.Label)];
                line(depth, $"local {node.Results[0]} = {invoke}");
            }
            else
                line(depth, invoke);
        }
    }
}
