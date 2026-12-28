using System;
using System.Collections.Generic;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Threading;
using System.Threading.Tasks;
using System.Xml;

namespace Ludork.Services;

internal sealed record PerformanceDeviceScan(IReadOnlyList<PerformanceDevice> Devices, IReadOnlyList<string> Diagnostics);

internal sealed class PerformanceDevice(string platform, string name, Func<int, CancellationToken, Task<Stream>> connect)
{
    public string Platform { get; } = platform;
    public string Name { get; } = name;

    internal PerformanceDevice WithName(string value) => new(Platform, value, connect);

    public async Task<Stream> ConnectAsync(int port, CancellationToken token)
    {
        if (port is <= 0 or > IPEndPoint.MaxPort)
            throw new ArgumentOutOfRangeException(nameof(port));
        token.ThrowIfCancellationRequested();
        using CancellationTokenSource timeout = CancellationTokenSource.CreateLinkedTokenSource(token);
        timeout.CancelAfter(TimeSpan.FromSeconds(6));
        try
        {
            return await connect(port, timeout.Token).ConfigureAwait(false);
        }
        catch (Exception error) when (error is SocketException or TimeoutException or XmlException
            || error is OperationCanceledException && !token.IsCancellationRequested)
        {
            throw new IOException(PerformanceDevices.Message("PERFORMANCE_DEVICES_CONNECT_FAILED", Platform), error);
        }
    }
}
