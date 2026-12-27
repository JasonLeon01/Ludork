using System.Collections.Generic;
using System.Text.Json.Nodes;

namespace Ludork.Models;

public sealed class BlueprintFieldMetadata
{
    public BlueprintFieldMetadata(
        string name,
        LuaTypeReference type,
        bool hasDefaultValue,
        JsonNode? defaultValue,
        JsonObject meta,
        LuaTypeReference declaringType
    )
    {
        Name = name;
        Type = type;
        HasDefaultValue = hasDefaultValue;
        DefaultValue = defaultValue?.DeepClone();
        Meta = (JsonObject)meta.DeepClone();
        DeclaringType = declaringType;
    }

    public string Name { get; }
    public LuaTypeReference Type { get; }
    public bool HasDefaultValue { get; }
    public JsonNode? DefaultValue { get; }
    internal IReadOnlyList<LuaTypeReference> ComponentBases { get; init; } = [];
    internal IReadOnlyList<LuaTypeReference> UniqueComponentBases { get; init; } = [];
    public JsonObject Meta { get; }
    public bool IsReadOnly => Meta["ReadOnly"] is JsonValue value && value.TryGetValue(out bool flag) && flag;
    public LuaTypeReference DeclaringType { get; }
}
