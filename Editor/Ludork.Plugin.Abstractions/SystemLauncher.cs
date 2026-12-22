using System;
using System.Diagnostics;
using System.IO;

namespace Ludork.Plugin.Abstractions;

public static class SystemLauncher
{
    public static void Open(string path, bool reveal = false)
    {
        using Process? process = Process.Start(createStartInfo(path, reveal));
    }

    private static ProcessStartInfo createStartInfo(string path, bool reveal)
    {
        string fullPath = Path.TrimEndingDirectorySeparator(Path.GetFullPath(path));
        string? parent = reveal ? Path.GetDirectoryName(fullPath) : null;
        ProcessStartInfo start;
        if (OperatingSystem.IsWindows())
        {
            if (fullPath.Contains('"'))
                throw new ArgumentException("Windows paths cannot contain double quotes.", nameof(path));
            start = parent is not null
                ? new ProcessStartInfo("explorer.exe", $"/select,\"{fullPath}\"")
                : new ProcessStartInfo(fullPath) { UseShellExecute = true };
        }
        else if (OperatingSystem.IsMacOS())
        {
            start = new ProcessStartInfo("/usr/bin/open");
            if (parent is not null)
                start.ArgumentList.Add("-R");
            start.ArgumentList.Add(fullPath);
        }
        else
        {
            start = new ProcessStartInfo("xdg-open");
            start.ArgumentList.Add(parent ?? fullPath);
        }
        return start;
    }
}
