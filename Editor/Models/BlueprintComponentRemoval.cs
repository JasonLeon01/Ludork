using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Models;

public sealed class BlueprintComponentRemoval
{
    internal BlueprintComponentRemoval(string key, string name, JsonObject component, IReadOnlyList<ComponentOverrideTarget> targets)
    {
        Key = key;
        Name = name;
        Component = (JsonObject)component.DeepClone();
        Targets = targets;
        References = targets.Select(target => target.Tag is null
            ? $"Blueprints/{target.Key}" : $"Maps/{target.Key} · {target.Tag}").ToArray();
    }

    public string Key { get; }
    public string Name { get; }
    public IReadOnlyList<string> References { get; }
    internal JsonObject Component { get; }
    internal IReadOnlyList<ComponentOverrideTarget> Targets { get; }

    internal bool Matches(BlueprintComponentRemoval other) =>
        Key == other.Key && Name == other.Name && JsonNode.DeepEquals(Component, other.Component)
        && Targets.Count == other.Targets.Count && Targets.Zip(other.Targets).All(pair =>
            pair.First.Key == pair.Second.Key && pair.First.Tag == pair.Second.Tag
            && pair.First.Owner == pair.Second.Owner && JsonNode.DeepEquals(pair.First.Values, pair.Second.Values));
}

internal sealed record ComponentOverrideTarget(string Key, string? Tag, string Owner, JsonObject Values);
internal sealed record BlueprintComponentEdit(BlueprintComponentRemoval Original, string? NewName);
