using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Text.Json;
using System.Text.Json.Serialization;
using System.Threading;
using System.Threading.Tasks;
using Ludork.Plugin.Abstractions;

namespace Ludork.Services;

public enum ProjectRunState
{
    Idle,
    Building,
    Exporting,
    Packing,
    Preparing,
    Running,
}

public enum ProjectRunFailure
{
    None,
    ProjectInvalid,
    PluginPreparationFailed,
    BuildToolMissing,
    BuildFailed,
    BuildRequired,
    ExportFailed,
    ExportRequired,
    ExecutableMissing,
    LaunchFailed,
    GameFailed,
    EmbeddedHandleUnavailable,
    ProtocolMismatch,
    PackFailed,
}

public enum ProjectWindowMode
{
    Embedded,
    Individual,
}

public sealed record ProjectRunOptions(
    bool IsStandaloneProject,
    ProjectWindowMode WindowMode,
    nint WindowHandle,
    bool LiveDebug = false,
    bool RunLocalServer = false);

public sealed record RuntimeInputEvent(
    string Type,
    string? Key = null,
    string? Button = null,
    int? X = null,
    int? Y = null,
    double? Delta = null,
    bool? Alt = null,
    bool? Control = null,
    bool? Shift = null,
    bool? System = null,
    string? Session = null,
    int? Unicode = null,
    string? Text = null,
    int? PreeditCaret = null,
    bool? Composing = null);

public sealed record ProjectRunResult(
    bool Success,
    bool Cancelled,
    ProjectRunFailure Failure,
    string Detail)
{
    public static ProjectRunResult Completed() => new(true, false, ProjectRunFailure.None, string.Empty);
    public static ProjectRunResult CancelledResult() => new(false, true, ProjectRunFailure.None, string.Empty);
    public static ProjectRunResult Failed(ProjectRunFailure failure, string detail) => new(false, false, failure, detail);
}

public sealed partial class ProjectRunnerService : IDisposable
{
    private const int BridgeProtocolVersion = RuntimeConstants.BridgeVersion;
    private const int MaximumBridgeMessageSize = RuntimeConstants.BridgeMessageBytes;
    private const int MaximumInputEventsPerBatch = RuntimeConstants.BridgeInputBatch;
    private const string PerformanceSamplePrefix = RuntimeConstants.ProfilerPrefix;
    private static readonly UTF8Encoding utf8 = new(false);
    private static readonly JsonSerializerOptions bridgeJsonOptions = new()
    {
        PropertyNamingPolicy = JsonNamingPolicy.CamelCase,
        DefaultIgnoreCondition = JsonIgnoreCondition.WhenWritingNull,
    };
    private readonly object processLock = new();
    private readonly SemaphoreSlim commandWriteLock = new(1, 1);
    private readonly string projectPath;
    private readonly ProjectOperationPipeline operationPipeline;
    private Process? activeProcess;
    private CancellationTokenSource? runCancellation;
    private TcpClient? commandClient;
    private long runGeneration;
    private long connectionGeneration;
    private bool disposed;
    private NativeBuildStateService? nativeBuildState;
    internal ProjectStateWorker StateWorker { get; }
    public ProjectExportService ExportState { get; }

    public ProjectRunnerService(string projectPath, IEditorPluginRuntime? pluginRuntime = null)
    {
        if (!Path.IsPathFullyQualified(projectPath))
            throw new ArgumentException(nameof(projectPath));
        this.projectPath = Path.TrimEndingDirectorySeparator(Path.GetFullPath(projectPath));
        operationPipeline = new ProjectOperationPipeline(this.projectPath, pluginRuntime);
        StateWorker = new ProjectStateWorker(this.projectPath);
        ExportState = new ProjectExportService(this.projectPath, StateWorker, pluginRuntime);
    }

