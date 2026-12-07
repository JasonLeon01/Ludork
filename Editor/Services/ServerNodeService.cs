using System;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

internal static class ServerNodeService
{
    public static async Task<bool> IsAvailableAsync(CancellationToken cancellationToken) =>
        await detectAsync(cancellationToken) is not null;

    public static async Task<ProcessStartInfo> CreateStartInfoAsync(string projectPath, CancellationToken cancellationToken)
    {
        string directory = Path.Combine(projectPath, "Server");
        if (!File.Exists(Path.Combine(directory, "tools", "project.mjs")))
            throw new DirectoryNotFoundException(LocaleService.Get("LUDORK_SERVER_MISSING") + " " + directory);
        ProcessStartInfo info = await detectAsync(cancellationToken)
            ?? throw new InvalidOperationException(LocaleService.Get("LUDORK_SERVER_NODE_REQUIRED"));
        info.WorkingDirectory = directory;
        info.ArgumentList.Clear();
        info.ArgumentList.Add("tools/project.mjs");
        info.RedirectStandardInput = true;
        info.StandardInputEncoding = new UTF8Encoding(false);
        return info;
    }

    private static async Task<ProcessStartInfo?> detectAsync(CancellationToken cancellationToken)
    {
        string path = Environment.GetEnvironmentVariable("PATH") ?? string.Empty;
        if (OperatingSystem.IsMacOS())
            path += ":/opt/homebrew/bin:/usr/local/bin";
        string[] directories = path.Split(Path.PathSeparator, StringSplitOptions.RemoveEmptyEntries)
            .Select(entry => entry.Trim('"')).Where(Path.IsPathFullyQualified).ToArray();
        string? find(string name) => directories.Select(dir => Path.Combine(dir, name)).FirstOrDefault(File.Exists);
        string? node = find(OperatingSystem.IsWindows() ? "node.exe" : "node");
        string? npm = find(OperatingSystem.IsWindows() ? "npm.cmd" : "npm");
        if (node is null || npm is null)
            return null;
        ProcessStartInfo nodeInfo = ToolchainProcess.CreateStartInfo(node, ["--version"]);
        ProcessStartInfo npmInfo = OperatingSystem.IsWindows()
            ? ToolchainProcess.CreateStartInfo(Path.Combine(Environment.SystemDirectory, "cmd.exe"),
                ["/d", "/c", "npm.cmd", "--version"], Path.GetDirectoryName(npm))
            : ToolchainProcess.CreateStartInfo(npm, ["--version"]);
        nodeInfo.Environment["PATH"] = npmInfo.Environment["PATH"] = path;
        try
        {
            TimeSpan timeout = TimeSpan.FromSeconds(10);
            ToolProcessResult version = await ToolProcessRunner.CaptureAsync(nodeInfo, cancellationToken, timeout).ConfigureAwait(false);
            if (version.ExitCode != 0 || !version.StandardOutput.Trim().StartsWith("v24.", StringComparison.Ordinal))
                return null;
            ToolProcessResult result = await ToolProcessRunner.CaptureAsync(npmInfo, cancellationToken, timeout).ConfigureAwait(false);
            return result.ExitCode == 0 && !string.IsNullOrWhiteSpace(result.StandardOutput) ? nodeInfo : null;
        }
        catch (Exception exception) when (exception is Win32Exception or IOException or TimeoutException or InvalidOperationException)
        {
            return null;
        }
    }
}
