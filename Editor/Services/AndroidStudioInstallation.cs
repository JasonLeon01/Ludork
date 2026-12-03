using Microsoft.Win32;
using System;
using System.IO;

namespace Ludork.Services;

internal static class AndroidStudioInstallation
{
    public static string? FindPath()
    {
        if (OperatingSystem.IsWindows())
        {
            foreach (string hive in new[] { "HKEY_CURRENT_USER", "HKEY_LOCAL_MACHINE" })
            {
                try
                {
                    if (Registry.GetValue(hive + @"\SOFTWARE\Android Studio", "Path", null) is not string path)
                        continue;
                    path = Environment.ExpandEnvironmentVariables(path);
                    if (Path.IsPathFullyQualified(path) && File.Exists(Path.Combine(path, "bin", "studio64.exe")))
                        return path;
                }
                catch (Exception exception) when (exception is IOException or UnauthorizedAccessException or System.Security.SecurityException)
                {
                    continue;
                }
            }
            string programFiles = Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles);
            string defaultPath = Path.Combine(programFiles, "Android", "Android Studio");
            return File.Exists(Path.Combine(defaultPath, "bin", "studio64.exe")) ? defaultPath : null;
        }
        const string systemPath = "/Applications/Android Studio.app";
        if (Directory.Exists(systemPath))
            return systemPath;
        string userPath = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile),
            "Applications", "Android Studio.app");
        return Directory.Exists(userPath) ? userPath : null;
    }
}
