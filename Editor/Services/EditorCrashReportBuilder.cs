using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;

namespace Ludork.Services;

public static class EditorCrashReportBuilder
{
    private const int MaxCrashFileChars = 32768;
    private const int MaxLogTailLines = 120;
    private const int MaxLogTailChars = 16384;
    private const int MaxDiagnosticLines = 80;
    private static readonly TimeSpan DiagnosticReportWindow = TimeSpan.FromSeconds(30);

    public static EditorCrashReport Build(string? sessionPath, int? processId, uint? exitCode)
    {
        EditorCrashSessionData? session = EditorCrashSession.Read(sessionPath);
        int? resolvedPid = processId ?? session?.ProcessId;
        string version = session?.Version ?? readVersionSafe();
        string osDescription = session?.OperatingSystem ?? RuntimeInformation.OSDescription;
        string architecture = session?.Architecture ?? $"{RuntimeInformation.ProcessArchitecture}/{RuntimeInformation.OSArchitecture}";
        string runtime = session?.Runtime ?? RuntimeInformation.FrameworkDescription;
        string? logFilePath = resolveExistingFile(session?.LogFile) ?? resolveExistingFile(getDefaultEditorLogPath());
        string? crashFilePath = resolveExistingFile(session?.CrashFile) ?? findCrashFileByPid(resolvedPid);
        string? diagnosticReportPath = crashFilePath is null ? findRecentMacOSDiagnosticReport() : null;

        string rawCrashText = crashFilePath is not null
            ? readTextCapped(crashFilePath, MaxCrashFileChars)
            : diagnosticReportPath is not null
                ? readHeadLines(diagnosticReportPath, MaxDiagnosticLines, MaxCrashFileChars)
                : string.Empty;
        string sanitizedCrashText = sanitizeText(rawCrashText);

        string rawLogTail = logFilePath is not null
            ? readTailLines(logFilePath, MaxLogTailLines, MaxLogTailChars)
            : string.Empty;
        string sanitizedLogTail = sanitizeText(rawLogTail);

        string headline = extractCrashHeadline(sanitizedCrashText, session?.Source, exitCode);
        string title = $"[Crash] {headline} ({version})";

        StringBuilder environment = new();
        environment.Append("- Version: `").Append(version).Append('`');
        if (session?.IsDevelopment is bool isDev)
            environment.Append(isDev ? " (Development)" : " (Release)");
        environment.AppendLine();
        environment.Append("- OS: `").Append(sanitizeText(osDescription)).AppendLine("`");
        environment.Append("- Architecture: `").Append(architecture).AppendLine("`");
        environment.Append("- Runtime: `").Append(sanitizeText(runtime)).AppendLine("`");
        if (resolvedPid.HasValue)
            environment.Append("- Process ID: `").Append(resolvedPid.Value.ToString(CultureInfo.InvariantCulture)).AppendLine("`");
        if (exitCode.HasValue)
            environment.Append("- Exit Code: `0x").Append(exitCode.Value.ToString("X8", CultureInfo.InvariantCulture))
                .Append("` (").Append(unchecked((int)exitCode.Value).ToString(CultureInfo.InvariantCulture)).AppendLine(")");
        if (!string.IsNullOrWhiteSpace(session?.Source))
            environment.Append("- Crash Source: `").Append(session.Source).AppendLine("`");
        if (!string.IsNullOrWhiteSpace(session?.StartedAt))
            environment.Append("- Session Started: `").Append(session.StartedAt).AppendLine("`");

        string revealPath = crashFilePath
            ?? diagnosticReportPath
            ?? logFilePath
            ?? getEditorLogDirectoryFallback();

        return new EditorCrashReport(
            title,
            environment.ToString().TrimEnd(),
            sanitizedCrashText,
            sanitizedLogTail,
            sessionPath,
            crashFilePath,
            logFilePath,
            diagnosticReportPath,
            revealPath);
    }

    private static string extractCrashHeadline(string sanitizedCrashText, string? source, uint? exitCode)
    {
        if (!string.IsNullOrWhiteSpace(sanitizedCrashText))
        {
            using StringReader reader = new(sanitizedCrashText);
            bool afterBlankLine = false;
            while (reader.ReadLine() is string line)
            {
                string trimmed = line.Trim();
                if (!afterBlankLine)
                {
                    if (trimmed.Length == 0)
                        afterBlankLine = true;
                    continue;
                }
                if (trimmed.Length == 0)
                    continue;
                int colon = trimmed.IndexOf(':');
                string candidate = colon > 0 ? trimmed[..colon].Trim() : trimmed;
                if (candidate.Length > 80)
                    candidate = candidate[..80];
                if (!string.IsNullOrWhiteSpace(candidate))
                    return candidate;
            }
        }
        if (exitCode.HasValue && exitCode.Value != 0)
            return $"Unexpected exit (0x{exitCode.Value.ToString("X8", CultureInfo.InvariantCulture)})";
        if (!string.IsNullOrWhiteSpace(source))
            return $"Unexpected exit ({source})";
        return "Unexpected exit";
    }

