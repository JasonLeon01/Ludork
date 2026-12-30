using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

namespace Ludork.Services;

public static class EditorLog
{
    private const int FlushLineCount = 16;
    private const int MaxArchivedFiles = 20;
    private const long MaxFileSizeBytes = 20L * 1024 * 1024;
    private static readonly TimeSpan flushInterval = TimeSpan.FromSeconds(2);
    private static readonly UTF8Encoding utf8 = new(false);
    private static readonly object syncRoot = new();
    private static StreamWriter? writer;
    private static FileStream? stream;
    private static Timer? flushTimer;
    private static string? activeDirectory;
    private static string? activeFilePath;
    private static string? archivePrefix;
    private static string processRole = "Editor";
    private static bool lazyOpen;
    private static bool active;
    private static bool fileDisabled;
    private static int unflushedLines;
    private static EditorLogLevel minimumLevel = resolveMinimumLevel();
    private static Func<IReadOnlyList<string>>? openProjectsProvider;
    private static Exception? lastRecordedCrash;

    public static string? CurrentLogFilePath
    {
        get
        {
            lock (syncRoot)
                return activeFilePath;
        }
    }

    public static void SetContextProvider(Func<IReadOnlyList<string>>? provider)
    {
        lock (syncRoot)
            openProjectsProvider = provider;
    }

    public static void StartDesktop()
    {
        lock (syncRoot)
        {
            closeLocked();
            processRole = "Editor";
            archivePrefix = "Editor";
            lazyOpen = false;
            fileDisabled = false;
            active = true;
            try
            {
                string directory = EditorPaths.EditorLogDirectory;
                string currentPath = EditorPaths.EditorLogFilePath;
                Directory.CreateDirectory(directory);
                if (File.Exists(currentPath))
                    archiveFile(currentPath, directory, archivePrefix);
                pruneArchives(directory, archivePrefix);
                openWriterLocked(directory, currentPath);
                startFlushTimerLocked();
            }
            catch (Exception exception) when (exception is IOException or UnauthorizedAccessException or DirectoryNotFoundException)
            {
                fileDisabled = true;
                writeDebugFallback("Failed to initialize desktop log file: " + exception.Message);
            }
        }
    }

    public static void StartProcess(string role, bool lazy = true)
    {
        string safeRole = string.IsNullOrWhiteSpace(role) ? "Cli" : role.Trim();
        lock (syncRoot)
        {
            closeLocked();
            processRole = safeRole;
            archivePrefix = safeRole;
            lazyOpen = lazy;
            fileDisabled = false;
            active = true;
            if (!lazy)
                ensureProcessWriterLocked();
        }
    }

    public static void Shutdown()
    {
        lock (syncRoot)
        {
            if (active && writer is not null)
                writeLineLocked(EditorLogLevel.Info, "App", "Editor log session closed.");
            active = false;
            closeLocked();
        }
        EditorCrashSession.MarkCleanExit();
    }

    public static void Debug(string category, string message) =>
        Write(EditorLogLevel.Debug, category, message);

    public static void Info(string category, string message) =>
        Write(EditorLogLevel.Info, category, message);

    public static void Warning(string category, string message, Exception? exception = null) =>
        Write(EditorLogLevel.Warning, category, message, exception);

    public static void Error(string category, string message, Exception? exception = null) =>
        Write(EditorLogLevel.Error, category, message, exception);

    public static void Fatal(string category, string message, Exception? exception = null) =>
        Write(EditorLogLevel.Fatal, category, message, exception);

    public static void Write(EditorLogLevel level, string category, string message, Exception? exception = null)
    {
        if (level < minimumLevel)
            return;
        string formatted = formatEntry(level, category, message, exception);
        lock (syncRoot)
        {
            if (active && writer is null && lazyOpen && !fileDisabled)
                ensureProcessWriterLocked();
            writeFormattedLocked(level, formatted);
        }
    }

    public static string? RecordCrash(string source, Exception exception)
    {
        lock (syncRoot)
        {
            if (ReferenceEquals(lastRecordedCrash, exception))
                return null;
            lastRecordedCrash = exception;

            string report = buildCrashReportLocked(source, exception);
            if (active && writer is null && lazyOpen && !fileDisabled)
                ensureProcessWriterLocked();
            writeFormattedLocked(EditorLogLevel.Fatal, formatEntry(EditorLogLevel.Fatal, "Crash", $"Unhandled exception ({source})", exception));
            flushLocked();

            string? crashPath = writeCrashFileLocked(report);
            if (crashPath is not null)
            {
                writeFormattedLocked(EditorLogLevel.Fatal, formatEntry(EditorLogLevel.Fatal, "Crash", "Crash report written: " + crashPath, null));
                flushLocked();
            }
            EditorCrashSession.MarkCrashed(source, crashPath);
            return crashPath;
        }
    }

    public static void PruneArchives(string directory, string prefix, int maxCount = MaxArchivedFiles)
    {
        pruneArchives(directory, prefix, maxCount);
    }

