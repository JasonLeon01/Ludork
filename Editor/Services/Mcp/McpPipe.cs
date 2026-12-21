using System.IO;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services.Mcp;

internal static class McpPipe
{
    private static readonly JsonFrameProtocol protocol = new(
        16 * 1024 * 1024,
        "Invalid MCP bridge frame size.",
        "Expected an MCP bridge object.",
        static () => new McpException("too_large", "Payload exceeds 16 MiB. Request a smaller range."));

    public static Task<JsonObject> ReadAsync(Stream stream, CancellationToken token) =>
        protocol.ReadAsync(stream, token);

    public static async Task WriteAsync(Stream stream, JsonObject message, CancellationToken token)
    {
        byte[] bytes = JsonSerializer.SerializeToUtf8Bytes(message);
        await protocol.WriteAsync(stream, bytes, token);
    }
}
