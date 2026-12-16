using System;
using System.IO;
using System.Linq;

namespace Ludork.Services.Mcp;

internal static partial class McpFiles
{
    private static string relative(ProjectDataStore data, string path)
        => Path.GetRelativePath(data.ProjectPath, path).Replace('\\', '/');

    private static bool sameExtension(string first, string second)
        => Path.GetExtension(first).Equals(Path.GetExtension(second), StringComparison.OrdinalIgnoreCase);

    internal static bool ValidSegment(string name)
    {
        if (name.Length == 0 || name.StartsWith('.') || name.EndsWith('.') || name.Trim() != name
            || name.IndexOfAny(['/', '\\', ':', '*', '?', '"', '<', '>', '|']) >= 0 || name.Any(char.IsControl))
            return false;
        string device = name.Split('.')[0].TrimEnd().ToUpperInvariant();
        return device is not ("CON" or "PRN" or "AUX" or "NUL")
            && !(device.Length == 4 && (device[..3] is "COM" or "LPT") && char.IsAsciiDigit(device[3]));
    }

    private static bool media(string path) => MediaFileTypes.GetContentType(path) is not null
        || Path.GetExtension(path).ToLowerInvariant() is ".png" or ".jpg" or ".jpeg" or ".gif" or ".webp" or ".bmp"
            or ".tga" or ".ico" or ".icns" or ".ttf" or ".otf";

    private static string resolveProjectPath(ProjectDataStore data, string path)
    {
        if (!(path.StartsWith("Assets/", StringComparison.Ordinal) || path.StartsWith("Data/", StringComparison.Ordinal))
            || !path.Split('/').All(ValidSegment)
            || !EditorPathSandbox.TryResolve(data.ProjectPath, path, out string file, allowMissing: true)
            || relative(data, file) != path)
            throw new McpException("invalid_path", "Use an exact project-relative Assets/ or Data/ path without links or traversal.");
        return file;
    }

    private static string resolveFile(ProjectDataStore data, string path, bool existing)
    {
        string file = resolveProjectPath(data, path);
        if (path.StartsWith("Assets/", StringComparison.Ordinal))
        {
            if (!media(path) || !GameAssetPath.IsCanonical("/Game/" + path))
                throw new McpException("invalid_path", "Expected an image, font, audio or video under Assets/.");
            if (existing && !data.AssetPaths.TryFromProjectFile(file, out _))
                throw new McpException("not_found", "Asset not found. Check the path and filename case.");
        }
        else
        {
            if (!GameDataPath.IsCanonical(path) || !path.EndsWith(".json", StringComparison.Ordinal)
                || DataConfig.isAnimationCache(file)
                || !data.tryGetDataLocation(file, out string section, out string key)
                || data.getSectionDataPath(section, section == "WorldMaps" ? key : ProjectDataStore.normalizeJsonKey(key)) != file
                || !existing && section == "WorldMaps")
                throw new McpException("invalid_path", "Expected a managed JSON resource under Data/.");
            McpAuthoring.CheckKey(data, section, section == "WorldMaps" ? key : ProjectDataStore.normalizeJsonKey(key));
            if (existing)
            {
                if (data.GetDocumentByPath(file) is not { Exists: true } document || document.Path != file)
                    throw new McpException("not_found", "Managed file not found in this editor session.");
                if (document.SavedState.InternalData is not null
                    && !EditorPathSandbox.TryResolve(data.ProjectPath, document.SavedPath, out _))
                    throw new McpException("invalid_path", "The last saved file is missing or contains a link.");
            }
        }
        if (!existing)
            requireNewDestination(data, file);
        return file;
    }

    private static void requireNewDestination(ProjectDataStore data, string file)
    {
        StringComparer comparer = data.AssetPaths.FileSystemComparer;
        if (Path.Exists(file) || data.AssetPaths.FileExists(file) || data.AssetPaths.DirectoryExists(file)
            || data.Documents.All.Any(document => document.Exists && comparer.Equals(document.Path, file))
            || data.ContainsDataPath(file, false))
            throw new McpException("already_exists", "The destination already exists on disk or in the editor.");
        if (relative(data, file).StartsWith("Assets/", StringComparison.Ordinal))
        {
            string parent = Path.GetDirectoryName(file)!;
            if (!GameAssetPath.TryResolveSelectionDirectory(data.ProjectPath, "/Game/" + relative(data, parent), out _)
                || !data.AssetPaths.DirectoryExists(parent))
                throw new McpException("invalid_path", "The destination folder must already exist under Assets/.");
        }
    }

    private static void checkFixedPath(ProjectDataStore data, string path)
    {
        if (data.GetBuiltInPathError([path]) is string error)
            throw new McpException("protected_path", error);
    }
}
