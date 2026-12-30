using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.Http;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;
using Ludork.Plugin.Abstractions;

namespace Ludork.Services;

public sealed record ProjectCreationResult(string ProjectFilePath, bool AgentLinkMissing);

public sealed class ProjectTemplateService
{
    internal const string EmptyGameTemplate = "EMPTY";
    private static readonly HttpClient downloadClient = new() { Timeout = Timeout.InfiniteTimeSpan };
    private readonly HttpClient client;
    private readonly string cacheDirectory;
    private readonly string baseVersion;
    private readonly string gameVersion;

    public ProjectTemplateService() : this(downloadClient, EditorPaths.TemplateCacheDirectory,
        EditorVersionService.BaseVersion, EditorVersionService.GameVersion)
    {
    }

    internal ProjectTemplateService(HttpClient client, string cacheDirectory, string baseVersion, string gameVersion)
    {
        this.client = client;
        this.cacheDirectory = Path.GetFullPath(cacheDirectory);
        this.baseVersion = baseVersion;
        this.gameVersion = gameVersion;
    }

    public Task<ProjectCreationResult> CreateAsync(string targetPath, string appName, bool standalone, bool ffmpeg,
        IProgress<ProjectTemplateProgress> progress, CancellationToken cancellationToken, string? compiler = null,
        bool includeServer = false, string gameTemplate = EmptyGameTemplate, bool installAgentTemplates = false)
    {
        return Task.Run(() => createAsync(Path.GetFullPath(targetPath), appName.Trim(), standalone, ffmpeg,
            new ThrottledProgress(progress), cancellationToken, compiler, includeServer, gameTemplate,
            installAgentTemplates), cancellationToken);
    }

