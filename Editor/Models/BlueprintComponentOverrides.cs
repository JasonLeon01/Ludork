using Ludork.Services;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Models;

internal static class BlueprintComponentOverrides
{
    internal static bool IsSprite(ResolvedBlueprintField component) =>
        component.Metadata?.ComponentBases.Any(type => type.QualifiedName == InstancedSpriteFields.ComponentType) == true;

    internal static bool MatchesTypeDefault(ResolvedBlueprintClass defaults, JsonObject attrs, string member,
        JsonNode? value, bool sprites)
        => defaults.GetField(member) is { Metadata.HasDefaultValue: true } field
            && JsonNode.DeepEquals(value, field.Value)
            && (!sprites || member != "materialParameters" || !attrs.TryGetPropertyValue("material", out JsonNode? material)
                || JsonNode.DeepEquals(material, defaults.GetField("material")?.Value));

    internal static bool MatchesDefault(ResolvedBlueprintField component, string member, JsonNode? value,
        JsonNode? inherited)
        => value is not null and not JsonArray { Count: 0 }
            && !(member == "materialParameters" && value is JsonObject { Count: 0 })
            && inherited is JsonObject defaults && defaults.TryGetPropertyValue(member, out JsonNode? baseline)
            && (member != "materialParameters" || !IsSprite(component)
                || JsonNode.DeepEquals(defaults["material"], component.Value?["material"]))
            && JsonNode.DeepEquals(value, baseline);

    internal static bool Set(JsonObject overrides, ResolvedBlueprintField component, string member, JsonNode? value, bool reset)
    {
        JsonObject members = overrides[component.Name] as JsonObject ?? [];
        if (!SetMember(members, component, member, value, reset))
            return false;
        if (members.Count == 0)
            overrides.Remove(component.Name);
        else if (members.Parent is null)
            overrides[component.Name] = members;
        return true;
    }

    internal static bool SetMember(JsonObject members, ResolvedBlueprintField component, string member, JsonNode? value, bool reset)
    {
        if (reset)
        {
            if (!members.Remove(member))
                return false;
        }
        else
        {
            if (members.TryGetPropertyValue(member, out JsonNode? previous) && JsonNode.DeepEquals(previous, value))
                return false;
            members[member] = value?.DeepClone();
        }
        if (member == "material" && IsSprite(component))
            members.Remove("materialParameters");
        return true;
    }
}
