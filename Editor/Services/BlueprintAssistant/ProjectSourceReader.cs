using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Runtime.ExceptionServices;
using System.Text;

namespace Ludork.Services.BlueprintAssistant;

internal sealed class ProjectSourceReader(string projectPath)
{
    private const int MaximumReadBytes = 1024 * 1024;
    private const int MaximumReadLines = 1200;
    private const int MaximumSearchResults = 100;
    private static readonly HashSet<string> AllowedRootNames = new(
        StringComparer.OrdinalIgnoreCase)
    {
        "Application",
        "docs",
        "Engine",
        "Global",
        "GlobalCore",
        "GlobalFunctions",
        "Scripts",
        "Source",
    };
    private static readonly HashSet<string> AllowedExtensions = new(
        StringComparer.OrdinalIgnoreCase)
    {
        ".c",
        ".cc",
        ".cpp",
        ".h",
        ".hpp",
        ".json",
        ".lua",
        ".md",
        ".txt",
    };
    private static readonly HashSet<string> ExcludedSegments = new(
        StringComparer.OrdinalIgnoreCase)
    {
        ".cache",
        ".codex",
        ".data",
        ".git",
        ".svn",
        ".tools",
        ".venv",
        ".vscode",
        "bin",
        "build",
        "build-verify",
        "dist",
        "Log",
        "logs",
        "obj",
        "Plugins",
        ProjectToolConstants.EditorCacheDirectory,
        "ThirdParty",
        "ThirdPartySource",
    };

    public IReadOnlyList<BlueprintAssistantSearchMatch> SearchProject(
        string query,
        int maximumResults = 50)
    {
        string term = query.Trim();
        if (term.Length == 0)
            return [];
        int limit = Math.Clamp(maximumResults, 1, MaximumSearchResults);
        List<BlueprintAssistantSearchMatch> result = [];
        foreach (string[] batch in enumerateReadableFileBatches())
        {
            int remaining = limit - result.Count;
            foreach ((List<BlueprintAssistantSearchMatch> matches, ExceptionDispatchInfo? error)
                in EditorValidationBatch.RunFiles(batch, path => searchFile(path, term, remaining)))
            {
                result.AddRange(matches.Take(limit - result.Count));
                if (result.Count == limit)
                    return result;
                error?.Throw();
            }
        }
        return result;
    }

    private (List<BlueprintAssistantSearchMatch>, ExceptionDispatchInfo?) searchFile(string path, string term, int limit)
    {
        List<BlueprintAssistantSearchMatch> matches = [];
        try
        {
            if (!isReadablePath(path))
                return (matches, null);
            FileInfo info = new(path);
            if (info.Length > MaximumReadBytes)
                return (matches, null);
            using StreamReader reader = File.OpenText(path);
            int lineNumber = 0;
            while (reader.ReadLine() is string line)
            {
                lineNumber++;
                if (!line.Contains(term, StringComparison.OrdinalIgnoreCase))
                    continue;
                matches.Add(new BlueprintAssistantSearchMatch(
                    normalizeRelativePath(path),
                    lineNumber,
                    line.Trim() is { Length: > 500 } text ? text[..500] : line.Trim()));
                if (matches.Count == limit)
                    break;
            }
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException)
        {
            return (matches, ExceptionDispatchInfo.Capture(exception));
        }
        return (matches, null);
    }

    public string ReadProjectFile(
        string relativePath,
        int startLine = 1,
        int maximumLines = 400)
    {
        string path = resolveReadablePath(relativePath);
        FileInfo info = new(path);
        if (info.Length > MaximumReadBytes)
            throw new InvalidDataException("The requested file is too large.");
        int firstLine = Math.Max(1, startLine);
        int lineLimit = Math.Clamp(maximumLines, 1, MaximumReadLines);
        StringBuilder result = new();
        using StreamReader reader = File.OpenText(path);
        int lineNumber = 0;
        int written = 0;
        while (reader.ReadLine() is string line)
        {
            lineNumber++;
            if (lineNumber < firstLine)
                continue;
            result.Append(lineNumber);
            result.Append(": ");
            result.AppendLine(line);
            written++;
            if (written >= lineLimit)
                break;
        }
        return result.ToString();
    }

    private IEnumerable<string[]> enumerateReadableFileBatches()
    {
        foreach (string rootName in AllowedRootNames.OrderBy(name => name, StringComparer.Ordinal))
        {
            string root = Path.Combine(projectPath, rootName);
            if (!EditorPathSandbox.TryResolve(projectPath, root, out _) || !Directory.Exists(root))
                continue;
            Stack<string> pending = new();
            pending.Push(root);
            while (pending.Count != 0)
            {
                string directory = pending.Pop();
                foreach (string childDirectory in Directory.EnumerateDirectories(directory)
                             .OrderByDescending(path => path, StringComparer.Ordinal))
                {
                    if (!ExcludedSegments.Contains(Path.GetFileName(childDirectory))
                        && EditorPathSandbox.TryResolve(projectPath, childDirectory, out _))
                    {
                        pending.Push(childDirectory);
                    }
                }
                foreach (string[] batch in Directory.EnumerateFiles(directory)
                    .Where(path => AllowedExtensions.Contains(Path.GetExtension(path)))
                    .Order(StringComparer.Ordinal).Chunk(EditorValidationBatch.FileWorkers))
                    yield return batch;
            }
        }
    }

    private string resolveReadablePath(string relativePath)
    {
        if (string.IsNullOrWhiteSpace(relativePath) || Path.IsPathRooted(relativePath))
            throw new UnauthorizedAccessException("Only project-relative paths are allowed.");
        if (!EditorPathSandbox.TryResolve(projectPath, relativePath, out string path)
            || !isReadablePath(path) || !File.Exists(path))
        {
            throw new UnauthorizedAccessException("The requested path is outside the allowed project sources.");
        }
        return path;
    }

    private bool isReadablePath(string path)
    {
        if (!EditorPathSandbox.TryResolve(projectPath, path, out _)
            || !AllowedExtensions.Contains(Path.GetExtension(path)))
        {
            return false;
        }
        string relative = Path.GetRelativePath(projectPath, path);
        string[] segments = relative.Split(
            [Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar],
            StringSplitOptions.RemoveEmptyEntries);
        if (segments.Length < 2
            || !AllowedRootNames.Contains(segments[0])
            || segments.Any(ExcludedSegments.Contains))
        {
            return false;
        }
        string fileName = Path.GetFileName(path);
        string[] sensitiveNames =
        [
            "apikey",
            "api-key",
            "password",
            "passwd",
            "token",
            "auth",
            "secret",
            "credential",
        ];
        return !fileName.StartsWith(".env", StringComparison.OrdinalIgnoreCase)
            && !fileName.EndsWith(".ini", StringComparison.OrdinalIgnoreCase)
            && !sensitiveNames.Any(value =>
                fileName.Contains(value, StringComparison.OrdinalIgnoreCase));
    }

    private string normalizeRelativePath(string path)
    {
        return Path.GetRelativePath(projectPath, path).Replace('\\', '/');
    }
}
