using Ludork.Plugin.Abstractions;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading;

namespace Ludork.Plugins.OfficialLocaleTools;

internal sealed class LocaleExportBatch(string outputDirectory, CancellationToken cancellationToken)
{
    private sealed record Output(string Path, string? Original, string Temporary, string? Backup,
        Func<string> Serialize);

    private static readonly object cleanupWarning = new();
    private readonly List<Output> outputs = [];
    private readonly HashSet<string> temporaryFiles = new(FileSystemPaths.PlatformComparer);
    private readonly Stack<(string Path, string? Backup, bool Overwrite)> undo = [];

    internal static string GetFileName(string language, string extension)
    {
        if (string.IsNullOrEmpty(language) || language.Trim() != language || language.EndsWith('.')
            || language.Any(char.IsControl) || FileSystemPaths.IsWindowsReservedDeviceName(language)
            || language.IndexOfAny(Path.GetInvalidFileNameChars()) >= 0
            || language.IndexOfAny(['/', '\\', '<', '>', ':', '"', '|', '?', '*']) >= 0)
            throw new InvalidDataException("Invalid locale language name: " + language);
        return language + extension;
    }

    internal static HashSet<string> GetExpectedNames(string workbookPath, PluginLocalizer localizer,
        Func<string, string> getFileName)
    {
        HashSet<string> names = new(StringComparer.OrdinalIgnoreCase);
        if (File.Exists(workbookPath))
        {
            LocaleWorkbookData workbook = XlsxLocaleWorkbookReader.Read(workbookPath, localizer, CancellationToken.None);
            foreach (string language in workbook.Languages.Keys)
                addName(names, getFileName(language), workbookPath);
        }
        return names;
    }

    private static void addName(HashSet<string> names, string name, string source)
    {
        if (names.Add(name))
            return;
        names.TryGetValue(name, out string? existing);
        throw new InvalidDataException($"Conflicting locale outputs in {source}: {existing} and {name}");
    }

    internal static void ReportCleanupWarning(OperationCanceledException cancellation, IPluginOutput output,
        PluginLocalizer localizer)
    {
        if (cancellation.Data[cleanupWarning] is string warning)
            output.WriteLine(localizer.Format("LOCALE_EXPORT_CLEANUP_WARNING", warning));
    }

    internal LocaleExportResult Export(LocaleWorkbookData workbook, Func<string, string> getFileName,
        Func<IReadOnlyDictionary<string, string>, string> serialize,
        Func<string, IReadOnlySet<string>, CancellationToken, string[]> findObsolete,
        Func<string, bool>? canDelete = null)
    {
        cancellationToken.ThrowIfCancellationRequested();
        if (workbook.Languages.Count == 0)
            throw new InvalidDataException("The locale workbook contains no language columns.");
        HashSet<string> existing = Directory.Exists(outputDirectory)
            ? new(Directory.EnumerateFiles(outputDirectory), StringComparer.Ordinal) : [];
        HashSet<string> names = new(StringComparer.OrdinalIgnoreCase);
        HashSet<string> retained = new(StringComparer.Ordinal);
        foreach ((string language, IReadOnlyDictionary<string, string> values) in
            workbook.Languages.OrderBy(entry => entry.Key, StringComparer.Ordinal))
        {
            cancellationToken.ThrowIfCancellationRequested();
            string name = getFileName(language);
            addName(names, name, outputDirectory);
            string path = Path.Combine(outputDirectory, name);
            string? original = existing.Contains(path) ? path : null;
            if (original is null && File.Exists(path))
                original = existing.SingleOrDefault(candidate => candidate.Equals(path, StringComparison.OrdinalIgnoreCase))
                    ?? throw new IOException("Locale output changed during export: " + path);
            retained.Add(name);
            if (original is not null && original != path)
                retained.Add(Path.GetFileName(original));
            outputs.Add(new Output(path, original, temporary(path), original == path ? temporary(path) : null,
                () => serialize(values)));
        }
        string[] obsolete = findObsolete(outputDirectory, retained, cancellationToken);
        int entryCount = workbook.Languages.Values.Sum(values => values.Count);
        commit(obsolete, canDelete, removeEmptyDirectory: false);
        return new LocaleExportResult(outputs.Count, entryCount, workbook.Duplicates);
    }

