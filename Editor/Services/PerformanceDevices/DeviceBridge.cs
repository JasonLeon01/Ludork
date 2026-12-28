using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

internal static class DeviceBridge
{
    internal static async Task<PerformanceDeviceScan> ScanAsync(string platform, CancellationToken token)
    {
        bool android = platform == "Android";
        string? studio = android ? AndroidStudioInstallation.FindPath() : findDevEcoStudio();
        if (studio is null || (android && OperatingSystem.IsMacOS()
            && !File.Exists(Path.Combine(studio, "Contents", "MacOS", "studio"))))
            return new([], [PerformanceDevices.Message("PERFORMANCE_DEVICES_NEED_IDE", platform,
                android ? "Android Studio" : "DevEco Studio")]);
        string? tool = android ? findAdb() : ToolProcessRunner.FindOnPath("hdc",
            Path.Combine(studio, "Contents", "sdk", "default", "openharmony", "toolchains"));
        if (tool is null)
            return new([], [PerformanceDevices.Message("PERFORMANCE_DEVICES_NEED_TOOL", platform,
                android ? "ADB" : "HDC")]);
        ToolProcessResult result = await RunAsync(tool, android ? ["devices", "-l"] : ["list", "targets", "-v"],
            token, TimeSpan.FromSeconds(10)).ConfigureAwait(false);
        if (result.ExitCode != 0 || result.StandardOutput.Contains("[Fail]", StringComparison.OrdinalIgnoreCase))
            return new([], [PerformanceDevices.Message("PERFORMANCE_DEVICES_SCAN_FAILED", platform)]);
        return await readDevicesAsync(platform, tool, result.StandardOutput, token).ConfigureAwait(false);
    }

    private static string? findAdb()
    {
        string defaultSdk = OperatingSystem.IsWindows()
            ? Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Android", "Sdk")
            : Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "Library", "Android", "sdk");
        string[] candidates = [directory("ANDROID_SDK_ROOT"), directory("ANDROID_HOME"), defaultSdk];
        string? sdk = candidates.FirstOrDefault(Directory.Exists);
        return sdk is null ? null : ToolProcessRunner.FindOnPath(OperatingSystem.IsWindows() ? "adb.exe" : "adb",
            Path.Combine(sdk, "platform-tools"));
    }

    private static string? findDevEcoStudio()
    {
        string configured = directory("LUDORK_DEVECO_STUDIO");
        string[] candidates = configured.Length > 0 ? [configured] : ["/Applications/DevEco-Studio.app",
            Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "Applications", "DevEco-Studio.app")];
        return candidates.FirstOrDefault(path => File.Exists(Path.Combine(path, "Contents", "MacOS", "devecostudio")));
    }

    private static string directory(string variable)
    {
        string path = Environment.GetEnvironmentVariable(variable)?.Trim() ?? string.Empty;
        if (path == "~" || path.StartsWith("~/", StringComparison.Ordinal))
            return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), path[1..].TrimStart('/'));
        return Path.IsPathFullyQualified(path) ? path : string.Empty;
    }

    private static async Task<PerformanceDeviceScan> readDevicesAsync(string platform, string tool, string output,
        CancellationToken token)
    {
        bool android = platform == "Android";
        Dictionary<string, string> names = new(StringComparer.Ordinal);
        HashSet<string> duplicates = new(StringComparer.Ordinal);
        HashSet<string> diagnostics = new(StringComparer.Ordinal);
        foreach (string line in output.Split('\n', StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries))
        {
            if (line.StartsWith("List of devices attached", StringComparison.Ordinal)
                || line.StartsWith('*') || line == "[Empty]")
                continue;
            string[] fields = line.Split((char[]?)null, StringSplitOptions.RemoveEmptyEntries);
            int status = android ? 1 : 2;
            if (fields.Length <= status || fields[0].StartsWith('-') || fields[0].Any(char.IsControl)
                || (!android && fields[1] is not ("USB" or "TCP" or "UART")))
                continue;
            string id = fields[0];
            if (fields[status] != (android ? "device" : "Connected"))
            {
                diagnostics.Add(PerformanceDevices.Message(fields[status].Equals("unauthorized", StringComparison.OrdinalIgnoreCase)
                    ? "PERFORMANCE_DEVICES_UNAUTHORIZED" : "PERFORMANCE_DEVICES_NOT_READY", platform));
                continue;
            }
            string? name = android
                ? fields.FirstOrDefault(field => field.StartsWith("model:", StringComparison.Ordinal))?[6..].Replace('_', ' ')
                : fields.Length > 3 && !fields[3].Equals("localhost", StringComparison.OrdinalIgnoreCase) ? fields[3] : null;
            if (android && id.StartsWith("emulator-", StringComparison.Ordinal)
                && ushort.TryParse(id.AsSpan(9), out ushort emulatorPort))
                name = PerformanceDevices.Message("PERFORMANCE_DEVICES_EMULATOR", emulatorPort);
            if (!names.TryAdd(id, PerformanceDevices.DisplayName(name, id, platform)))
                duplicates.Add(id);
        }
        if (duplicates.Count > 0)
            diagnostics.Add(PerformanceDevices.Message("PERFORMANCE_DEVICES_NOT_READY", platform));
        string[] ids = names.Keys.Where(id => !duplicates.Contains(id)).ToArray();
        PerformanceDevice[] devices = new PerformanceDevice[ids.Length];
        await EditorValidationBatch.ForEachFileAsync(Enumerable.Range(0, ids.Length).ToArray(),
            async (index, cancellation) =>
            {
                string id = ids[index];
                string name = names[id];
                if (!android && name == platform)
                    name = await harmonyNameAsync(tool, id, name, cancellation).ConfigureAwait(false);
                devices[index] = new(platform, name, (port, ct) => new DevicePortForward(tool, platform, id, port).ConnectAsync(ct));
            }, token).ConfigureAwait(false);
        return new(devices, diagnostics.ToArray());
    }

    private static async Task<string> harmonyNameAsync(string tool, string id, string fallback, CancellationToken token)
    {
        try
        {
            ToolProcessResult result = await RunAsync(tool, ["-t", id, "shell", "param", "get", "const.product.name"],
                token, TimeSpan.FromSeconds(2)).ConfigureAwait(false);
            string name = result.StandardOutput.Trim();
            if (result.ExitCode == 0 && name.Length > 0 && char.IsLetterOrDigit(name[0])
                && !name.StartsWith("Get parameter ", StringComparison.OrdinalIgnoreCase)
                && !name.StartsWith("error:", StringComparison.OrdinalIgnoreCase))
                return PerformanceDevices.DisplayName(name, id, fallback);
        }
        catch (Exception error) when (PerformanceDevices.IsToolError(error))
        {
        }
        return fallback;
    }

    internal static Task<ToolProcessResult> RunAsync(string tool, string[] arguments, CancellationToken token,
        TimeSpan timeout)
    {
        ProcessStartInfo info = ToolchainProcess.CreateStartInfo(tool, arguments);
        info.Environment.Remove("ADB_SERVER_SOCKET");
        info.Environment.Remove("ANDROID_ADB_SERVER_ADDRESS");
        info.Environment.Remove("ANDROID_SERIAL");
        return ToolProcessRunner.CaptureAsync(info, token, timeout);
    }
}
