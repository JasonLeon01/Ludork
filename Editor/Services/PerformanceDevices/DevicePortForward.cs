using System;
using System.Globalization;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

internal sealed class DevicePortForward(string tool, string platform, string id, int port)
{
    private readonly bool android = platform == "Android";
    private readonly string remote = "tcp:" + port.ToString(CultureInfo.InvariantCulture);
    private readonly int localPort = availablePort();
    private readonly TaskCompletionSource<bool> checkForRule = new(TaskCreationOptions.RunContinuationsAsynchronously);
    private Task? cleanup;
    private string Local => "tcp:" + localPort.ToString(CultureInfo.InvariantCulture);

    private static int availablePort()
    {
        using Socket socket = new(AddressFamily.InterNetwork, SocketType.Stream, ProtocolType.Tcp);
        socket.Bind(new IPEndPoint(IPAddress.Loopback, 0));
        return ((IPEndPoint)socket.LocalEndPoint!).Port;
    }

    public async Task<Stream> ConnectAsync(CancellationToken token)
    {
        token.ThrowIfCancellationRequested();
        AppDomain.CurrentDomain.ProcessExit += onExit;
        Socket? socket = null;
        try
        {
            ToolProcessResult result = await DeviceBridge.RunAsync(tool, android
                ? ["-s", id, "forward", "--no-rebind", Local, remote]
                : ["-t", id, "fport", Local, remote], token, TimeSpan.FromSeconds(5)).ConfigureAwait(false);
            bool success = result.ExitCode == 0 && (android
                || result.StandardOutput.Contains("Forwardport result:OK", StringComparison.OrdinalIgnoreCase));
            checkForRule.SetResult(success || result.ExitCode == 0
                && !result.StandardOutput.Contains("[Fail]", StringComparison.OrdinalIgnoreCase));
            if (!success)
                throw new IOException(PerformanceDevices.Message("PERFORMANCE_DEVICES_FORWARD_FAILED", platform));
            socket = new Socket(AddressFamily.InterNetwork, SocketType.Stream, ProtocolType.Tcp);
            socket.NoDelay = true;
            await socket.ConnectAsync(IPAddress.Loopback, localPort, token).ConfigureAwait(false);
            return new ForwardedDeviceStream(socket, releaseAsync);
        }
        catch (Exception error)
        {
            socket?.Dispose();
            bool interrupted = checkForRule.TrySetResult(true);
            await releaseAsync().ConfigureAwait(false);
            token.ThrowIfCancellationRequested();
            if (interrupted && PerformanceDevices.IsToolError(error))
                throw new IOException(PerformanceDevices.Message("PERFORMANCE_DEVICES_FORWARD_FAILED", platform), error);
            throw;
        }
    }

    private void onExit(object? sender, EventArgs args) => releaseAsync().GetAwaiter().GetResult();

    private Task releaseAsync()
    {
        lock (checkForRule)
            return cleanup ??= releaseCoreAsync();
    }

    private async Task releaseCoreAsync()
    {
        try
        {
            if (await checkForRule.Task.ConfigureAwait(false))
                await removeAsync().ConfigureAwait(false);
        }
        finally
        {
            AppDomain.CurrentDomain.ProcessExit -= onExit;
        }
    }

    private async Task removeAsync()
    {
        TimeSpan timeout = TimeSpan.FromSeconds(2);
        for (int attempt = 0; attempt < 2; ++attempt)
        {
            try
            {
                ToolProcessResult rules = await DeviceBridge.RunAsync(tool,
                    android ? ["forward", "--list"] : ["fport", "ls"], CancellationToken.None, timeout).ConfigureAwait(false);
                if (rules.ExitCode != 0)
                    continue;
                if (!ownsRule(rules.StandardOutput))
                    return;
                ToolProcessResult removal = await DeviceBridge.RunAsync(tool,
                    android ? ["-s", id, "forward", "--remove", Local] : ["-t", id, "fport", "rm", Local, remote],
                    CancellationToken.None, timeout).ConfigureAwait(false);
                if (removal.ExitCode == 0 && !removal.StandardOutput.Contains("[Fail]", StringComparison.OrdinalIgnoreCase))
                    return;
            }
            catch (Exception error) when (PerformanceDevices.IsToolError(error))
            {
            }
        }
    }

    private bool ownsRule(string output)
    {
        foreach (string line in output.Split('\n', StringSplitOptions.RemoveEmptyEntries))
        {
            string[] fields = line.Split((char[]?)null, StringSplitOptions.RemoveEmptyEntries);
            if (fields.Length >= 3 && fields[0] == id && fields[1] == Local && fields[2] == remote
                && (android || fields.Length >= 4 && fields[3] == "[Forward]"))
                return true;
        }
        return false;
    }
}