    internal void RemoveObsoleteFiles(string[] obsolete, bool removeEmptyDirectory)
    {
        if (Directory.Exists(outputDirectory))
            commit(obsolete, null, removeEmptyDirectory);
    }

    private string temporary(string path)
    {
        string temporary = FilePersistence.CreateTemporaryPath(path);
        temporaryFiles.Add(temporary);
        return temporary;
    }

    private void commit(string[] obsolete, Func<string, bool>? canDelete, bool removeEmptyDirectory)
    {
        bool existed = Directory.Exists(outputDirectory);
        bool removed = false;
        List<string> errors = [];
        Exception? failure = null;
        try
        {
            cancellationToken.ThrowIfCancellationRequested();
            if (!existed)
                Directory.CreateDirectory(outputDirectory);
            FileBatch.Run(outputs, file =>
            {
                byte[] bytes = Encoding.UTF8.GetBytes(file.Serialize());
                FilePersistence.WriteDurable(file.Temporary, stream => stream.Write(bytes));
                if (file.Backup is not null)
                    File.Copy(file.Path, file.Backup);
                return 0;
            }, cancellationToken);
            foreach (Output file in outputs)
            {
                cancellationToken.ThrowIfCancellationRequested();
                if (file.Original is not null && file.Original != file.Path)
                    moveToBackup(file.Original);
                bool replace = file.Backup is not null;
                FilePersistence.MoveFile(file.Temporary, file.Path, replace);
                undo.Push((file.Path, file.Backup, replace));
            }
            foreach (string path in obsolete.Order(StringComparer.Ordinal))
            {
                cancellationToken.ThrowIfCancellationRequested();
                if (canDelete is null || canDelete(path))
                    moveToBackup(path, removeEmptyDirectory);
            }
            cancellationToken.ThrowIfCancellationRequested();
            if (removeEmptyDirectory && !Directory.EnumerateFileSystemEntries(outputDirectory).Any())
            {
                Directory.Delete(outputDirectory);
                removed = true;
            }
            cancellationToken.ThrowIfCancellationRequested();
        }
        catch (Exception exception)
        {
            failure = exception;
            rollback(removed, errors);
            throw;
        }
        finally
        {
            bool rollbackFailed = errors.Count != 0;
            errors.AddRange(FileBatch.Run(temporaryFiles.ToArray(), path =>
                File.Exists(path) ? attempt(path, () => FilePersistence.DeleteFile(path)) : null).OfType<string>());
            if (!existed && failure is not null && Directory.Exists(outputDirectory)
                && attempt(outputDirectory, () => Directory.Delete(outputDirectory)) is string error)
                errors.Add(error);
            if (errors.Count != 0)
            {
                string details = string.Join(Environment.NewLine, errors);
                if (!rollbackFailed && failure is OperationCanceledException cancellation)
                    cancellation.Data[cleanupWarning] = details;
                else
                {
                    string message = failure?.Message ?? "Locale outputs committed, but cleanup failed.";
                    throw new IOException(message + Environment.NewLine + details, failure);
                }
            }
        }
    }

    private void moveToBackup(string path, bool removeEmptyDirectory = false)
    {
        string backup = temporary(removeEmptyDirectory ? outputDirectory : path);
        FilePersistence.MoveFile(path, backup);
        undo.Push((path, backup, false));
    }

    private void rollback(bool removed, List<string> errors)
    {
        if (removed && attempt(outputDirectory, () => Directory.CreateDirectory(outputDirectory)) is string directoryError)
            errors.Add(directoryError);
        foreach ((string path, string? backup, bool overwrite) in undo)
        {
            string? error = backup is null
                ? attempt(path, () => FilePersistence.DeleteFile(path))
                : attempt(path, () => FilePersistence.MoveFile(backup, path, overwrite));
            if (error is null)
                continue;
            errors.Add("Rollback failed for " + error);
            if (backup is not null)
            {
                temporaryFiles.Remove(backup);
                errors.Add("Recovery file retained at " + backup);
            }
        }
    }

    private static string? attempt(string path, Action action)
    {
        try
        {
            action();
            return null;
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException)
        {
            return path + ": " + exception.Message;
        }
    }
}
