using Ludork.Models;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Models;

internal sealed class BlueprintGraphClipboardNode
{
    private BlueprintGraphClipboardNode(
        BlueprintGraphNodeDefinition definition,
        string title,
        string description,
        JsonObject rawData,
        JsonArray parameters,
        double x,
        double y,
        bool isResolved)
    {
        Definition = definition;
        Title = title;
        Description = description;
        RawData = rawData;
        Parameters = parameters;
        X = x;
        Y = y;
        IsResolved = isResolved;
    }

    public BlueprintGraphNodeDefinition Definition { get; }
    public string Title { get; }
    public string Description { get; }
    public JsonObject RawData { get; }
    public JsonArray Parameters { get; }
    public double X { get; }
    public double Y { get; }
    public bool IsResolved { get; }

    public static BlueprintGraphClipboardNode FromModel(BlueprintGraphNode node)
    {
        IReadOnlyList<BlueprintGraphPortDefinition> ports = node.Inputs
            .Concat(node.Outputs)
            .Select(port => new BlueprintGraphPortDefinition(
                port.Name,
                port.Kind,
                port.Direction,
                port.PinIndex,
                port.TypeName,
                port.ParameterIndex,
                port.SupportsEditor,
                port.HasUnsetDefault ? null : port.Value,
                port.Meta,
                port.ResolveEnum))
            .ToArray();
        BlueprintGraphNodeDefinition definition = new(
            node.NodeFunction,
            ports, declaringType: node.Inputs.FirstOrDefault()?.DeclaringType);
        JsonArray parameters = node.Parameters.DeepClone() as JsonArray ?? [];
        foreach (BlueprintGraphPort port in node.Inputs)
        {
            if (port.Kind != BlueprintGraphPortKind.Params
                || port.ParameterIndex is not int parameterIndex)
            {
                continue;
            }
            while (parameters.Count <= parameterIndex)
                parameters.Add(null);
            parameters[parameterIndex] = port.Value?.DeepClone();
        }
        return new BlueprintGraphClipboardNode(
            definition,
            node.Title,
            node.Description,
            node.RawData.DeepClone() as JsonObject ?? [],
            parameters,
            node.X,
            node.Y,
            node.IsResolved);
    }
}