    public ProjectRunState State { get; private set; }
    public bool CanSendCommand { get; private set; }
    public NativeBuildStateService NativeBuildState => nativeBuildState ??= new(projectPath, StateWorker);
    public long RunGeneration => Interlocked.Read(ref runGeneration);
    public long ConnectionGeneration => Interlocked.Read(ref connectionGeneration);
    public event EventHandler<string>? OutputReceived;
    public event EventHandler<PerformanceSample>? PerformanceSampleReceived;
    public event EventHandler<ProjectRunState>? StateChanged;
    public event EventHandler<bool>? CommandAvailabilityChanged;

    public async Task<ProjectRunResult> StartAsync(ProjectRunOptions options, CancellationToken cancellationToken = default)
    {
        if (disposed || State != ProjectRunState.Idle)
            return ProjectRunResult.CancelledResult();

        if (options.WindowMode == ProjectWindowMode.Embedded
            && (!OperatingSystem.IsWindows() || options.WindowHandle == nint.Zero))
        {
            return ProjectRunResult.Failed(
                ProjectRunFailure.EmbeddedHandleUnavailable,
                options.WindowHandle.ToString());
        }

        string? projectError = validateProject(options.IsStandaloneProject);
        if (projectError is not null)
            return ProjectRunResult.Failed(ProjectRunFailure.ProjectInvalid, projectError);

        Interlocked.Increment(ref runGeneration);

        CancellationTokenSource cancellation = CancellationTokenSource.CreateLinkedTokenSource(cancellationToken);
        lock (processLock)
            runCancellation = cancellation;

        try
        {
            setState(ProjectRunState.Preparing);
            PluginResult preparation = await operationPipeline.ExecuteAsync(
                ProjectOperationKind.Run,
                writeOutput,
                cancellation.Token);
            if (!preparation.Success)
            {
                return ProjectRunResult.Failed(
                    ProjectRunFailure.PluginPreparationFailed,
                    preparation.Error);
            }

            if (!options.IsStandaloneProject && !await NativeBuildState.CheckAsync(cancellation.Token))
                return ProjectRunResult.Failed(ProjectRunFailure.BuildRequired, NativeBuildState.Detail);
            if (!await ExportState.CheckAsync(cancellation.Token, liveDebug: options.LiveDebug))
                return ProjectRunResult.Failed(ProjectRunFailure.ExportRequired, ExportState.Detail);

            string executableName = OperatingSystem.IsWindows() ? "Main.exe" : "Main";
            string executablePath = options.IsStandaloneProject
                ? Path.Combine(projectPath, executableName)
                : Path.Combine(projectPath, "bin", "Debug", executableName);
            executablePath = Path.GetFullPath(executablePath);
            if (!File.Exists(executablePath))
                return ProjectRunResult.Failed(ProjectRunFailure.ExecutableMissing, executablePath);
            if (cancellation.IsCancellationRequested)
                return ProjectRunResult.CancelledResult();

            await using LocalServerSession? server = !options.IsStandaloneProject && options.RunLocalServer
                ? new LocalServerSession(writeOutput) : null;
            if (server is not null)
                await server.StartAsync(projectPath, cancellation.Token);
            cancellation.Token.ThrowIfCancellationRequested();
            int commandPort = reserveCommandPort();
            setState(ProjectRunState.Running);
            writeOutput($"> {executablePath}");
            EditorLog.Info("Run", $"Launching game: {executablePath} (mode={options.WindowMode}, liveDebug={options.LiveDebug}, localServer={server is not null}, port={commandPort}).");
            ProcessStartInfo gameStartInfo = createGameStartInfo(executablePath, commandPort, options);
            GameProcessResult gameResult = await runGameProcessAsync(gameStartInfo, commandPort, cancellation.Token);
            if (cancellation.IsCancellationRequested)
            {
                EditorLog.Info("Run", $"Game session stopped by user: {projectPath}");
                return ProjectRunResult.CancelledResult();
            }
            if (gameResult.ProtocolFailure is not null)
            {
                EditorLog.Error("Run", $"Game bridge protocol mismatch for {projectPath}: {gameResult.ProtocolFailure}");
                return ProjectRunResult.Failed(ProjectRunFailure.ProtocolMismatch, gameResult.ProtocolFailure);
            }
            if (gameResult.ExitCode == 0)
            {
                EditorLog.Info("Run", $"Game exited cleanly (code 0): {projectPath}");
                return ProjectRunResult.Completed();
            }
            EditorLog.Warning("Run", $"Game exited with non-zero code {gameResult.ExitCode}: {projectPath}");
            return ProjectRunResult.Failed(ProjectRunFailure.GameFailed, gameResult.ExitCode.ToString());
        }
        catch (OperationCanceledException)
        {
            return ProjectRunResult.CancelledResult();
        }
        catch (Win32Exception exception)
        {
            EditorLog.Error("Run", $"Failed to launch game for {projectPath}: {exception.Message}", exception);
            return ProjectRunResult.Failed(ProjectRunFailure.LaunchFailed, exception.Message);
        }
        catch (Exception exception) when (exception is InvalidOperationException or ProjectStateCheckException
            or IOException or UnauthorizedAccessException or TimeoutException)
        {
            EditorLog.Error("Run", $"Game run failed for {projectPath}: {exception.Message}", exception);
            return ProjectRunResult.Failed(ProjectRunFailure.LaunchFailed, exception.Message);
        }
        finally
        {
            closeCommandConnection();
            lock (processLock)
            {
                if (ReferenceEquals(runCancellation, cancellation))
                    runCancellation = null;
            }
            cancellation.Dispose();
            setState(ProjectRunState.Idle);
        }
    }

