using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Services;

internal static class LiveComponentPage
{
    internal static bool TryRead(JsonObject response, LiveComponentList target, int limit, out JsonObject page)
    {
        page = null!;
        if (limit is < 1 or > 64 || target.Member is not ("instances" or "items") || !JsonScalar.Bool(response, "success")
            || JsonScalar.String(response["context"]) != target.Context
            || JsonScalar.String(response["actorId"]) != target.ActorId
            || JsonScalar.String(response["component"]) != target.Component
            || response["page"] is not JsonObject data || JsonScalar.String(data["member"]) != target.Member
            || !JsonScalar.TryGetInt64(data["revision"], out long revision) || revision < 0
            || !JsonScalar.TryGetInt32(data["count"], out int count) || count < 0
            || !JsonScalar.TryGetInt32(data["offset"], out int offset) || offset < 0 || offset >= Math.Max(1, count)
            || !JsonScalar.TryGetInt32(data["selectedId"], out int selected) || selected < 0
            || data.ContainsKey("selectionLost") && (!JsonScalar.TryGetBool(data["selectionLost"], out bool lost) || lost && selected != 0)
            || data["rows"] is not JsonArray rows || rows.Count != Math.Min(limit, count - offset))
            return false;
        HashSet<int> ids = [];
        foreach (JsonNode? item in rows)
        {
            if (item is not JsonObject row || !JsonScalar.TryGetInt32(row["id"], out int id) || id <= 0 || !ids.Add(id)
                || row["value"] is not JsonObject value || !validValue(target.Member, value))
                return false;
        }
        if (selected != 0 && !ids.Contains(selected))
            return false;
        page = data;
        return true;
    }

    private static bool validValue(string member, JsonObject value)
    {
        if (value["color"] is not JsonArray { Count: 4 } color
            || !color.All(channel => JsonScalar.TryGetInt32(channel, out int n) && n is >= 0 and <= 255))
            return false;
        return member switch
        {
            "instances" => value.ContainsKey("textureRect") && InstancedSpriteFields.InstanceError(value, "instance") is null
                && validVector(value["position"]) && validVector(value["scale"]) && validVector(value["origin"])
                && value.ContainsKey("rotation") && JsonScalar.TryGetBool(value["visible"], out _),
            "items" => JsonScalar.String(value["kind"]) is "text" or "image"
                && JsonScalar.TryGetString(value["text"], out _) && JsonScalar.TryGetString(value["image"], out _)
                && JsonScalar.TryGetInt32(value["fontSize"], out int size) && size >= 0,
            _ => false,
        };
    }

    private static bool validVector(JsonNode? value) => value is JsonArray { Count: 2 } vector
        && vector.All(item => JsonScalar.TryGetFiniteNumber(item, out double number) && Math.Abs(number) <= float.MaxValue);
}
