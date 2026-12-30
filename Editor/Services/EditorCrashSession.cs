using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;

namespace Ludork.Services;

public static class EditorCrashSession
{
    public const string SessionPathEnvironmentVariable = "LUDORK_CRASH_SESSION";
    public const string LauncherManagedEnvironmentVariable = "LUDORK_LAUNCHER_MANAGED";
    public const string DisableMonitorEnvironmentVariable = "LUDORK_DISABLE_CRASH_MONITOR";

    private const int MaxRetainedSessions = 10;
    private static readonly UTF8Encoding utf8 = new(false);
    private static readonly object syncRoot = new();
    private static string? activeSessionPath;
    private static bool crashRecorded;
    private static string? crashSource;
    private static string? crashFilePath;
    private static string? startedAt;
    private static bool fallbackMonitorStarted;

    public static string? ActiveSessionPath
    {
        get
        {
            lock (syncRoot)
                return activeSessionPath;
        }
    }

    public static void StartDesktop()
    {
        lock (syncRoot)
        {
            crashRecorded = false;
            crashSource = null;
            crashFilePath = null;
            fallbackMonitorStarted = false;
            startedAt = DateTimeOffset.Now.ToString("yyyy-MM-dd HH:mm:ss.fff zzz", CultureInfo.InvariantCulture);

            string? resolvedPath = resolveSessionPath(createDefaultIfMissing: true);
            if (resolvedPath is null)
                return;
            activeSessionPath = resolvedPath;
            pruneOldSessions(Path.GetDirectoryName(resolvedPath)!, resolvedPath);
            writeStateLocked("running");
        }
    }

    public static void MarkForwarded()
    {
        lock (syncRoot)
        {
            string? path = activeSessionPath ?? resolveSessionPath(createDefaultIfMissing: false);
            if (path is null)
                return;
            writeRawState(path, "forwarded", null, null, startedAt);
        }
    }

    public static void MarkCrashed(string source, string? crashPath)
    {
        lock (syncRoot)
        {
            crashRecorded = true;
            crashSource = source;
            crashFilePath = crashPath;
            string? path = activeSessionPath ?? resolveSessionPath(createDefaultIfMissing: false);
            if (path is null)
                return;
            activeSessionPath = path;
            writeStateLocked("crashed");
        }
    }

    public static void MarkCleanExit()
    {
        lock (syncRoot)
        {
            if (crashRecorded || activeSessionPath is null)
                return;
            writeStateLocked("clean");
        }
    }

    public static void StartFallbackMonitorIfNeeded()
    {
        string? sessionPath;
        lock (syncRoot)
        {
            if (fallbackMonitorStarted || activeSessionPath is null)
                return;
            if (string.Equals(Environment.GetEnvironmentVariable(LauncherManagedEnvironmentVariable), "1", StringComparison.Ordinal)
                || string.Equals(Environment.GetEnvironmentVariable(DisableMonitorEnvironmentVariable), "1", StringComparison.Ordinal))
            {
                return;
            }
            fallbackMonitorStarted = true;
            sessionPath = activeSessionPath;
        }

        string? executablePath = Environment.ProcessPath;
        if (string.IsNullOrWhiteSpace(executablePath) || !File.Exists(executablePath))
            return;

        ProcessStartInfo startInfo = new(executablePath)
        {
            UseShellExecute = false,
            CreateNoWindow = true,
        };
        startInfo.ArgumentList.Add("--crash-monitor");
        startInfo.ArgumentList.Add("--pid");
        startInfo.ArgumentList.Add(Environment.ProcessId.ToString(CultureInfo.InvariantCulture));
        startInfo.ArgumentList.Add("--session");
        startInfo.ArgumentList.Add(sessionPath);
        startInfo.Environment.Remove(SessionPathEnvironmentVariable);
        startInfo.Environment.Remove(LauncherManagedEnvironmentVariable);

        try
        {
            using Process? process = Process.Start(startInfo);
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException or System.ComponentModel.Win32Exception)
        {
            EditorLog.Warning("Crash", "Failed to start fallback crash monitor.", exception);
        }
    }

    public static EditorCrashSessionData? Read(string? sessionPath)
    {
        if (string.IsNullOrWhiteSpace(sessionPath) || !File.Exists(sessionPath))
            return null;
        try
        {
            Dictionary<string, string> values = new(StringComparer.OrdinalIgnoreCase);
            foreach (string rawLine in File.ReadAllLines(sessionPath, utf8))
            {
                int separator = rawLine.IndexOf('=');
                if (separator <= 0)
                    continue;
                string key = rawLine[..separator].Trim();
                string value = rawLine[(separator + 1)..].Trim();
                values[key] = value;
            }

            string status = values.TryGetValue("status", out string? rawStatus) && !string.IsNullOrWhiteSpace(rawStatus)
                ? rawStatus.ToLowerInvariant()
                : "running";
            int? processId = values.TryGetValue("pid", out string? rawPid)
                && int.TryParse(rawPid, NumberStyles.Integer, CultureInfo.InvariantCulture, out int parsedPid)
                ? parsedPid
                : null;
            bool? isDevelopment = values.TryGetValue("dev", out string? rawDev)
                && bool.TryParse(rawDev, out bool parsedDev)
                ? parsedDev
                : null;

            return new EditorCrashSessionData(
                sessionPath,
                status,
                processId,
                readOptional(values, "version"),
                isDevelopment,
                readOptional(values, "os"),
                readOptional(values, "arch"),
                readOptional(values, "runtime"),
                readOptional(values, "logFile"),
                readOptional(values, "crashFile"),
                readOptional(values, "source"),
                readOptional(values, "startedAt"));
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException)
        {
            return null;
        }
    }

