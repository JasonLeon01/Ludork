using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

internal sealed record LiveComponentList(LiveDebugSession Session, string Context, long Connection, string ActorId,
    string Component, string Member)
{
    internal bool IsCurrent => Session.IsCurrent(Context, Connection);

    internal Task<JsonObject> RequestAsync(string operation, int offset, int limit, int rowId = 0,
        string? field = null, JsonNode? value = null, CancellationToken cancellationToken = default)
    {
        if (!IsCurrent)
            return Task.FromResult(new JsonObject { ["success"] = false, ["error"] = "stale_context" });
        JsonObject request = new()
        {
            ["action"] = "componentList", ["actorId"] = ActorId, ["component"] = Component,
            ["member"] = Member, ["operation"] = operation, ["offset"] = offset, ["limit"] = limit
        };
        if (rowId != 0)
            request["rowId"] = rowId;
        if (field is not null)
        {
            request["field"] = field;
            request["value"] = value?.DeepClone();
        }
        return Session.RequestComponentAsync(Context, request, cancellationToken, this);
    }
}
