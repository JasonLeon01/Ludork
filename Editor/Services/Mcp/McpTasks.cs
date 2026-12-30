using Ludork.Composition;
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Linq;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services.Mcp;

internal sealed class McpTasks(EditorProjectSession session, ProjectOperationCoordinator coordinator, Action<string> output)
{
    private const string WebPack = "web-pack";
    private const string MacOSXcode = "macos-xcode";
    private const string IOSXcode = "ios-xcode";
    internal static readonly string[] Operations = ["construct", "export", "play", WebPack, MacOSXcode, IOSXcode];
    internal string SessionId { get; } = Guid.NewGuid().ToString("N");
    internal bool Busy => coordinator.IsPending || coordinator.State != ProjectRunState.Idle;
    internal string State => coordinator.State.ToString();
    private readonly Queue<string> log = new();
    private long first;
    private string? id;
    private string? operation;
    private ProjectRunResult? result;
    private string? pluginId;
    private JsonNode? pluginOutput;

    internal static IEnumerable<McpTool> Tools()
    {
        yield return new("project_start", "Start one operation on saved data. Construct is Debug for Source only. Play requires current build and export. web-pack builds WebGL. macos-xcode and ios-xcode export Xcode projects. Packaging requires C++ Source on Windows or macOS and writes to dist with the saved version and Dev setting, without server credentials. Poll task_status and task_logs.",
            McpAccess.Run, McpSchema.Object(("operation", McpSchema.String("Operation", Operations), true),
                ("liveDebug", McpSchema.Boolean("Play only. Use Live Debug for this run without changing the project preference. Requires an individual window."), false),
                ("enableH5motaApi", McpSchema.Boolean("web-pack only. Enable the h5mota API using APP_NAME. Default false."), false),
                ("compileLua", McpSchema.Boolean("WebGL and Xcode only. Compile scripts with luac. Default false."), false),
                ("enablePerformanceMonitor", McpSchema.Boolean("ios-xcode only. Enable attachment to this project's running game. Default false."), false),
                ("enableVirtualJoystick", McpSchema.Boolean("web-pack and ios-xcode only. Enable the virtual joystick. Default false."), false),
                ("encryptShaders", McpSchema.Boolean("Xcode only. Encrypt shader files. Default false."), false),
                ("encryptData", McpSchema.Boolean("Xcode only. Encrypt Data. Default false."), false),
                ("encryptSaves", McpSchema.Boolean("Xcode only. Encrypt save files. Default false."), false),
                ("useLdPak", McpSchema.Boolean("Xcode only. Archive Assets, Data and Scripts in .ldpak files. Default false."), false)),
            (context, args, _) => Task.FromResult(context.Tasks.startProject(args)), ToolExecution.StartTask);
        yield return new("task_status", "Inspect the latest project task and runtime connection readiness. Only the latest task is retained.",
            McpAccess.Read, McpSchema.Object(("taskId", McpSchema.String("Expected task ID"), false)),
            (context, args, _) => Task.FromResult(context.Tasks.status(context.Options, args)), ToolExecution.Observe);
        yield return new("task_logs", "Read recent project console lines by cursor. Use nextCursor until caught up.",
            McpAccess.Read, McpSchema.Object(("taskId", McpSchema.String("Expected task ID"), false),
                ("cursor", McpSchema.Integer("Start cursor, default zero"), false),
                ("limit", McpSchema.Integer("Maximum lines, up to 500"), false)),
            (context, args, _) => Task.FromResult(context.Tasks.logs(context.Options, args)), ToolExecution.Observe);
        yield return new("task_cancel", "Cancel a pending Ludork task or stop its running game. Supply the current task ID.",
            McpAccess.Run, McpSchema.Object(("taskId", McpSchema.String("Task to cancel"), true)),
            async (context, args, _) => await context.Tasks.stopAsync(context.Options, args), ToolExecution.Observe);
    }

    internal object StartPlugin(string owner, string name, Func<CancellationToken, Task<JsonNode?>> run) =>
        start(name, owner, run);

