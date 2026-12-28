using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Net.Sockets;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

internal static class IosUsbDevices
{
    private static readonly UsbMuxClient client = new(new UnixDomainSocketEndPoint("/var/run/usbmuxd"));

    public static async Task<PerformanceDeviceScan> ScanAsync(CancellationToken token)
    {
        Dictionary<string, uint> connected = await client.ListAsync(token).ConfigureAwait(false);
        if (connected.Count == 0)
            return new([], []);
        Dictionary<string, DeviceInfo> details = await xcodeDevicesAsync(token).ConfigureAwait(false);
        List<PerformanceDevice> devices = [];
        bool unavailable = false;
        foreach ((string serial, uint handle) in connected)
        {
            details.TryGetValue(serial, out DeviceInfo? info);
            if (info is { Ios: false })
                continue;
            if (info is { Available: false })
            {
                unavailable = true;
                continue;
            }
            string name = PerformanceDevices.DisplayName(info?.Name, serial, "iOS");
            devices.Add(new("iOS", name, (port, ct) => client.ConnectAsync(serial, handle, port, ct)));
        }
        return new(devices, unavailable ? [PerformanceDevices.Message("PERFORMANCE_DEVICES_NOT_READY", "iOS")] : []);
    }

    private static async Task<Dictionary<string, DeviceInfo>> xcodeDevicesAsync(CancellationToken token)
    {
        Dictionary<string, DeviceInfo> result = new(StringComparer.OrdinalIgnoreCase);
        try
        {
            string? developer = await XcodeToolchainService.FindDeveloperDirectoryAsync(token).ConfigureAwait(false);
            if (developer is null)
                return result;
            ProcessStartInfo start = ToolchainProcess.CreateStartInfo("/usr/bin/xcrun", ["xcdevice", "list", "--timeout", "1"]);
            start.Environment["DEVELOPER_DIR"] = developer;
            ToolProcessResult listing = await ToolProcessRunner.CaptureAsync(start, token, TimeSpan.FromSeconds(4))
                .ConfigureAwait(false);
            if (listing.ExitCode != 0)
                return result;
            using JsonDocument document = JsonDocument.Parse(listing.StandardOutput);
            if (document.RootElement.ValueKind != JsonValueKind.Array)
                return result;
            foreach (JsonElement entry in document.RootElement.EnumerateArray())
            {
                if (entry.ValueKind != JsonValueKind.Object || !entry.TryGetProperty("simulator", out JsonElement simulator)
                    || simulator.ValueKind != JsonValueKind.False || text(entry, "identifier") is not string identifier)
                    continue;
                bool ready = entry.TryGetProperty("available", out JsonElement available)
                    && available.ValueKind == JsonValueKind.True;
                result[UsbMuxClient.Identifier(identifier)] = new(text(entry, "platform") == "com.apple.platform.iphoneos",
                    ready, text(entry, "name") ?? text(entry, "modelName"));
            }
        }
        catch (Exception error) when (error is JsonException || PerformanceDevices.IsToolError(error))
        {
            return result;
        }
        return result;
    }

    private static string? text(JsonElement value, string key) =>
        value.TryGetProperty(key, out JsonElement field) && field.ValueKind == JsonValueKind.String ? field.GetString() : null;

    private sealed record DeviceInfo(bool Ios, bool Available, string? Name);
}
