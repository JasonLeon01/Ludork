using Ludork.Plugin.Abstractions;
using System;
using System.IO;
using System.Text;

namespace Ludork.Services;

internal static class ProjectNameValidation
{
    public static bool IsValidDirectoryName(string name)
    {
        if (name.Length == 0 || name is "." or ".." || name.IndexOfAny(Path.GetInvalidFileNameChars()) >= 0)
            return false;
        return !FileSystemPaths.IsWindowsReservedDeviceName(name)
            && (!OperatingSystem.IsWindows() || !name.EndsWith('.') && !name.EndsWith(' '));
    }

    public static bool IsValidServerProjectName(string name)
    {
        if (!IsValidDirectoryName(name) || Encoding.UTF8.GetByteCount(name) > 64 || name.IndexOfAny(['/', '\\']) >= 0)
            return false;
        foreach (char character in name)
            if (character < 32 || character == 127)
                return false;
        return true;
    }

    public static string? GetAppNameError(string value)
    {
        string name = value.Trim();
        if (name.Length == 0)
            return "NEW_PROJECT_APP_NAME_REQUIRED";
        if (!IsValidDirectoryName(name) || name.IndexOfAny(['/', '\\', ':']) >= 0)
            return "NEW_PROJECT_APP_NAME_INVALID";
        foreach (char character in name)
            if (character < 32 || character == 127)
                return "NEW_PROJECT_APP_NAME_INVALID";
        return null;
    }
}