    private object startProject(JsonObject args)
    {
        string action = args["operation"]!.GetValue<string>();
        if (args.ContainsKey("liveDebug") && action != "play")
            throw new McpException("invalid_arguments", "liveDebug requires play.");
        if (action is not (WebPack or MacOSXcode or IOSXcode))
        {
            if (args.Any(pair => pair.Key is not ("operation" or "liveDebug")))
                throw new McpException("invalid_arguments", "Packaging options require web-pack, macos-xcode or ios-xcode.");
            bool? liveDebug = args["liveDebug"]?.GetValue<bool>();
            if (liveDebug == true && !session.ProjectConfig.IndividualWindow)
                throw new McpException("unsupported", "Enable Individual Window before using Live Debug.");
            return start(action, liveDebug: liveDebug);
        }
        if (action != WebPack && args.ContainsKey("enableH5motaApi"))
            throw new McpException("invalid_arguments", "enableH5motaApi requires web-pack.");
        if (action != IOSXcode && args.ContainsKey("enablePerformanceMonitor"))
            throw new McpException("invalid_arguments", "enablePerformanceMonitor requires ios-xcode.");
        if (action == MacOSXcode && args.ContainsKey("enableVirtualJoystick"))
            throw new McpException("invalid_arguments", "enableVirtualJoystick requires web-pack or ios-xcode.");
        if (action == WebPack && (args.ContainsKey("encryptShaders") || args.ContainsKey("encryptData")
            || args.ContainsKey("encryptSaves") || args.ContainsKey("useLdPak")))
            throw new McpException("invalid_arguments", "Encryption and archiving require macos-xcode or ios-xcode.");
        if (session.ProjectConfig.IsStandalone || !(OperatingSystem.IsWindows() || OperatingSystem.IsMacOS()))
            throw new McpException("unsupported", "Packaging requires a C++ Source project on Windows or macOS.");
        if (!session.GameData.TryResolveProjectPath("dist", out _, allowMissing: true)
            || action == WebPack && !session.GameData.TryResolveProjectPath("build-web", out _, allowMissing: true))
            throw new McpException("invalid_path", "Build or output directory is inaccessible or linked.");
        ProjectPackPlatform platform = action switch
        {
            MacOSXcode => ProjectPackPlatform.MacOS,
            IOSXcode => ProjectPackPlatform.IOS,
            _ => ProjectPackPlatform.WebGL,
        };
        bool enabled(string name) => args[name]?.GetValue<bool>() ?? false;
        ProjectPackOptions pack = new(platform, enabled("compileLua"), enabled("encryptShaders"),
            enabled("encryptData"), enabled("encryptSaves"), enabled("useLdPak"))
        {
            Kind = action == WebPack ? ProjectPackKind.Game : ProjectPackKind.XcodeProject,
            Version = session.ProjectConfig.PackagingVersion,
            Dev = session.ProjectConfig.PackagingDev,
            EnableH5motaApi = enabled("enableH5motaApi"),
            EnableVirtualJoystick = enabled("enableVirtualJoystick"),
            EnablePerformanceMonitor = enabled("enablePerformanceMonitor"),
        };
        return start(action, pack: pack);
    }

    private object start(string action, string? owner = null, Func<CancellationToken, Task<JsonNode?>>? run = null,
        ProjectPackOptions? pack = null, bool? liveDebug = null)
    {
        if (Busy || id is not null && result is null)
            throw new McpException("busy", "Another operation is active.");
        if (session.MainViewModel.IsModified || session.ProjectSave.PendingInputPaths.Count != 0)
            throw new McpException("save_required", "Inspect project_changes and explicitly save all changes first.");
        if (action == "construct" && session.ProjectConfig.IsStandalone)
            throw new McpException("unsupported", "Standalone projects use a prebuilt runtime.");
        id = Guid.NewGuid().ToString("N");
        operation = action;
        pluginId = owner;
        pluginOutput = null;
        result = null;
        lock (log)
        {
            first = 0;
            log.Clear();
        }
        _ = runAsync(action, run, pack, liveDebug);
        return currentStatus();
    }

    private async Task runAsync(string action, Func<CancellationToken, Task<JsonNode?>>? run, ProjectPackOptions? pack, bool? liveDebug)
    {
        try
        {
            if (pack is not null)
                result = await packAsync(pack);
            else if (run is null)
                result = await coordinator.ExecuteAsync(Enum.Parse<EditorProjectOperationKind>(action, true), exportAsync, liveDebug);
            else
            {
                bool completed = await coordinator.ExecuteExclusiveAsync(ProjectRunState.Preparing, async token =>
                {
                    JsonNode? value = await Task.Run(() => run(token), token);
                    token.ThrowIfCancellationRequested();
                    pluginOutput = value;
                });
                result = completed ? ProjectRunResult.Completed() : ProjectRunResult.CancelledResult();
            }
        }
        catch (OperationCanceledException)
        {
            result = ProjectRunResult.CancelledResult();
        }
        catch (Exception error)
        {
            result = ProjectRunResult.Failed(ProjectRunFailure.LaunchFailed, error.Message);
        }
        if (!string.IsNullOrWhiteSpace(result.Detail))
            WriteLine(result.Detail);
    }

    private async Task<ProjectRunResult> exportAsync(CancellationToken token)
    {
        ProjectExportResult export = await session.ProjectRunner.ExportState.ExportAsync(output, token, session.ExternalChanges);
        return export.Success ? ProjectRunResult.Completed() : export.Cancelled ? ProjectRunResult.CancelledResult()
            : ProjectRunResult.Failed(ProjectRunFailure.ExportFailed, export.Detail);
    }

