using System;
using System.Buffers.Binary;
using System.IO;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

internal sealed class JsonFrameProtocol(
    int maximumBytes,
    string invalidLength,
    string invalidObject,
    Func<Exception> invalidPayload,
    string? endOfStream = null)
{
    private bool validLength(int length) => length > 0 && length <= maximumBytes;

    public async Task<JsonObject> ReadAsync(Stream stream, CancellationToken token)
    {
        byte[] header = new byte[sizeof(int)];
        await readExactlyAsync(stream, header, token).ConfigureAwait(false);
        int length = BinaryPrimitives.ReadInt32LittleEndian(header);
        if (!validLength(length))
            throw new InvalidDataException(invalidLength);
        byte[] payload = new byte[length];
        await readExactlyAsync(stream, payload, token).ConfigureAwait(false);
        return JsonNode.Parse(payload) as JsonObject ?? throw new InvalidDataException(invalidObject);
    }

    private async ValueTask readExactlyAsync(Stream stream, Memory<byte> buffer, CancellationToken token)
    {
        if (endOfStream is null)
            await stream.ReadExactlyAsync(buffer, token).ConfigureAwait(false);
        else if (await stream.ReadAtLeastAsync(buffer, buffer.Length, false, token).ConfigureAwait(false) != buffer.Length)
            throw new EndOfStreamException(endOfStream);
    }

    public async Task WriteAsync(Stream stream, ReadOnlyMemory<byte> payload, CancellationToken token)
    {
        if (!validLength(payload.Length))
            throw invalidPayload();
        byte[] header = new byte[sizeof(int)];
        BinaryPrimitives.WriteInt32LittleEndian(header, payload.Length);
        await stream.WriteAsync(header, token).ConfigureAwait(false);
        await stream.WriteAsync(payload, token).ConfigureAwait(false);
    }
}