    private async Task<ProjectCreationResult> createAsync(string targetPath, string appName, bool standalone, bool ffmpeg,
        IProgress<ProjectTemplateProgress> progress, CancellationToken cancellationToken, string? compiler, bool includeServer,
        string gameTemplate, bool installAgentTemplates)
    {
        string? appNameError = ProjectNameValidation.GetAppNameError(appName);
        if (appNameError is not null)
            throw new ArgumentException(LocaleService.Get(appNameError), nameof(appName));
        if (string.IsNullOrEmpty(gameTemplate) || !gameTemplate.All(c => char.IsAsciiLetterOrDigit(c) || c is '_' or '-'))
            throw new ArgumentException(LocaleService.Get("NEW_PROJECT_TEMPLATE_INVALID"), nameof(gameTemplate));
        if (includeServer)
        {
            if (standalone)
                throw new InvalidOperationException(LocaleService.Get("LUDORK_SERVER_SOURCE_REQUIRED"));
            if (!ProjectNameValidation.IsValidServerProjectName(Path.GetFileName(targetPath)))
                throw new ArgumentException(LocaleService.Get("LUDORK_SERVER_PROJECT_NAME_INVALID"));
            if (!await ServerNodeService.IsAvailableAsync(cancellationToken))
                throw new InvalidOperationException(LocaleService.Get("LUDORK_SERVER_NODE_REQUIRED"));
        }
        if (OperatingSystem.IsWindows() && !standalone)
            await WindowsCompilerService.ValidateAsync(compiler, cancellationToken);
        if (Path.Exists(targetPath))
            throw new IOException(LocaleService.Get("PROJECT_EXISTS"));
        string parentPath = Path.GetDirectoryName(targetPath)!;
        string stagingPath = Path.Combine(parentPath, $".{Path.GetFileName(targetPath)}.{Guid.NewGuid():N}.creating");
        Stopwatch stopwatch = Stopwatch.StartNew();
        EditorLog.Info("Project", $"Creating project at {targetPath} (template={gameTemplate}, standalone={standalone}, ffmpeg={ffmpeg}, server={includeServer}, agents={installAgentTemplates}).");
        Directory.CreateDirectory(stagingPath);
        try
        {
            string templateName = GetLocalTemplateName(standalone, ffmpeg);
            string? sourcePath = EditorRuntimePaths.FindDirectory(Path.Combine("Templates", templateName));
            if (sourcePath is not null)
            {
                try
                {
                    await validateBaseAsync(sourcePath, standalone, ffmpeg, includeServer, cancellationToken);
                }
                catch (InvalidDataException exception)
                {
                    EditorLog.Warning("Project", $"Local template '{templateName}' failed validation; falling back to release archive: {exception.Message}");
                    sourcePath = null;
                }
            }
            if (sourcePath is not null)
                await ProjectTemplateArchive.CopyDirectoryAsync(sourcePath, stagingPath, progress, cancellationToken,
                    standalone ? null : includeServer);
            else
                await extractReleaseAsync(stagingPath, standalone, ffmpeg, includeServer, progress, cancellationToken);
            if (!includeServer)
                removeServer(stagingPath);
            if (!string.Equals(gameTemplate, EmptyGameTemplate, StringComparison.OrdinalIgnoreCase))
                await applyGameTemplateAsync(stagingPath, gameTemplate, includeServer, progress, cancellationToken);
            string entryTemplate = await validateTemplateAsync(stagingPath, templateName, "composed", includeServer, cancellationToken);
            string scripts = Path.Combine(stagingPath, RuntimeConstants.ScriptGroup);
            await File.WriteAllTextAsync(Path.Combine(scripts, RuntimeConstants.ScriptEntrySource),
                entryTemplate.Replace(ProjectToolConstants.AppNameToken, LuaStringLiteral.Quote(appName), StringComparison.Ordinal),
                cancellationToken);
            File.Delete(Path.Combine(scripts, RuntimeConstants.ScriptEntryTemplate));
            JsonObject config = new()
            {
                ["version"] = gameVersion,
                ["projectId"] = Guid.NewGuid().ToString("D"),
                ["Cpp"] = !standalone,
                ["IncludeServer"] = includeServer,
                ["RunLocalServer"] = includeServer,
                ["packaging"] = new JsonObject { ["version"] = "1.0.0", ["dev"] = false },
            };
            if (ffmpeg)
                config["ffmpeg"] = true;
            if (OperatingSystem.IsWindows() && !standalone && compiler is not null)
                config["compiler"] = Path.GetFullPath(compiler);
            await File.WriteAllTextAsync(Path.Combine(stagingPath, "Main.proj"),
                config.ToJsonString(new() { WriteIndented = true, NewLine = "\n" }), cancellationToken);
            bool agentLinkMissing = installAgentTemplates && !await AgentTemplateInstaller.InstallAsync(
                stagingPath, targetPath, EditorRuntimePaths.EditorExecutable, cancellationToken);
            cancellationToken.ThrowIfCancellationRequested();
            Directory.Move(stagingPath, targetPath);
            EditorLog.Info("Project", $"Created project at {targetPath} in {stopwatch.ElapsedMilliseconds} ms (agentLinkMissing={agentLinkMissing}).");
            return new ProjectCreationResult(Path.Combine(targetPath, "Main.proj"), agentLinkMissing);
        }
        catch (OperationCanceledException)
        {
            EditorLog.Info("Project", $"Project creation cancelled for {targetPath} after {stopwatch.ElapsedMilliseconds} ms.");
            throw;
        }
        catch (Exception exception)
        {
            EditorLog.Error("Project", $"Project creation failed for {targetPath} after {stopwatch.ElapsedMilliseconds} ms: {exception.Message}", exception);
            throw;
        }
        finally
        {
            if (Directory.Exists(stagingPath))
                Directory.Delete(stagingPath, true);
        }
    }

    public static string GetLocalTemplateName(bool standalone, bool ffmpeg)
    {
        string name = standalone ? "Standalone" : "Cpp";
        return ffmpeg ? name + "-ffmpeg" : name;
    }

    private async Task extractReleaseAsync(string stagingPath, bool standalone, bool ffmpeg, bool includeServer,
        IProgress<ProjectTemplateProgress> progress, CancellationToken cancellationToken)
    {
        string name = standalone ? "game-standalone" : "game-source";
        if (ffmpeg)
            name += "-ffmpeg";
        string archiveName = name + (standalone ? (OperatingSystem.IsWindows() ? "-windows-x64" : "-macos-arm64") : "") + ".tar.gz";
        await useArchiveAsync(archiveName, stagingPath, async archive =>
        {
            await ProjectTemplateArchive.ExtractAsync(archive, stagingPath, progress, cancellationToken,
                standalone ? null : includeServer);
            await validateBaseAsync(stagingPath, standalone, ffmpeg, includeServer, cancellationToken);
        }, progress, cancellationToken);
    }