    public async Task<ProjectRunResult> BuildAsync(CancellationToken cancellationToken = default)
    {
        if (disposed || State != ProjectRunState.Idle)
            return ProjectRunResult.CancelledResult();
        string? projectError = validateProject(false);
        if (projectError is not null)
            return ProjectRunResult.Failed(ProjectRunFailure.ProjectInvalid, projectError);
        Interlocked.Increment(ref runGeneration);
        CancellationTokenSource cancellation = CancellationTokenSource.CreateLinkedTokenSource(cancellationToken);
        lock (processLock)
            runCancellation = cancellation;
        try
        {
            setState(ProjectRunState.Building);
            string? buildTool = EditorRuntimePaths.FindToolchainExecutable();
            if (buildTool is null)
                return ProjectRunResult.Failed(ProjectRunFailure.BuildToolMissing, EditorRuntimePaths.ToolchainExecutableName);
            ProcessStartInfo startInfo = ToolchainProcess.CreateStartInfo(
                buildTool, ToolchainTool.Build, ["native-build", projectPath, "Debug"], projectPath);
            writeOutput($"> {buildTool} build native-build \"{projectPath}\" Debug");
            Stopwatch buildWatch = Stopwatch.StartNew();
            EditorLog.Info("Build", $"Starting Debug native build for {projectPath}.");
            int exitCode = await runProcessAsync(startInfo, cancellation.Token);
            if (cancellation.IsCancellationRequested)
            {
                EditorLog.Info("Build", $"Debug native build cancelled for {projectPath} after {buildWatch.ElapsedMilliseconds} ms.");
                return ProjectRunResult.CancelledResult();
            }
            if (exitCode != 0)
            {
                EditorLog.Error("Build", $"Debug native build failed for {projectPath} with exit code {exitCode} after {buildWatch.ElapsedMilliseconds} ms.");
                return ProjectRunResult.Failed(ProjectRunFailure.BuildFailed, exitCode.ToString());
            }
            if (!await NativeBuildState.CheckAsync(cancellation.Token))
            {
                EditorLog.Warning("Build", $"Debug native build state verification failed for {projectPath}: {NativeBuildState.Detail}");
                return ProjectRunResult.Failed(ProjectRunFailure.BuildRequired, NativeBuildState.Detail);
            }
            EditorLog.Info("Build", $"Debug native build succeeded for {projectPath} in {buildWatch.ElapsedMilliseconds} ms.");
            return ProjectRunResult.Completed();
        }
        catch (OperationCanceledException)
        {
            return ProjectRunResult.CancelledResult();
        }
        catch (Exception exception) when (exception is Win32Exception or InvalidOperationException or ProjectStateCheckException)
        {
            EditorLog.Error("Build", $"Debug native build threw for {projectPath}: {exception.Message}", exception);
            return ProjectRunResult.Failed(ProjectRunFailure.BuildFailed, exception.Message);
        }
        finally
        {
            lock (processLock)
            {
                if (ReferenceEquals(runCancellation, cancellation))
                    runCancellation = null;
            }
            cancellation.Dispose();
            setState(ProjectRunState.Idle);
        }
    }

