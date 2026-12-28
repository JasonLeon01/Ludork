using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Net.Sockets;
using System.Threading;
using System.Threading.Tasks;
using System.Xml;

namespace Ludork.Services;

internal static class PerformanceDevices
{
    public static async Task<PerformanceDeviceScan> ScanAsync(CancellationToken token)
    {
        string[] platforms = OperatingSystem.IsMacOS() ? ["Android", "HarmonyOS", "iOS"]
            : OperatingSystem.IsWindows() ? ["Android"] : [];
        PerformanceDeviceScan[] scans = new PerformanceDeviceScan[platforms.Length];
        await EditorValidationBatch.ForEachFileAsync(Enumerable.Range(0, platforms.Length).ToArray(), async (index, ct) =>
        {
            string platform = platforms[index];
            try
            {
                scans[index] = platform == "iOS"
                    ? await IosUsbDevices.ScanAsync(ct).ConfigureAwait(false)
                    : await DeviceBridge.ScanAsync(platform, ct).ConfigureAwait(false);
            }
            catch (Exception error) when (IsToolError(error) || error is SocketException or XmlException or InvalidDataException)
            {
                scans[index] = new([], [platform == "iOS" ? LocaleService.Get("PERFORMANCE_DEVICES_USB_UNAVAILABLE")
                    : Message("PERFORMANCE_DEVICES_SCAN_FAILED", platform)]);
            }
        }, token).ConfigureAwait(false);
        List<PerformanceDevice> devices = [];
        foreach (IGrouping<(string Platform, string Name), PerformanceDevice> group in scans
            .SelectMany(scan => scan.Devices).GroupBy(device => (device.Platform, device.Name)))
        {
            int index = 0;
            foreach (PerformanceDevice device in group)
                devices.Add(group.Count() == 1 ? device : device.WithName($"{device.Name} ({++index})"));
        }
        return new(devices, scans.SelectMany(scan => scan.Diagnostics).Distinct().ToArray());
    }

    internal static string Message(string key, params object[] arguments) =>
        string.Format(CultureInfo.CurrentCulture, LocaleService.Get(key), arguments);

    internal static bool IsToolError(Exception error) =>
        error is Win32Exception or InvalidOperationException or IOException or UnauthorizedAccessException or TimeoutException;

    internal static string DisplayName(string? name, string id, string fallback)
    {
        string value = name?.Trim() ?? string.Empty;
        if (value.Length is 0 or > 100 || value.Any(char.IsControl)
            || value.Contains(id, StringComparison.OrdinalIgnoreCase)
            || value.Replace("-", "", StringComparison.Ordinal).Contains(id, StringComparison.OrdinalIgnoreCase))
            return fallback;
        return value;
    }
}