    public static bool ShouldReportCrash(EditorCrashSessionData? session, uint? exitCode)
    {
        if (session is null)
            return exitCode.HasValue && exitCode.Value != 0;
        return session.Status switch
        {
            "clean" or "forwarded" => false,
            "crashed" or "running" => true,
            _ => true,
        };
    }

    public static void TryDelete(string? sessionPath)
    {
        if (string.IsNullOrWhiteSpace(sessionPath))
            return;
        try
        {
            if (File.Exists(sessionPath))
                File.Delete(sessionPath);
        }
        catch (IOException)
        {
        }
        catch (UnauthorizedAccessException)
        {
        }
    }

    private static string? resolveSessionPath(bool createDefaultIfMissing)
    {
        string? configured = Environment.GetEnvironmentVariable(SessionPathEnvironmentVariable);
        if (!string.IsNullOrWhiteSpace(configured))
            return Path.GetFullPath(configured.Trim());
        if (!createDefaultIfMissing)
            return null;
        try
        {
            return Path.Combine(
                EditorPaths.EditorLogDirectory,
                $"Session-{Environment.ProcessId.ToString(CultureInfo.InvariantCulture)}.state");
        }
        catch (DirectoryNotFoundException)
        {
            return null;
        }
    }

    private static void writeStateLocked(string status)
    {
        if (activeSessionPath is null)
            return;
        writeRawState(activeSessionPath, status, crashSource, crashFilePath, startedAt);
    }

    private static void writeRawState(
        string path,
        string status,
        string? source,
        string? crashPath,
        string? sessionStartedAt)
    {
        try
        {
            string? directory = Path.GetDirectoryName(path);
            if (!string.IsNullOrWhiteSpace(directory))
                Directory.CreateDirectory(directory);

            StringBuilder builder = new();
            builder.Append("status=").AppendLine(status);
            builder.Append("pid=").AppendLine(Environment.ProcessId.ToString(CultureInfo.InvariantCulture));
            builder.Append("version=").AppendLine(readVersionSafe());
            builder.Append("dev=").AppendLine(EditorVersionService.IsDevelopment ? "true" : "false");
            builder.Append("os=").AppendLine(sanitizeSingleLine(RuntimeInformation.OSDescription));
            builder.Append("arch=").Append(RuntimeInformation.ProcessArchitecture)
                .Append('/').AppendLine(RuntimeInformation.OSArchitecture.ToString());
            builder.Append("runtime=").AppendLine(sanitizeSingleLine(RuntimeInformation.FrameworkDescription));
            if (EditorLog.CurrentLogFilePath is string logPath)
                builder.Append("logFile=").AppendLine(sanitizeSingleLine(logPath));
            if (!string.IsNullOrWhiteSpace(crashPath))
                builder.Append("crashFile=").AppendLine(sanitizeSingleLine(crashPath));
            if (!string.IsNullOrWhiteSpace(source))
                builder.Append("source=").AppendLine(sanitizeSingleLine(source));
            if (!string.IsNullOrWhiteSpace(sessionStartedAt))
                builder.Append("startedAt=").AppendLine(sanitizeSingleLine(sessionStartedAt));

            File.WriteAllText(path, builder.ToString(), utf8);
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException or DirectoryNotFoundException)
        {
        }
    }

    private static void pruneOldSessions(string directory, string keepPath)
    {
        if (!Directory.Exists(directory))
            return;
        try
        {
            FileInfo[] files = new DirectoryInfo(directory)
                .EnumerateFiles("Session-*.state", SearchOption.TopDirectoryOnly)
                .Where(file => !string.Equals(file.FullName, keepPath, StringComparison.OrdinalIgnoreCase))
                .OrderByDescending(file => file.LastWriteTimeUtc)
                .ThenByDescending(file => file.Name, StringComparer.Ordinal)
                .ToArray();
            for (int index = MaxRetainedSessions; index < files.Length; index++)
                TryDelete(files[index].FullName);
        }
        catch (IOException)
        {
        }
        catch (UnauthorizedAccessException)
        {
        }
    }

    private static string readVersionSafe()
    {
        try
        {
            return EditorVersionService.FullVersion;
        }
        catch (Exception)
        {
            return EditorVersionService.BaseVersion;
        }
    }

    private static string? readOptional(IReadOnlyDictionary<string, string> values, string key)
    {
        return values.TryGetValue(key, out string? value) && !string.IsNullOrWhiteSpace(value)
            ? value
            : null;
    }

    private static string sanitizeSingleLine(string value)
    {
        return value.Replace('\r', ' ').Replace('\n', ' ').Trim();
    }
}
