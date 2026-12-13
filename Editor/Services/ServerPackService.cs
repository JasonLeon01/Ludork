using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.Formats.Tar;
using System.IO;
using System.IO.Compression;
using System.Text;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

internal static class ServerPackService
{
    public static async Task<ProjectPackResult> PackAsync(string projectPath, ServerPackSettings settings,
        string version, Action<string> writeOutput, CancellationToken cancellationToken)
    {
        if (settings.GetValidationError() is string error)
            return ProjectPackResult.Failed(ProjectPackFailure.ServerConfigurationInvalid, LocaleService.Get(error));
        string redact(string text) => ProjectPackService.RedactSensitiveValues(text, [settings.Key, settings.Password]);
        void log(string text) => writeOutput(redact(text));
        try
        {
            ProjectPackageMetadataResult metadata = await ProjectPackageMetadataService.ExecuteAsync(
                "release-version", null, version, false, cancellationToken).ConfigureAwait(false);
            if (metadata.ExitCode != 0)
                return ProjectPackResult.Failed(ProjectPackFailure.ServerConfigurationInvalid,
                    metadata.Error.Length != 0 ? metadata.Error : metadata.Output);
            ProcessStartInfo startInfo = await ServerNodeService.CreateStartInfoAsync(projectPath, cancellationToken)
                .ConfigureAwait(false);
            string dist = Path.Combine(projectPath, "dist");
            Directory.CreateDirectory(dist);
            string output = Path.Combine(dist, $"{settings.Project}-Server-{version}.tar.gz");
            if (!EditorPathSandbox.TryResolve(dist, output, out _, allowMissing: true))
                throw new InvalidDataException($"Invalid server package output: {output}");
            string temporary = Path.Combine(dist, $".{Guid.NewGuid():N}.tar.gz");
            string staging = Path.Combine(dist, $".server-{Guid.NewGuid():N}");
            try
            {
                startInfo.ArgumentList.Add("pack");
                startInfo.ArgumentList.Add(staging);
                string input = JsonSerializer.Serialize(new
                {
                    project = settings.Project,
                    key = settings.Key,
                    password = settings.Password,
                    gamePort = settings.GamePort,
                    managementPort = settings.ManagementPort,
                });
                ToolProcessResult result = await ToolProcessRunner.StreamAsync(startInfo,
                    (writer, token) => writer.WriteLineAsync(input.AsMemory(), token),
                    log, log, cancellationToken).ConfigureAwait(false);
                if (result.ExitCode != 0)
                    return ProjectPackResult.Failed(ProjectPackFailure.PackFailed, result.ExitCode.ToString());
                await archiveAsync(staging, settings.Project, temporary, cancellationToken).ConfigureAwait(false);
                cancellationToken.ThrowIfCancellationRequested();
                File.Move(temporary, output, true);
                log(output);
                return ProjectPackResult.Completed();
            }
            finally
            {
                File.Delete(temporary);
                if (Directory.Exists(staging))
                    deleteStaging(new DirectoryInfo(staging));
            }
        }
        catch (OperationCanceledException) when (cancellationToken.IsCancellationRequested)
        {
            return ProjectPackResult.Failed(ProjectPackFailure.Cancelled, string.Empty);
        }
        catch (Exception exception) when (exception is IOException or InvalidDataException or UnauthorizedAccessException
            or Win32Exception or InvalidOperationException or TimeoutException or ArgumentException)
        {
            return ProjectPackResult.Failed(ProjectPackFailure.LaunchFailed, redact(exception.Message));
        }
    }

    private static async Task archiveAsync(string source, string project, string path, CancellationToken cancellationToken)
    {
        string projectPrefix = $"projects/{Convert.ToHexStringLower(Encoding.UTF8.GetBytes(project))}/";
        HashSet<string> required = new(StringComparer.Ordinal)
        {
            "config/project.json", projectPrefix + "Main.lua", "package.json", "package-lock.json",
            "backend/main.js", "backend/management.js", "backend/lua-worker.js", "frontend/index.html",
            "tools/start.mjs", "start.sh", "start.bat",
        };
        await using FileStream stream = new(path, FileMode.CreateNew, FileAccess.Write, FileShare.None, 65536, true);
        await using GZipStream gzip = new(stream, CompressionLevel.Optimal);
        await using TarWriter writer = new(gzip, TarEntryFormat.Pax);
        foreach (string file in files(source, cancellationToken))
        {
            string name = Path.GetRelativePath(source, file).Replace(Path.DirectorySeparatorChar, '/');
            if (!isDeploymentFile(name, projectPrefix))
                throw new InvalidDataException($"Unexpected server package file: {name}");
            required.Remove(name);
            await using FileStream data = new(file, FileMode.Open, FileAccess.Read, FileShare.Read, 65536, true);
            PaxTarEntry entry = new(TarEntryType.RegularFile, "LudorkServer/" + name)
            {
                DataStream = data,
                Mode = UnixFileMode.UserRead | UnixFileMode.UserWrite,
            };
            if (name != "config/project.json")
                entry.Mode |= UnixFileMode.GroupRead | UnixFileMode.OtherRead;
            if (name.EndsWith(".sh", StringComparison.Ordinal))
                entry.Mode |= UnixFileMode.UserExecute | UnixFileMode.GroupExecute | UnixFileMode.OtherExecute;
            await writer.WriteEntryAsync(entry, cancellationToken).ConfigureAwait(false);
        }
        if (required.Count > 0)
            throw new InvalidDataException($"Missing server package files: {string.Join(", ", required)}");
    }

    private static void deleteStaging(FileSystemInfo entry)
    {
        if (entry is DirectoryInfo directory && !EditorPathSandbox.IsLink(entry))
            foreach (FileSystemInfo child in directory.EnumerateFileSystemInfos())
                deleteStaging(child);
        entry.Delete();
    }

    private static IEnumerable<string> files(string directory, CancellationToken cancellationToken)
    {
        if (EditorPathSandbox.IsLink(directory))
            throw new InvalidDataException($"Linked server package directory: {directory}");
        foreach (FileSystemInfo item in new DirectoryInfo(directory).EnumerateFileSystemInfos())
        {
            cancellationToken.ThrowIfCancellationRequested();
            if (EditorPathSandbox.IsLink(item) || item.Name.Contains('\\')
                || item.Name.Contains(':') || item.Name is ".git" or "node_modules" or ".env")
                throw new InvalidDataException($"Invalid server package entry: {item.Name}");
            if (item is DirectoryInfo)
            {
                foreach (string file in files(item.FullName, cancellationToken))
                    yield return file;
            }
            else
                yield return item.FullName;
        }
    }

    private static bool isDeploymentFile(string name, string projectPrefix)
    {
        if (name is "package.json" or "package-lock.json" or "README.md" or ".emmyrc.json"
            or "deploy.sh" or "deploy.bat" or "start.sh" or "start.bat" or "tools/deploy.mjs"
            or "tools/start.mjs" or "config/project.json" or "frontend/index.html")
            return true;
        string extension = Path.GetExtension(name);
        return name.StartsWith("backend/", StringComparison.Ordinal) && extension == ".js"
            || name.StartsWith("frontend/assets/", StringComparison.Ordinal) && extension is ".js" or ".css" or ".svg"
                or ".png" or ".jpg" or ".jpeg" or ".webp" or ".ico" or ".woff" or ".woff2"
            || name.StartsWith("third-party/", StringComparison.Ordinal) && extension is ".md" or ".txt"
            || (name.StartsWith("lua/", StringComparison.Ordinal) || name.StartsWith(projectPrefix, StringComparison.Ordinal))
                && extension == ".lua";
    }
}