    private async Task applyGameTemplateAsync(string stagingPath, string key, bool includeServer, IProgress<ProjectTemplateProgress> progress,
        CancellationToken cancellationToken)
    {
        async Task applyAsync(string source)
        {
            progress.Report(new(ProjectTemplateStage.Copying, 0, null));
            ProjectTemplateMergeContext mergeContext = new(
                stagingPath,
                source,
                key,
                LocaleService.CurrentLanguage,
                cancellationToken);
            IEditorPluginRuntime? runtime = TextHintService.Runtime;
            IReadOnlyList<string> skippedFiles = runtime?.GetTemplateMergeFiles(mergeContext) ?? [];
            List<string> arguments = ["game-template", "apply", source, stagingPath];
            if (includeServer)
                arguments.Add("--include-server");
            foreach (string relativePath in skippedFiles)
            {
                arguments.Add("--skip");
                arguments.Add(relativePath);
            }
            await runPackAsync(arguments, cancellationToken);
            if (runtime is not null)
            {
                PluginResult mergeResult = await runtime.ExecuteTemplateMergeAsync(mergeContext);
                if (!mergeResult.Success)
                    throw new InvalidDataException(mergeResult.Error);
            }
        }

        string? local = EditorRuntimePaths.FindTemplateDirectory(key);
        if (local is not null)
        {
            await applyAsync(local);
            return;
        }
        string extraction = stagingPath + ".game-template";
        Directory.CreateDirectory(extraction);
        try
        {
            await useArchiveAsync($"GT_{key.ToUpperInvariant()}.tar.gz", extraction, async archive =>
            {
                await ProjectTemplateArchive.ExtractAsync(archive, extraction, progress, cancellationToken);
                await runPackAsync(["game-template", "validate", extraction], cancellationToken);
            }, progress, cancellationToken);
            await applyAsync(extraction);
        }
        finally
        {
            if (Directory.Exists(extraction))
                Directory.Delete(extraction, true);
        }
    }

    private static async Task<string> runPackAsync(IReadOnlyList<string> arguments, CancellationToken cancellationToken)
    {
        ToolProcessResult result = await ToolProcessRunner.CaptureAsync(
            ToolchainProcess.CreateStartInfo(ToolchainTool.Pack, arguments), cancellationToken);
        if (result.ExitCode == ProjectToolConstants.ProjectExitCode)
            throw new InvalidDataException(LocaleService.Get("NEW_PROJECT_TEMPLATE_INVALID") + " " + result.StandardError.Trim());
        if (result.ExitCode != 0)
            throw new IOException($"ludork-toolchain pack ({result.ExitCode}) {result.StandardError.Trim()}");
        return result.StandardOutput;
    }

    private static void removeServer(string stagingPath)
    {
        if (!EditorPathSandbox.TryResolve(stagingPath, "Server", out string server, allowMissing: true))
            throw new InvalidDataException(LocaleService.Get("NEW_PROJECT_TEMPLATE_INVALID"));
        if (Path.Exists(server))
            Directory.Delete(server, true);
    }

    private async Task useArchiveAsync(string archiveName, string stagingPath, Func<string, Task> extractAsync,
        IProgress<ProjectTemplateProgress> progress, CancellationToken cancellationToken)
    {
        string archivePath = Path.Combine(cacheDirectory, archiveName);
        if (File.Exists(archivePath))
        {
            try
            {
                await extractAsync(archivePath);
                return;
            }
            catch (InvalidDataException)
            {
                File.Delete(archivePath);
                Directory.Delete(stagingPath, true);
                Directory.CreateDirectory(stagingPath);
            }
        }
        Directory.CreateDirectory(cacheDirectory);
        string downloadPath = Path.Combine(cacheDirectory, $".{archiveName}.{Guid.NewGuid():N}.download");
        try
        {
            await downloadAsync(archiveName, downloadPath, progress, cancellationToken);
            await extractAsync(downloadPath);
            cancellationToken.ThrowIfCancellationRequested();
            File.Move(downloadPath, archivePath, true);
        }
        finally
        {
            File.Delete(downloadPath);
        }
    }