    public async Task<bool> SendCommandAsync(string command)
    {
        return await SendCommandAsync(command, RunGeneration);
    }

    public async Task<bool> SendCommandAsync(string command, long expectedRunGeneration)
    {
        string line = command.Trim();
        if (disposed || expectedRunGeneration != RunGeneration
            || line.Length == 0 || line.Contains('\r') || line.Contains('\n'))
            return false;

        BridgeMessage message = new(BridgeProtocolVersion, RuntimeConstants.BridgeCommand, line);
        return await sendBridgeMessageAsync(message, expectedRunGeneration);
    }

    public async Task<bool> SetPerformanceMonitoringAsync(
        bool enabled,
        long expectedRunGeneration)
    {
        if (disposed || expectedRunGeneration != RunGeneration)
            return false;
        BridgeMessage message = new(
            BridgeProtocolVersion,
            RuntimeConstants.BridgeControl,
            Name: RuntimeConstants.BridgePerformanceMonitor,
            Enabled: enabled);
        return await sendBridgeMessageAsync(message, expectedRunGeneration);
    }

    public async Task<bool> SendInputBatchAsync(
        IReadOnlyList<RuntimeInputEvent> events,
        long expectedRunGeneration,
        long expectedConnectionGeneration)
    {
        if (events.Count == 0)
            return true;
        for (int offset = 0; offset < events.Count; offset += MaximumInputEventsPerBatch)
        {
            int count = Math.Min(MaximumInputEventsPerBatch, events.Count - offset);
            RuntimeInputEvent[] batch = new RuntimeInputEvent[count];
            for (int index = 0; index < count; index++)
                batch[index] = events[offset + index];
            BridgeMessage message = new(BridgeProtocolVersion, RuntimeConstants.BridgeInput, Events: batch);
            if (!await sendBridgeMessageAsync(message, expectedRunGeneration, expectedConnectionGeneration))
                return false;
        }
        return true;
    }

    public Task StopAsync()
    {
        return StopAsync(RunGeneration);
    }

    internal async Task StopAsync(long expectedRunGeneration)
    {
        Process? process;
        CancellationTokenSource? cancellation;
        lock (processLock)
        {
            if (expectedRunGeneration != RunGeneration)
                return;
            process = activeProcess;
            cancellation = runCancellation;
        }
        if (process is null)
        {
            cancelRun(cancellation, expectedRunGeneration);
            return;
        }

        bool sent = State == ProjectRunState.Running
            && await sendBridgeMessageAsync(
                new(BridgeProtocolVersion, RuntimeConstants.BridgeShutdown),
                expectedRunGeneration);
        if (sent)
        {
            bool exited = false;
            using CancellationTokenSource timeout = new(TimeSpan.FromMilliseconds(200));
            try
            {
                await process.WaitForExitAsync(timeout.Token);
                exited = true;
            }
            catch (OperationCanceledException)
            {
            }
            if (exited)
                return;
        }
        if (expectedRunGeneration != RunGeneration)
            return;
        cancelRun(cancellation, expectedRunGeneration);
        ToolProcessRunner.TryKillProcessTree(process);
    }