    private static EditorLogLevel resolveMinimumLevel()
    {
        string? configured = Environment.GetEnvironmentVariable("LUDORK_EDITOR_LOG_LEVEL");
        if (!string.IsNullOrWhiteSpace(configured) && Enum.TryParse(configured.Trim(), true, out EditorLogLevel parsed))
            return parsed;
#if DEBUG
        return EditorLogLevel.Debug;
#else
        return EditorLogLevel.Info;
#endif
    }

    private static void ensureProcessWriterLocked()
    {
        if (writer is not null || fileDisabled)
            return;
        try
        {
            string directory = EditorPaths.EditorLogDirectory;
            Directory.CreateDirectory(directory);
            string prefix = archivePrefix ?? processRole;
            pruneArchives(directory, prefix);
            string timestamp = DateTime.Now.ToString("yyyy-MM-dd-HH-mm-ss", CultureInfo.InvariantCulture);
            string filePath = createUniqueLogPath(directory, $"{prefix}-{timestamp}-{Environment.ProcessId}");
            openWriterLocked(directory, filePath);
            startFlushTimerLocked();
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException or DirectoryNotFoundException)
        {
            fileDisabled = true;
            writeDebugFallback("Failed to initialize process log file: " + exception.Message);
        }
    }

    private static void openWriterLocked(string directory, string filePath)
    {
        FileStream fileStream = new(
            filePath,
            FileMode.CreateNew,
            FileAccess.Write,
            FileShare.Read);
        stream = fileStream;
        writer = new StreamWriter(fileStream, utf8);
        activeDirectory = directory;
        activeFilePath = filePath;
        unflushedLines = 0;
    }

    private static void startFlushTimerLocked()
    {
        flushTimer?.Dispose();
        flushTimer = new Timer(onFlushTimer, null, flushInterval, flushInterval);
    }

    private static void onFlushTimer(object? state)
    {
        lock (syncRoot)
        {
            if (unflushedLines > 0)
                flushLocked();
        }
    }

    private static void writeLineLocked(EditorLogLevel level, string category, string message)
    {
        writeFormattedLocked(level, formatEntry(level, category, message, null));
    }

    private static void writeFormattedLocked(EditorLogLevel level, string formatted)
    {
        writeDebugFallback(formatted);
        if (writer is null)
            return;
        try
        {
            writer.WriteLine(formatted);
            unflushedLines++;
            if (level >= EditorLogLevel.Warning || unflushedLines >= FlushLineCount)
                flushLocked();
            if (!lazyOpen && stream is not null && stream.Length >= MaxFileSizeBytes)
                rotateDesktopLocked();
        }
        catch (IOException exception)
        {
            closeLocked();
            fileDisabled = true;
            writeDebugFallback("Failed to write editor log: " + exception.Message);
        }
    }

    private static void rotateDesktopLocked()
    {
        if (activeDirectory is null || activeFilePath is null || archivePrefix is null)
            return;
        string directory = activeDirectory;
        string currentPath = activeFilePath;
        string prefix = archivePrefix;
        closeLocked();
        try
        {
            if (File.Exists(currentPath))
                archiveFile(currentPath, directory, prefix);
            pruneArchives(directory, prefix);
            openWriterLocked(directory, currentPath);
            startFlushTimerLocked();
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException)
        {
            fileDisabled = true;
            writeDebugFallback("Failed to rotate editor log: " + exception.Message);
        }
    }

    private static void flushLocked()
    {
        if (writer is null)
            return;
        try
        {
            writer.Flush();
            unflushedLines = 0;
        }
        catch (IOException)
        {
            closeLocked();
            fileDisabled = true;
        }
    }

    private static void closeLocked()
    {
        flushTimer?.Dispose();
        flushTimer = null;
        StreamWriter? currentWriter = writer;
        writer = null;
        stream = null;
        unflushedLines = 0;
        if (currentWriter is null)
            return;
        try
        {
            currentWriter.Dispose();
        }
        catch (IOException)
        {
        }
    }

    private static string buildCrashReportLocked(string source, Exception exception)
    {
        StringBuilder builder = new();
        builder.AppendLine("Ludork Editor Crash Report");
        builder.AppendLine("Timestamp: " + DateTimeOffset.Now.ToString("yyyy-MM-dd HH:mm:ss.fff zzz", CultureInfo.InvariantCulture));
        builder.AppendLine("Source: " + source);
        builder.AppendLine("Role: " + processRole);
        builder.AppendLine("Version: " + readVersionSafe());
        builder.AppendLine("Development: " + EditorVersionService.IsDevelopment);
        builder.AppendLine("OS: " + RuntimeInformation.OSDescription);
        builder.AppendLine("OSArchitecture: " + RuntimeInformation.OSArchitecture);
        builder.AppendLine("ProcessArchitecture: " + RuntimeInformation.ProcessArchitecture);
        builder.AppendLine("Runtime: " + RuntimeInformation.FrameworkDescription);
        builder.AppendLine("ProcessId: " + Environment.ProcessId.ToString(CultureInfo.InvariantCulture));
        IReadOnlyList<string> projects = readOpenProjectsSafe();
        builder.AppendLine("OpenProjects: " + (projects.Count == 0 ? "(none)" : string.Join("; ", projects)));
        builder.AppendLine();
        builder.AppendLine(exception.ToString());
        return builder.ToString();
    }