    private async Task downloadAsync(string archiveName, string downloadPath,
        IProgress<ProjectTemplateProgress> progress, CancellationToken cancellationToken)
    {
        progress.Report(new(ProjectTemplateStage.Downloading, 0, null));
        Uri uri = new($"https://github.com/JasonLeon01/Ludork/releases/download/v{baseVersion}/{archiveName}");
        EditorLog.Info("Project", $"Downloading template archive {archiveName} from {uri}.");
        using HttpRequestMessage request = new(HttpMethod.Get, uri);
        request.Headers.UserAgent.ParseAdd($"Ludork/{baseVersion}");
        using HttpResponseMessage response = await client.SendAsync(request,
            HttpCompletionOption.ResponseHeadersRead, cancellationToken);
        if (response.StatusCode == HttpStatusCode.NotFound)
            throw new IOException(string.Format(LocaleService.Get("NEW_PROJECT_TEMPLATE_UNAVAILABLE"),
                baseVersion, archiveName));
        response.EnsureSuccessStatusCode();
        await DownloadProgressService.CopyAsync(response, downloadPath, progress, cancellationToken);
    }

    private static async Task<string> validateTemplateAsync(string root, string templateName, string stage,
        bool includeServer, CancellationToken cancellationToken)
    {
        List<string> arguments = ["game-template", "validate-project", root, "--template", templateName, "--stage", stage];
        if (includeServer)
            arguments.Add("--include-server");
        string output = await runPackAsync(arguments, cancellationToken);
        try
        {
            return JsonSerializer.Deserialize<string>(output)
                ?? throw new IOException("Missing entry template from ludork-toolchain pack.");
        }
        catch (JsonException exception)
        {
            throw new IOException("Invalid response from ludork-toolchain pack.", exception);
        }
    }

    private async Task validateBaseAsync(string root, bool standalone, bool ffmpeg, bool includeServer,
        CancellationToken cancellationToken)
    {
        await validateTemplateAsync(root, GetLocalTemplateName(standalone, ffmpeg), "base", includeServer, cancellationToken);
        string projectFile = Path.Combine(root, "Main.proj");
        if (!File.Exists(projectFile))
            throw new InvalidDataException(LocaleService.Get("NEW_PROJECT_TEMPLATE_INVALID"));
        try
        {
            await using FileStream stream = File.OpenRead(projectFile);
            using JsonDocument document = await JsonDocument.ParseAsync(stream, cancellationToken: cancellationToken);
            JsonElement config = document.RootElement;
            if (config.ValueKind != JsonValueKind.Object
                || !config.TryGetProperty("gameTemplate", out JsonElement gameTemplate)
                || gameTemplate.ValueKind != JsonValueKind.String || gameTemplate.GetString() != EmptyGameTemplate
                || !config.TryGetProperty("version", out JsonElement version)
                || version.ValueKind != JsonValueKind.String || version.GetString() != gameVersion
                || !config.TryGetProperty("Cpp", out JsonElement cpp)
                || cpp.ValueKind != (standalone ? JsonValueKind.False : JsonValueKind.True)
                || (config.TryGetProperty("ffmpeg", out JsonElement video)
                    ? video.ValueKind != (ffmpeg ? JsonValueKind.True : JsonValueKind.False)
                    : ffmpeg))
                throw new InvalidDataException(LocaleService.Get("NEW_PROJECT_TEMPLATE_INVALID"));
        }
        catch (JsonException exception)
        {
            throw new InvalidDataException(LocaleService.Get("NEW_PROJECT_TEMPLATE_INVALID"), exception);
        }
    }

    private sealed class ThrottledProgress(IProgress<ProjectTemplateProgress> progress) : IProgress<ProjectTemplateProgress>
    {
        private readonly Stopwatch timer = Stopwatch.StartNew();
        private ProjectTemplateProgress? previous;

        public void Report(ProjectTemplateProgress value)
        {
            if (previous == value)
                return;
            if (previous?.Stage == value.Stage && timer.ElapsedMilliseconds < 100
                && (!value.TotalBytes.HasValue || value.CompletedBytes != value.TotalBytes.Value))
                return;
            previous = value;
            timer.Restart();
            progress.Report(value);
        }
    }
}