    private void cancelRun(
        CancellationTokenSource? cancellation,
        long expectedRunGeneration)
    {
        lock (processLock)
        {
            if (expectedRunGeneration == RunGeneration
                && ReferenceEquals(runCancellation, cancellation))
            {
                cancellation?.Cancel();
            }
        }
    }

    private async Task<bool> sendBridgeMessageAsync(
        BridgeMessage message, long expectedRunGeneration, long? expectedConnectionGeneration = null)
    {
        byte[] json = JsonSerializer.SerializeToUtf8Bytes(message, bridgeJsonOptions);
        return await sendBridgeBytesAsync(json, expectedRunGeneration, expectedConnectionGeneration);
    }

    private async Task<bool> sendBridgeBytesAsync(
        byte[] json, long expectedRunGeneration, long? expectedConnectionGeneration = null,
        CancellationToken cancellationToken = default)
    {
        if (json.Length > MaximumBridgeMessageSize)
            return false;
        byte[] payload = new byte[json.Length + 1];
        json.CopyTo(payload, 0);
        payload[^1] = (byte)'\n';
        await commandWriteLock.WaitAsync(cancellationToken);
        TcpClient? client = null;
        try
        {
            if (cancellationToken.IsCancellationRequested || expectedRunGeneration != RunGeneration)
                return false;
            lock (processLock)
            {
                if (expectedConnectionGeneration is long connection && connection != connectionGeneration)
                    return false;
                client = commandClient;
            }
            if (client is null || !CanSendCommand)
                return false;
            await client.GetStream().WriteAsync(payload.AsMemory());
            return true;
        }
        catch (Exception exception) when (exception is IOException or SocketException or ObjectDisposedException)
        {
            if (client is not null)
            {
                clearCommandConnection(client);
                client.Dispose();
            }
            return false;
        }
        finally
        {
            commandWriteLock.Release();
        }
    }

    public void Stop()
    {
        CancellationTokenSource? cancellation;
        Process? process;
        lock (processLock)
        {
            cancellation = runCancellation;
            process = activeProcess;
            cancellation?.Cancel();
        }
        closeCommandConnection();
        if (process is not null)
            ToolProcessRunner.TryKillProcessTree(process);
    }

    public void Dispose()
    {
        if (disposed)
            return;
        disposed = true;
        Stop();
        nativeBuildState?.Dispose();
        ExportState.Dispose();
        StateWorker.Dispose();
    }

    private string? validateProject(bool standalone)
    {
        if (!Directory.Exists(projectPath))
            return projectPath;
        string projectFilePath = Path.Combine(projectPath, "Main.proj");
        if (!File.Exists(projectFilePath))
            return projectFilePath;
        if (!standalone)
        {
            string cmakePath = Path.Combine(projectPath, "CMakeLists.txt");
            if (!File.Exists(cmakePath))
                return cmakePath;
        }
        return null;
    }