    private static string sanitizeText(string text)
    {
        if (string.IsNullOrEmpty(text))
            return string.Empty;
        string result = text;
        string userProfile = Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);
        if (!string.IsNullOrWhiteSpace(userProfile))
        {
            StringComparison comparison = OperatingSystem.IsWindows()
                ? StringComparison.OrdinalIgnoreCase
                : StringComparison.Ordinal;
            string trimmed = Path.TrimEndingDirectorySeparator(userProfile);
            result = result.Replace(trimmed, "<USER>", comparison);
            string forwardSlashes = trimmed.Replace('\\', '/');
            if (!string.Equals(forwardSlashes, trimmed, comparison))
                result = result.Replace(forwardSlashes, "<USER>", comparison);
        }
        return result;
    }

    private static string? resolveExistingFile(string? path)
    {
        return !string.IsNullOrWhiteSpace(path) && File.Exists(path) ? path : null;
    }

    private static string? getDefaultEditorLogPath()
    {
        try
        {
            return EditorPaths.EditorLogFilePath;
        }
        catch (DirectoryNotFoundException)
        {
            return null;
        }
    }

    private static string getEditorLogDirectoryFallback()
    {
        try
        {
            Directory.CreateDirectory(EditorPaths.EditorLogDirectory);
            return EditorPaths.EditorLogDirectory;
        }
        catch (Exception)
        {
            return Path.GetTempPath();
        }
    }

    private static string? findCrashFileByPid(int? pid)
    {
        if (!pid.HasValue)
            return null;
        try
        {
            string directory = EditorPaths.EditorLogDirectory;
            if (!Directory.Exists(directory))
                return null;
            string suffix = "-" + pid.Value.ToString(CultureInfo.InvariantCulture);
            FileInfo? match = new DirectoryInfo(directory)
                .EnumerateFiles($"Crash-*{suffix}*.log", SearchOption.TopDirectoryOnly)
                .OrderByDescending(file => file.LastWriteTimeUtc)
                .FirstOrDefault();
            return match?.FullName;
        }
        catch (Exception)
        {
            return null;
        }
    }

    private static string? findRecentMacOSDiagnosticReport()
    {
        if (!OperatingSystem.IsMacOS())
            return null;
        try
        {
            string home = Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);
            if (string.IsNullOrWhiteSpace(home))
                return null;
            string directory = Path.Combine(home, "Library", "Logs", "DiagnosticReports");
            if (!Directory.Exists(directory))
                return null;
            DateTime threshold = DateTime.UtcNow - DiagnosticReportWindow;
            FileInfo? report = new DirectoryInfo(directory)
                .EnumerateFiles("Ludork*.ips", SearchOption.TopDirectoryOnly)
                .Where(file => file.LastWriteTimeUtc >= threshold)
                .OrderByDescending(file => file.LastWriteTimeUtc)
                .FirstOrDefault();
            return report?.FullName;
        }
        catch (Exception)
        {
            return null;
        }
    }

    private static string readTextCapped(string path, int maxChars)
    {
        try
        {
            using FileStream stream = new(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite);
            using StreamReader reader = new(stream, Encoding.UTF8);
            char[] buffer = new char[maxChars];
            int read = reader.ReadBlock(buffer, 0, buffer.Length);
            string text = new(buffer, 0, read);
            return reader.EndOfStream ? text : text + "\n...(truncated)";
        }
        catch (Exception)
        {
            return string.Empty;
        }
    }

    private static string readHeadLines(string path, int maxLines, int maxChars)
    {
        try
        {
            StringBuilder builder = new();
            using FileStream stream = new(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite);
            using StreamReader reader = new(stream, Encoding.UTF8);
            int lineCount = 0;
            while (lineCount < maxLines && reader.ReadLine() is string line)
            {
                if (builder.Length + line.Length + 1 > maxChars)
                    break;
                builder.AppendLine(line);
                lineCount++;
            }
            return builder.ToString();
        }
        catch (Exception)
        {
            return string.Empty;
        }
    }

    private static string readTailLines(string path, int maxLines, int maxChars)
    {
        try
        {
            Queue<string> lines = new(maxLines);
            using FileStream stream = new(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite);
            using StreamReader reader = new(stream, Encoding.UTF8);
            while (reader.ReadLine() is string line)
            {
                if (lines.Count == maxLines)
                    lines.Dequeue();
                lines.Enqueue(line);
            }
            string joined = string.Join(Environment.NewLine, lines);
            return joined.Length <= maxChars ? joined : joined[^maxChars..];
        }
        catch (Exception)
        {
            return string.Empty;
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
}
