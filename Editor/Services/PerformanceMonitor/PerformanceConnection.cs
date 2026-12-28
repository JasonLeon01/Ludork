using System;
using System.Buffers;
using System.Globalization;
using System.IO;
using System.Text;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

internal sealed record PerformanceTarget(
    string Id, PerformanceDevice Device, string ProjectId, string ApplicationId,
    string Version, string Instance)
{
    public override string ToString() => $"{Device.Platform} · {Device.Name} · {Version} — {ApplicationId}";
}

internal sealed class PerformanceConnection : IAsyncDisposable
{
    internal sealed class OccupiedException() : IOException(LocaleService.Get("PERFORMANCE_MONITOR_OCCUPIED"));

    private readonly Stream transport;
    private readonly BufferedStream input;
    private readonly byte[] header = new byte[1024];
    private bool attached;
    private ulong lastSequence;
    private ulong? lastSegment;

    private PerformanceConnection(Stream stream)
    {
        transport = stream;
        input = new BufferedStream(stream, 8192);
    }

    internal static async Task<PerformanceConnection> OpenAsync(
        PerformanceDevice device, string projectId, CancellationToken token)
    {
        int port = RuntimeConstants.ProfilerDevicePortBase
            + int.Parse(projectId.AsSpan(0, 4), NumberStyles.HexNumber, CultureInfo.InvariantCulture)
            % RuntimeConstants.ProfilerDevicePortCount;
        Stream stream = await device.ConnectAsync(port, token).ConfigureAwait(false);
        return new PerformanceConnection(stream);
    }

    internal async Task<PerformanceTarget> IdentifyAsync(PerformanceDevice device, string projectId,
        PerformanceTarget? expected, CancellationToken token)
    {
        string operation = expected is null ? "SCAN" : "ATTACH " + expected.Instance;
        byte[] request = Encoding.ASCII.GetBytes($"LUDORK-PERF/{RuntimeConstants.ProfilerDeviceVersion} {projectId} {operation}\n");
        await transport.WriteAsync(request, token).ConfigureAwait(false);
        string line = await readLineAsync(token).ConfigureAwait(false);
        using JsonDocument document = JsonDocument.Parse(line);
        JsonElement reply = document.RootElement;
        if (reply.ValueKind != JsonValueKind.Object || !reply.TryGetProperty("v", out JsonElement version)
            || version.ValueKind != JsonValueKind.Number || !version.TryGetInt32(out int protocol)
            || protocol != RuntimeConstants.ProfilerDeviceVersion
            || field("projectId") != projectId)
            throw new InvalidDataException();
        string status = field("status");
        if (status == "busy")
            throw new OccupiedException();
        string instance = field("instance");
        string applicationId = field("applicationId");
        string appVersion = field("version");
        if (!Guid.TryParseExact(instance, "N", out _) || applicationId.Length > 256 || appVersion.Length > 138
            || status != (expected is null ? "ready" : "attached")
            || expected is not null && (instance != expected.Instance || applicationId != expected.ApplicationId
                || appVersion != expected.Version || projectId != expected.ProjectId))
            throw new InvalidDataException();
        attached = expected is not null;
        return expected ?? new PerformanceTarget(Guid.NewGuid().ToString("N"), device, projectId,
            applicationId, appVersion, instance);

        string field(string key)
        {
            if (!reply.TryGetProperty(key, out JsonElement item) || item.ValueKind != JsonValueKind.String
                || item.GetString() is not string value || string.IsNullOrWhiteSpace(value)
                || value.AsSpan().ContainsAnyInRange('\0', '\u001f'))
                throw new InvalidDataException();
            return value;
        }
    }

    private async Task<string> readLineAsync(CancellationToken token, int offset = 0)
    {
        for (int index = offset; index < header.Length; index++)
        {
            await input.ReadExactlyAsync(header.AsMemory(index, 1), token).ConfigureAwait(false);
            if (header[index] == '\n')
                return Encoding.UTF8.GetString(header, 0, index);
        }
        throw new InvalidDataException();
    }

    internal async Task<(PerformanceSample Sample, ulong Skipped, bool Reset)> ReadAsync(CancellationToken token)
    {
        await input.ReadExactlyAsync(header.AsMemory(0, 1), token).ConfigureAwait(false);
        using CancellationTokenSource timeout = CancellationTokenSource.CreateLinkedTokenSource(token);
        timeout.CancelAfter(TimeSpan.FromSeconds(6));
        string line = await readLineAsync(timeout.Token, 1).ConfigureAwait(false);
        string[] fields = line.Split(' ');
        if (fields.Length != 4 || fields[0] != "SAMPLE"
            || !ulong.TryParse(fields[1], NumberStyles.None, CultureInfo.InvariantCulture, out ulong sequence)
            || sequence <= lastSequence
            || !ulong.TryParse(fields[2], NumberStyles.None, CultureInfo.InvariantCulture, out ulong segment)
            || !int.TryParse(fields[3], NumberStyles.None, CultureInfo.InvariantCulture, out int length)
            || length is <= 0 or > RuntimeConstants.ProfilerDevicePayloadBytes)
            throw new InvalidDataException();

        byte[] bytes = ArrayPool<byte>.Shared.Rent(length);
        try
        {
            await input.ReadExactlyAsync(bytes.AsMemory(0, length), timeout.Token).ConfigureAwait(false);
            if (!PerformanceSample.TryParse(Encoding.UTF8.GetString(bytes, 0, length),
                    out PerformanceSample sample, out string? diagnostic)
                || diagnostic is not null || sample.SampleFrames != RuntimeConstants.ProfilerSampleFrames
                || sample.MainFrames.Count != sample.SampleFrames
                || sample.LogicTicks.Count > RuntimeConstants.ProfilerMaxLogicTicks)
                throw new InvalidDataException();
            ulong skipped = sequence - lastSequence - 1;
            bool reset = lastSegment != segment;
            lastSequence = sequence;
            lastSegment = segment;
            return (sample, skipped, reset);
        }
        finally
        {
            ArrayPool<byte>.Shared.Return(bytes);
        }
    }

    public async ValueTask DisposeAsync()
    {
        await using (input.ConfigureAwait(false))
        {
            if (!attached)
                return;
            attached = false;
            using CancellationTokenSource timeout = new(TimeSpan.FromMilliseconds(500));
            try
            {
                await transport.WriteAsync("DETACH\n"u8.ToArray(), timeout.Token).ConfigureAwait(false);
            }
            catch (Exception error) when (error is IOException or OperationCanceledException or ObjectDisposedException)
            {
            }
        }
    }
}