    private ProcessStartInfo createGameStartInfo(
        string executablePath,
        int commandPort,
        ProjectRunOptions options)
    {
        ProcessStartInfo startInfo = new()
        {
            FileName = executablePath,
            WorkingDirectory = projectPath,
            UseShellExecute = false,
            RedirectStandardOutput = true,
            RedirectStandardError = true,
            StandardOutputEncoding = utf8,
            StandardErrorEncoding = utf8,
            CreateNoWindow = true,
        };
        startInfo.Environment.Remove("LUDORK_WINDOW_MODE");
        startInfo.Environment.Remove("LUDORK_WINDOW_HANDLE");
        startInfo.Environment.Remove("INDIVIDUAL");
        startInfo.Environment.Remove("WINDOWHANDLE");
        startInfo.Environment["LUDORK_COMMAND_PORT"] = commandPort.ToString(CultureInfo.InvariantCulture);
        startInfo.Environment["LUDORK_EDITOR"] = "1";
        startInfo.Environment.Remove("LUDORK_EDITOR_MODULE");
        if (options.LiveDebug && options.WindowMode == ProjectWindowMode.Individual)
            startInfo.Environment["LUDORK_EDITOR_MODULE"] = "LudorkLiveDebug";
        startInfo.Environment["LUDORK_WINDOW_MODE"] = options.WindowMode == ProjectWindowMode.Individual
            ? "individual"
            : "embedded";
        if (options.WindowMode == ProjectWindowMode.Embedded)
        {
            startInfo.Environment["LUDORK_WINDOW_HANDLE"] = unchecked((nuint)options.WindowHandle)
                .ToString(CultureInfo.InvariantCulture);
        }
        return startInfo;
    }

    private async Task<int> runProcessAsync(ProcessStartInfo startInfo, CancellationToken cancellationToken)
    {
        ToolProcessResult result = await ToolProcessRunner.StreamAsync(
            startInfo, null, writeOutput, writeOutput, cancellationToken, setActiveProcess, clearActiveProcess);
        return result.ExitCode;
    }

    private async Task<GameProcessResult> runGameProcessAsync(
        ProcessStartInfo startInfo,
        int commandPort,
        CancellationToken cancellationToken)
    {
        using Process process = createProcess(startInfo);
        using CancellationTokenSource commandCancellation = CancellationTokenSource.CreateLinkedTokenSource(cancellationToken);
        cancellationToken.ThrowIfCancellationRequested();
        if (!process.Start())
            throw new InvalidOperationException(startInfo.FileName);
        setActiveProcess(process);
        process.BeginOutputReadLine();
        process.BeginErrorReadLine();
        TaskCompletionSource<string> protocolFailure = new(TaskCreationOptions.RunContinuationsAsynchronously);
        Task commandTask = maintainCommandConnectionAsync(
            commandPort,
            protocolFailure,
            commandCancellation.Token);

        try
        {
            Task processExitTask = process.WaitForExitAsync(cancellationToken);
            Task completed = await Task.WhenAny(processExitTask, protocolFailure.Task);
            if (ReferenceEquals(completed, protocolFailure.Task))
            {
                string detail = await protocolFailure.Task;
                ToolProcessRunner.TryKillProcessTree(process);
                await process.WaitForExitAsync();
                process.WaitForExit();
                return new(process.ExitCode, detail);
            }
            await processExitTask;
            process.WaitForExit();
            return new(process.ExitCode, null);
        }
        catch (OperationCanceledException)
        {
            ToolProcessRunner.TryKillProcessTree(process);
            throw;
        }
        finally
        {
            commandCancellation.Cancel();
            closeCommandConnection();
            await commandTask;
            clearActiveProcess(process);
        }
    }

    private Process createProcess(ProcessStartInfo startInfo)
    {
        Process process = new()
        {
            StartInfo = startInfo,
            EnableRaisingEvents = true,
        };
        process.OutputDataReceived += (_, args) =>
        {
            if (args.Data is not null)
                writeOutput(args.Data);
        };
        process.ErrorDataReceived += (_, args) =>
        {
            if (args.Data is not null)
                writeOutput(args.Data);
        };
        return process;
    }

