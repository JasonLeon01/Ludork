using Ludork.Plugin.Abstractions;
using System;
using System.IO;
using System.Security;

namespace Ludork.Services;

internal static class EditorPathSandbox
{
    public static bool IsSameOrChildPath(string root, string path, StringComparison? comparison = null) =>
        FileSystemPaths.TryGetRelativePath(root, path, out _, comparison);

    public static bool IsLink(string path)
    {
        FileSystemInfo entry = Directory.Exists(path) ? new DirectoryInfo(path) : new FileInfo(path);
        return IsLink(entry);
    }

    public static bool IsLink(FileSystemInfo entry)
    {
        return entry.LinkTarget is not null
            || entry.Exists && (entry.Attributes & FileAttributes.ReparsePoint) != 0;
    }

    public static bool TryResolveProjectFile(string projectDirectory, string path, out string fullPath) =>
        tryResolve(projectDirectory, path, out fullPath, allowMissing: false, comparison: null, projectFile: true);

    public static bool TryResolve(string root, string path, out string fullPath, bool allowMissing = false,
        StringComparison? comparison = null) =>
        tryResolve(root, path, out fullPath, allowMissing, comparison, projectFile: false);

    private static bool tryResolve(string root, string path, out string fullPath, bool allowMissing,
        StringComparison? comparison, bool projectFile)
    {
        fullPath = string.Empty;
        if (string.IsNullOrWhiteSpace(root) || string.IsNullOrWhiteSpace(path)
            || root.Contains('\0') || path.Contains('\0')
            || Path.IsPathRooted(path) && !Path.IsPathFullyQualified(path))
        {
            return false;
        }
        try
        {
            StringComparison mode = comparison ?? FileSystemPaths.PlatformComparison;
            string fullRoot = Path.TrimEndingDirectorySeparator(Path.GetFullPath(root));
            string candidate = Path.TrimEndingDirectorySeparator(Path.GetFullPath(path, fullRoot));
            if (projectFile && !candidate.StartsWith(fullRoot, mode)
                && candidate.StartsWith(fullRoot, StringComparison.OrdinalIgnoreCase))
                mode = FileSystemPathIdentity.GetComparison(FileSystemPathIdentity.GetProjectComparer(fullRoot));
            if (!IsSameOrChildPath(fullRoot, candidate, mode))
                return false;
            string current = candidate;
            while (true)
            {
                bool atRoot = current.Equals(fullRoot, mode);
                FileAttributes? attributes = getAttributes(current, allowMissing && !atRoot);
                if (IsLink(current)
                    || attributes is FileAttributes existing
                        && (atRoot || !current.Equals(candidate, mode))
                        && (existing & FileAttributes.Directory) == 0)
                {
                    return false;
                }
                if (atRoot)
                {
                    if (!current.Equals(fullRoot, FileSystemPaths.PlatformComparison)
                        && !FileSystemPathIdentity.RefersToSameEntry(fullRoot, current))
                        return false;
                    if (projectFile && !File.Exists(candidate))
                        return false;
                    fullPath = current != fullRoot && (projectFile || comparison.HasValue)
                        ? fullRoot + candidate[current.Length..] : candidate;
                    return true;
                }
                string? parent = Path.GetDirectoryName(current);
                if (parent is null || parent.Equals(current, mode))
                    return false;
                current = parent;
            }
        }
        catch (Exception exception) when (IsPathFailure(exception))
        {
            return false;
        }
    }

    public static bool IsPathFailure(Exception exception)
    {
        return exception is IOException or UnauthorizedAccessException or ArgumentException
            or NotSupportedException or SecurityException;
    }

    private static FileAttributes? getAttributes(string path, bool allowMissing)
    {
        try
        {
            return File.GetAttributes(path);
        }
        catch (FileNotFoundException) when (allowMissing)
        {
            return null;
        }
        catch (DirectoryNotFoundException) when (allowMissing)
        {
            return null;
        }
    }
}
