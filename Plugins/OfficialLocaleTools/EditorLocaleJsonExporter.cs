using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.Encodings.Web;
using System.Text.Json;
using System.Threading;
using Ludork.Plugin.Abstractions;

namespace Ludork.Plugins.OfficialLocaleTools;

internal static class EditorLocaleJsonExporter
{
    private static readonly JsonSerializerOptions JsonOptions = new JsonSerializerOptions
    {
        WriteIndented = true,
        NewLine = "\n",
        Encoder = JavaScriptEncoder.UnsafeRelaxedJsonEscaping,
    };

    private sealed record PendingJsonFile(
        string TemporaryPath,
        string DestinationPath,
        IReadOnlyDictionary<string, string> Values);

    public static LocaleExportResult Export(
        LocaleWorkbookData workbook,
        string outputDirectory,
        CancellationToken cancellationToken)
    {
        Directory.CreateDirectory(outputDirectory);

        List<PendingJsonFile> pendingFiles = new List<PendingJsonFile>();
        try
        {
            foreach (KeyValuePair<string, IReadOnlyDictionary<string, string>> languageEntry in
                     workbook.Languages.OrderBy(entry => entry.Key, StringComparer.Ordinal))
            {
                cancellationToken.ThrowIfCancellationRequested();
                string destinationPath = Path.Combine(outputDirectory, GetFileName(languageEntry.Key));
                string temporaryPath = FilePersistence.CreateTemporaryPath(destinationPath);
                pendingFiles.Add(new PendingJsonFile(temporaryPath, destinationPath, languageEntry.Value));
            }
            FileBatch.Run(
                pendingFiles,
                file =>
                {
                    WriteUtf8File(file.TemporaryPath, BuildJsonObject(file.Values));
                    return 0;
                },
                cancellationToken);

            foreach (PendingJsonFile pendingFile in pendingFiles)
            {
                cancellationToken.ThrowIfCancellationRequested();
                InstallFile(pendingFile);
            }
            HashSet<string> outputNames = pendingFiles
                .Select(file => Path.GetFileName(file.DestinationPath))
                .ToHashSet(OperatingSystem.IsWindows() ? StringComparer.OrdinalIgnoreCase : StringComparer.Ordinal);
            RemoveObsoleteFiles(outputDirectory, outputNames, cancellationToken);
        }
        finally
        {
            DeleteTemporaryFiles(pendingFiles);
        }

        int entryCount = workbook.Languages.Sum(language => language.Value.Count);
        return new LocaleExportResult(
            workbook.Languages.Count,
            entryCount,
            workbook.Duplicates);
    }

    public static string GetFileName(string language)
    {
        char[] invalidCharacters = Path.GetInvalidFileNameChars();
        if (string.IsNullOrWhiteSpace(language) ||
            language is "." or ".." ||
            language.IndexOf('/') >= 0 ||
            language.IndexOf('\\') >= 0 ||
            language.IndexOfAny(invalidCharacters) >= 0 ||
            language.IndexOfAny(new[] { '<', '>', ':', '"', '|', '?', '*' }) >= 0)
        {
            throw new InvalidDataException("Invalid locale language name: " + language);
        }
        return language + ".json";
    }

    internal static string[] FindObsoleteFiles(
        string outputDirectory,
        IReadOnlySet<string> outputNames)
    {
        if (!Directory.Exists(outputDirectory))
            return Array.Empty<string>();
        return Directory.EnumerateFiles(outputDirectory, "*.json")
            .Where(path => !outputNames.Contains(Path.GetFileName(path)))
            .ToArray();
    }

    internal static void RemoveObsoleteFiles(
        string outputDirectory,
        IReadOnlySet<string> outputNames,
        CancellationToken cancellationToken)
    {
        if (!Directory.Exists(outputDirectory))
            return;
        foreach (string path in FindObsoleteFiles(outputDirectory, outputNames))
        {
            cancellationToken.ThrowIfCancellationRequested();
            FilePersistence.DeleteFile(path);
        }
        if (outputNames.Count == 0 && !Directory.EnumerateFileSystemEntries(outputDirectory).Any())
            Directory.Delete(outputDirectory);
    }

    private static string BuildJsonObject(IReadOnlyDictionary<string, string> mapping)
    {
        SortedDictionary<string, string> sorted = new SortedDictionary<string, string>(StringComparer.Ordinal);
        foreach (KeyValuePair<string, string> entry in mapping)
            sorted[entry.Key] = entry.Value;
        return JsonSerializer.Serialize(sorted, JsonOptions) + "\n";
    }

    private static void InstallFile(PendingJsonFile pendingFile)
    {
        string destinationPath = pendingFile.DestinationPath;
        string directory = Path.GetDirectoryName(destinationPath)!;
        string fileName = Path.GetFileName(destinationPath);
        string? originalPath = null;
        if (File.Exists(destinationPath))
        {
            string[] existingPaths = Directory.GetFiles(directory);
            if (!existingPaths.Any(path => string.Equals(Path.GetFileName(path), fileName, StringComparison.Ordinal)))
            {
                originalPath = existingPaths.FirstOrDefault(path =>
                    string.Equals(Path.GetFileName(path), fileName, StringComparison.OrdinalIgnoreCase));
            }
        }
        if (originalPath is null)
        {
            MoveFile(pendingFile.TemporaryPath, destinationPath, true);
            return;
        }

        string backupPath = Path.Combine(directory, "." + fileName + "." + Guid.NewGuid().ToString("N") + ".backup");
        MoveFile(originalPath, backupPath, false);
        try
        {
            MoveFile(pendingFile.TemporaryPath, destinationPath, false);
        }
        catch
        {
            MoveFile(backupPath, originalPath, false);
            throw;
        }
        FilePersistence.DeleteFile(backupPath);
    }

    private static void WriteUtf8File(string path, string content)
    {
        UTF8Encoding encoding = new UTF8Encoding(false);
        byte[] bytes = encoding.GetBytes(content);
        FilePersistence.WriteDurable(path, stream => stream.Write(bytes));
    }

    private static void MoveFile(string source, string destination, bool overwrite)
    {
        try
        {
            FilePersistence.MoveFile(source, destination, overwrite);
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException)
        {
            throw new IOException(destination + ": " + exception.Message, exception);
        }
    }

    private static void DeleteTemporaryFiles(IEnumerable<PendingJsonFile> pendingFiles)
    {
        foreach (PendingJsonFile pendingFile in pendingFiles)
        {
            try
            {
                if (File.Exists(pendingFile.TemporaryPath))
                    FilePersistence.DeleteFile(pendingFile.TemporaryPath);
            }
            catch (IOException)
            {
            }
            catch (UnauthorizedAccessException)
            {
            }
        }
    }
}