    private async Task<ProjectRunResult> packAsync(ProjectPackOptions options)
    {
        ProjectPackResult? package = null;
        Stopwatch stopwatch = Stopwatch.StartNew();
        EditorLog.Info("Pack", $"Starting MCP pack for {session.ProjectPath} (kind={options.Kind}, platform={options.Platform}, version={options.Version}, dev={options.Dev}).");
        await coordinator.PackAsync(async token =>
        {
            if (await session.ProjectConfig.FlushSaveAsync() is string configError)
            {
                package = ProjectPackResult.Failed(ProjectPackFailure.ProjectInvalid, configError);
                return;
            }
            await using IAsyncDisposable? suspension = OperatingSystem.IsWindows()
                ? await session.PreviewService.Runtime.SuspendAsync() : null;
            using ConsoleLogSession packLog = new();
            string? logError = packLog.Start(session.ProjectPath, "Pack");
            if (logError is not null)
                EditorLog.Warning("Pack", $"Failed to open Pack.log for {session.ProjectPath}: {logError}");
            ProjectExportService export = session.ProjectRunner.ExportState;
            ProjectPackService service = new(session.ProjectPath, export,
                (write, exportToken) => export.ExportAsync(write, exportToken, session.ExternalChanges,
                    options.Kind == ProjectPackKind.XcodeProject));
            service.OutputReceived += (_, text) =>
            {
                output(text);
                packLog.Write(text);
            };
            package = await service.PackAsync(options, token);
        });
        if (package is null || package.Failure == ProjectPackFailure.Cancelled)
        {
            EditorLog.Info("Pack", $"MCP pack cancelled for {session.ProjectPath} ({options.Kind}/{options.Platform}) after {stopwatch.ElapsedMilliseconds} ms.");
            return ProjectRunResult.CancelledResult();
        }
        if (package.Success)
        {
            EditorLog.Info("Pack", $"MCP pack succeeded for {session.ProjectPath} ({options.Kind}/{options.Platform}) in {stopwatch.ElapsedMilliseconds} ms.");
            return ProjectRunResult.Completed();
        }
        EditorLog.Error("Pack", $"MCP pack failed for {session.ProjectPath} ({options.Kind}/{options.Platform}) after {stopwatch.ElapsedMilliseconds} ms ({package.Failure}): {package.Detail}");
        return ProjectRunResult.Failed(ProjectRunFailure.PackFailed, $"{package.Failure} {package.Detail}".TrimEnd());
    }

    internal void WriteLine(string line)
    {
        lock (log)
        {
            if (log.Count >= 2000)
            {
                log.Dequeue();
                first++;
            }
            log.Enqueue(line.Length > 4096 ? line[..4096] : line);
        }
    }

    private void check(McpOptions options, JsonObject args)
    {
        if (pluginId is not null && !options.AllowedPlugins.Contains(pluginId))
            throw new McpException("permission_denied", "The current task belongs to an unauthorised plug-in.");
        if (args["taskId"] is JsonNode requested && requested.GetValue<string>() != id)
            throw new McpException("stale_task", "That task is no longer current.");
    }

    private object logs(McpOptions options, JsonObject args)
    {
        check(options, args);
        int cursor = Math.Max(0, args["cursor"]?.GetValue<int>() ?? 0);
        int limit = Math.Clamp(args["limit"]?.GetValue<int>() ?? 100, 1, 500);
        lock (log)
        {
            long start = Math.Clamp(cursor, first, first + log.Count);
            string[] lines = log.Skip((int)(start - first)).Take(limit).ToArray();
            return new { taskId = id, lines, nextCursor = start + lines.Length, truncated = cursor < first };
        }
    }

    private object status(McpOptions options, JsonObject args)
    {
        check(options, args);
        return currentStatus();
    }

    private object currentStatus()
    {
        var status = new
        {
            taskId = id, operation, state = State, connected = session.ProjectRunner.CanSendCommand,
            finished = result is not null, success = result?.Success, cancelled = result?.Cancelled,
            failure = result?.Failure.ToString(), detail = result?.Detail
        };
        if (pluginId is null)
            return status;
        JsonObject data = System.Text.Json.JsonSerializer.SerializeToNode(status, McpRegistry.Json)!.AsObject();
        data["output"] = pluginOutput?.DeepClone();
        return data;
    }

    private async Task<object> stopAsync(McpOptions options, JsonObject args)
    {
        check(options, args);
        if (id is null || result is not null || !coordinator.IsPending)
            throw new McpException("stale_task", "That operation has finished.");
        if (pluginId is null)
            await coordinator.StopAsync();
        else
            coordinator.Cancel();
        return status(options, args);
    }
}
