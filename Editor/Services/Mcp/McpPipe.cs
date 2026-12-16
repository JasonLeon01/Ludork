using System;
using System.Buffers.Binary;
using System.IO;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services.Mcp;

internal static class McpPipe
{
    private const int maximumBytes = 16 * 1024 * 1024;

    public static async Task<JsonObject> ReadAsync(Stream stream, CancellationToken token)
    {
        byte[] header = new byte[4];
        await stream.ReadExactlyAsync(header, token);
        int size = BinaryPrimitives.ReadInt32LittleEndian(header);
        if (size is <= 0 or > maximumBytes)
            throw new InvalidDataException("Invalid MCP bridge frame size.");
        byte[] bytes = new byte[size];
        await stream.ReadExactlyAsync(bytes, token);
        return JsonNode.Parse(bytes) as JsonObject ?? throw new InvalidDataException("Expected an MCP bridge object.");
    }

    public static async Task WriteAsync(Stream stream, JsonObject message, CancellationToken token)
    {
        byte[] bytes = JsonSerializer.SerializeToUtf8Bytes(message);
        if (bytes.Length > maximumBytes)
            throw new McpException("too_large", "Payload exceeds 16 MiB. Request a smaller range.");
        byte[] header = new byte[4];
        BinaryPrimitives.WriteInt32LittleEndian(header, bytes.Length);
        await stream.WriteAsync(header, token);
        await stream.WriteAsync(bytes, token);
    }
}
