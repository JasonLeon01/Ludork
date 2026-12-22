using System;
using System.IO;
using System.Text;

namespace Ludork.Plugin.Abstractions;

public static class FileSystemPaths
{
    public static StringComparison PlatformComparison { get; } = OperatingSystem.IsWindows()
        ? StringComparison.OrdinalIgnoreCase : StringComparison.Ordinal;

    public static StringComparer PlatformComparer { get; } = StringComparer.FromComparison(PlatformComparison);

    public static bool IsWindowsReservedDeviceName(string name)
    {
        ArgumentNullException.ThrowIfNull(name);
        int dot = name.IndexOf('.');
        ReadOnlySpan<char> stem = name.AsSpan(0, dot < 0 ? name.Length : dot).TrimEnd();
        if (stem.Length == 3)
            return Ascii.EqualsIgnoreCase(stem, "CON") || Ascii.EqualsIgnoreCase(stem, "PRN")
                || Ascii.EqualsIgnoreCase(stem, "AUX") || Ascii.EqualsIgnoreCase(stem, "NUL");
        return stem.Length == 4 && stem[3] is >= '1' and <= '9'
            && (Ascii.EqualsIgnoreCase(stem[..3], "COM") || Ascii.EqualsIgnoreCase(stem[..3], "LPT"));
    }

    public static bool TryGetRelativePath(string root, string path, out string relative, StringComparison? comparison = null)
    {
        string directory = Path.TrimEndingDirectorySeparator(Path.GetFullPath(root));
        string candidate = Path.TrimEndingDirectorySeparator(Path.GetFullPath(path));
        StringComparison mode = comparison ?? PlatformComparison;
        if (mode is not (StringComparison.Ordinal or StringComparison.OrdinalIgnoreCase))
            throw new ArgumentOutOfRangeException(nameof(comparison));
        if (candidate.Equals(directory, mode))
        {
            relative = ".";
            return true;
        }
        int start = Path.EndsInDirectorySeparator(directory) ? directory.Length : directory.Length + 1;
        if (candidate.Length <= start || !candidate.StartsWith(directory, mode)
            || candidate[start - 1] != Path.DirectorySeparatorChar)
        {
            relative = string.Empty;
            return false;
        }
        relative = candidate[start..];
        return true;
    }
}