    private static string? writeCrashFileLocked(string report)
    {
        string timestamp = DateTime.Now.ToString("yyyy-MM-dd-HH-mm-ss", CultureInfo.InvariantCulture);
        string baseName = $"Crash-{timestamp}-{Environment.ProcessId}";
        foreach (string? directory in getCrashDirectories())
        {
            if (string.IsNullOrWhiteSpace(directory))
                continue;
            try
            {
                Directory.CreateDirectory(directory);
                string path = createUniqueLogPath(directory, baseName);
                File.WriteAllText(path, report, utf8);
                if (string.Equals(directory, getEditorLogDirectorySafe(), StringComparison.OrdinalIgnoreCase))
                    pruneArchives(directory, "Crash");
                return path;
            }
            catch (Exception exception) when (exception is IOException or UnauthorizedAccessException or DirectoryNotFoundException)
            {
            }
        }
        return null;
    }

    private static IEnumerable<string?> getCrashDirectories()
    {
        yield return getEditorLogDirectorySafe();
        yield return Path.GetTempPath();
    }

    private static string? getEditorLogDirectorySafe()
    {
        try
        {
            return EditorPaths.EditorLogDirectory;
        }
        catch (DirectoryNotFoundException)
        {
            return null;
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

    private static IReadOnlyList<string> readOpenProjectsSafe()
    {
        Func<IReadOnlyList<string>>? provider = openProjectsProvider;
        if (provider is null)
            return [];
        try
        {
            return provider();
        }
        catch (Exception)
        {
            return [];
        }
    }

    private static string formatEntry(EditorLogLevel level, string category, string message, Exception? exception)
    {
        string timestamp = DateTimeOffset.Now.ToString("yyyy-MM-dd HH:mm:ss.fff zzz", CultureInfo.InvariantCulture);
        string tag = level switch
        {
            EditorLogLevel.Debug => "DEBUG",
            EditorLogLevel.Info => "INFO",
            EditorLogLevel.Warning => "WARN",
            EditorLogLevel.Error => "ERROR",
            EditorLogLevel.Fatal => "FATAL",
            _ => "INFO",
        };
        string normalizedCategory = string.IsNullOrWhiteSpace(category) ? "Editor" : category.Trim();
        string normalizedMessage = message.Replace("\r\n", "\n", StringComparison.Ordinal).Replace('\r', '\n');
        if (exception is null)
            return $"{timestamp} [{tag}] [{normalizedCategory}] {normalizedMessage}";
        return $"{timestamp} [{tag}] [{normalizedCategory}] {normalizedMessage}{Environment.NewLine}{exception}";
    }

    private static void archiveFile(string currentPath, string directory, string prefix)
    {
        DateTime modifiedAt = File.GetLastWriteTime(currentPath);
        string timestamp = modifiedAt.ToString("yyyy-MM-dd-HH-mm-ss", CultureInfo.InvariantCulture);
        string archivePath = createUniqueLogPath(directory, prefix + "-" + timestamp);
        File.Move(currentPath, archivePath);
    }

    private static string createUniqueLogPath(string directory, string baseName)
    {
        string path = Path.Combine(directory, baseName + ".log");
        int suffix = 2;
        while (File.Exists(path))
        {
            path = Path.Combine(
                directory,
                baseName + "-" + suffix.ToString(CultureInfo.InvariantCulture) + ".log");
            suffix++;
        }
        return path;
    }

    private static void pruneArchives(string directory, string prefix, int maxCount = MaxArchivedFiles)
    {
        if (maxCount < 0 || !Directory.Exists(directory))
            return;
        try
        {
            FileInfo[] archives = new DirectoryInfo(directory)
                .EnumerateFiles(prefix + "-*.log", SearchOption.TopDirectoryOnly)
                .OrderByDescending(file => file.LastWriteTimeUtc)
                .ThenByDescending(file => file.Name, StringComparer.Ordinal)
                .ToArray();
            for (int index = maxCount; index < archives.Length; index++)
            {
                try
                {
                    archives[index].Delete();
                }
                catch (IOException)
                {
                }
                catch (UnauthorizedAccessException)
                {
                }
            }
        }
        catch (IOException)
        {
        }
        catch (UnauthorizedAccessException)
        {
        }
    }

    [Conditional("DEBUG")]
    private static void writeDebugFallback(string line)
    {
        Trace.WriteLine(line);
    }
}