    private async Task maintainCommandConnectionAsync(
        int port,
        TaskCompletionSource<string> protocolFailure,
        CancellationToken cancellationToken)
    {
        try
        {
            while (!cancellationToken.IsCancellationRequested)
            {
                using TcpClient client = new(AddressFamily.InterNetwork);
                try
                {
                    await client.ConnectAsync(IPAddress.Loopback, port, cancellationToken);
                }
                catch (SocketException)
                {
                    client.Dispose();
                    await Task.Delay(50, cancellationToken);
                    continue;
                }

                client.NoDelay = true;
                NetworkStream stream = client.GetStream();
                RuntimeBridgeReader reader = new(stream, MaximumBridgeMessageSize);
                (string? Line, string? Error) readyMessage;
                try
                {
                    readyMessage = await reader.ReadAsync(cancellationToken);
                }
                catch (IOException)
                {
                    client.Dispose();
                    continue;
                }
                if (readyMessage.Error is not null)
                {
                    client.Dispose();
                    protocolFailure.TrySetResult(readyMessage.Error);
                    return;
                }
                if (readyMessage.Line is null)
                {
                    client.Dispose();
                    continue;
                }
                string? readyError = validateReadyMessage(readyMessage.Line);
                if (readyError is not null)
                {
                    client.Dispose();
                    protocolFailure.TrySetResult(readyError);
                    return;
                }
                setCommandConnection(client);
                long generation = RunGeneration;
                long connection = ConnectionGeneration;
                try
                {
                    while (!cancellationToken.IsCancellationRequested)
                    {
                        (string? line, string? error) = await reader.ReadAsync(cancellationToken);
                        if (error is null && line is not null)
                            error = receiveRuntimeMessage(line, generation, connection);
                        if (error is not null)
                        {
                            protocolFailure.TrySetResult(error);
                            return;
                        }
                        if (line is null)
                            break;
                    }
                }
                catch (IOException)
                {
                }
                catch (SocketException)
                {
                }
                catch (ObjectDisposedException)
                {
                }
                finally
                {
                    clearCommandConnection(client);
                    client.Dispose();
                }

                if (!cancellationToken.IsCancellationRequested)
                    await Task.Delay(50, cancellationToken);
            }
        }
        catch (OperationCanceledException)
        {
        }
    }

    private static string? validateReadyMessage(string line)
    {
        if (utf8.GetByteCount(line) > MaximumBridgeMessageSize)
            return "ready message exceeds the size limit";
        try
        {
            using JsonDocument document = JsonDocument.Parse(line);
            return validateBridgeEnvelope(document.RootElement, RuntimeConstants.BridgeReady);
        }
        catch (JsonException exception)
        {
            return exception.Message;
        }
    }

    private static int reserveCommandPort()
    {
        TcpListener listener = new(IPAddress.Loopback, 0);
        listener.Start();
        int port = ((IPEndPoint)listener.LocalEndpoint).Port;
        listener.Stop();
        return port;
    }

    private void setActiveProcess(Process process)
    {
        lock (processLock)
            activeProcess = process;
    }

    private void clearActiveProcess(Process process)
    {
        lock (processLock)
        {
            if (ReferenceEquals(activeProcess, process))
                activeProcess = null;
        }
    }

    private void setCommandConnection(TcpClient client)
    {
        lock (processLock)
        {
            commandClient = client;
            Interlocked.Increment(ref connectionGeneration);
        }
        setCanSendCommand(true);
    }

    private void clearCommandConnection(TcpClient client)
    {
        bool changed = false;
        lock (processLock)
        {
            if (ReferenceEquals(commandClient, client))
            {
                commandClient = null;
                Interlocked.Increment(ref connectionGeneration);
                changed = true;
            }
        }
        if (changed)
            setCanSendCommand(false);
    }

    private void closeCommandConnection()
    {
        TcpClient? client;
        lock (processLock)
        {
            client = commandClient;
            commandClient = null;
            Interlocked.Increment(ref connectionGeneration);
        }
        client?.Dispose();
        setCanSendCommand(false);
    }

    private sealed record BridgeMessage(
        int V,
        string Type,
        string? Command = null,
        IReadOnlyList<RuntimeInputEvent>? Events = null,
        string? Name = null,
        bool? Enabled = null);

    private sealed record GameProcessResult(int ExitCode, string? ProtocolFailure);

}
