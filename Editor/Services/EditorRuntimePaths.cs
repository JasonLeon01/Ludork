using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace Ludork.Services;

public static class EditorRuntimePaths
{
    internal static bool IsWindowsPackage => OperatingSystem.IsWindows()
        && string.Equals(
            Path.GetFileName(Path.TrimEndingDirectorySeparator(AppContext.BaseDirectory)),
            "Binaries",
            StringComparison.OrdinalIgnoreCase)
        && !File.Exists(Path.Combine(AppContext.BaseDirectory, ".ludork-development"));

    internal static string ContentRoot => OperatingSystem.IsMacOS()
        ? Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "..", "Resources"))
        : IsWindowsPackage
            ? Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, ".."))
            : AppContext.BaseDirectory;

    internal static string EditorExecutable => Path.Combine(
        IsWindowsPackage ? ContentRoot : AppContext.BaseDirectory,
        OperatingSystem.IsWindows() ? "Ludork.exe" : "Ludork");

    internal static string DevelopmentRoot
    {
        get
        {
            string marker = Path.Combine(AppContext.BaseDirectory, ".ludork-development");
            return File.Exists(marker)
                ? Path.GetFullPath(File.ReadAllText(marker).Trim())
                : AppContext.BaseDirectory;
        }
    }

    public static string? FindDirectory(string relativePath)
    {
        foreach (string root in getRoots())
        {
            string path = Path.GetFullPath(Path.Combine(root, relativePath));
            if (Directory.Exists(path))
                return path;
        }
        return null;
    }

    internal static string? FindTemplateDirectory(string key)
    {
        foreach (string root in getRoots())
        {
            string parent = Path.Combine(root, "GameTemplates");
            if (!Directory.Exists(parent))
                continue;
            string[] matches = Directory.EnumerateDirectories(parent)
                .Where(path => string.Equals(Path.GetFileName(path), key, StringComparison.OrdinalIgnoreCase))
                .ToArray();
            if (matches.Length > 1)
                throw new InvalidDataException($"Duplicate game template directories match '{key}' under '{parent}'.");
            if (matches.Length == 1)
                return matches[0];
        }
        return null;
    }

    public static string? FindFile(params string[] parts)
    {
        string relativePath = Path.Combine(parts);
        foreach (string root in getRoots())
        {
            string path = Path.GetFullPath(Path.Combine(root, relativePath));
            if (File.Exists(path))
                return path;
        }
        return null;
    }

    internal static string? FindBuildTool(params string[] parts)
    {
        string relativePath = Path.Combine(parts);
        string packagedPath = Path.Combine(ContentRoot, "BuildTools", relativePath);
        if (File.Exists(packagedPath))
            return packagedPath;
        return FindFile("tools", relativePath);
    }

    public static string? FindToolchainDirectory()
    {
        string executable = OperatingSystem.IsWindows() ? "ludork-build.exe" : "ludork-build";
        string? tool = FindBuildTool("Toolchain", executable)
            ?? FindFile(".tools", "Toolchain", executable);
        return tool is null ? null : Path.GetDirectoryName(tool);
    }

    public static string? FindToolchainTool(ToolchainTool role)
    {
        string? directory = FindToolchainDirectory();
        if (directory is null)
            return null;
        string executable = "ludork-" + role.ToString().ToLowerInvariant()
            + (OperatingSystem.IsWindows() ? ".exe" : string.Empty);
        string path = Path.Combine(directory, executable);
        return File.Exists(path) ? path : null;
    }

    private static IEnumerable<string> getRoots()
    {
        string[] roots = OperatingSystem.IsMacOS()
            ?
            [
                ContentRoot,
                Environment.CurrentDirectory,
                AppContext.BaseDirectory,
                DevelopmentRoot,
            ]
            :
            [
                ContentRoot,
                DevelopmentRoot,
                Environment.CurrentDirectory,
            ];
        return roots
            .Where(Directory.Exists)
            .Select(Path.GetFullPath)
            .Distinct(StringComparer.OrdinalIgnoreCase);
    }
}
