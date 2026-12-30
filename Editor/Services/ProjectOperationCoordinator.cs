using System;
using System.Diagnostics;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

public sealed class ProjectOperationCoordinator : IDisposable
{
    private readonly ProjectRunnerService runner;
    private readonly ProjectConfigService config;
    private readonly IProjectOperationInteraction interaction;
    private CancellationTokenSource? cancellation;
    private TaskCompletionSource? completion;
    private TaskCompletionSource? compilerCompletion;
    private bool disposed;
    private bool changingCompiler;

    public ProjectOperationCoordinator(ProjectRunnerService runner, ProjectConfigService config,
        IProjectOperationInteraction interaction)
    {
        this.runner = runner;
        this.config = config;
        this.interaction = interaction;
    }

    public ProjectRunState State { get; private set; }
    public bool IsPending => completion is not null || compilerCompletion is not null;
    public Task Completion => compilerCompletion?.Task ?? completion?.Task ?? Task.CompletedTask;
    public event EventHandler<ProjectRunState>? StateChanged;

    public void ObserveRunnerState(ProjectRunState state)
    {
        if (!disposed && !changingCompiler && !(IsPending && state == ProjectRunState.Idle))
            setState(state);
    }

    public void Cancel() => cancellation?.Cancel();

    public async Task StopAsync()
    {
        Cancel();
        long generation = runner.RunGeneration;
        await runner.SetPerformanceMonitoringAsync(false, generation);
        await runner.StopAsync(generation);
    }

    public Task ExecuteAsync(EditorProjectOperationKind action) => ExecuteAsync(action, null);

    internal async Task<ProjectRunResult> ExecuteAsync(EditorProjectOperationKind action,
        Func<CancellationToken, Task<ProjectRunResult>>? automatedExport, bool? liveDebug = null)
    {
        if (!canBegin())
            return ProjectRunResult.CancelledResult();
        bool sourceProject = !config.IsStandalone;
        bool debugging = action == EditorProjectOperationKind.Play && (liveDebug ?? config.LiveDebug);
        if (debugging && !interaction.IndividualWindow)
            return ProjectRunResult.Failed(ProjectRunFailure.ProjectInvalid, "Live Debug requires an individual window.");
        if (action == EditorProjectOperationKind.Construct && !sourceProject)
            return ProjectRunResult.Failed(ProjectRunFailure.ProjectInvalid, "Standalone projects cannot be built.");
        if (action == EditorProjectOperationKind.Play)
        {
            runner.ExportState.RefreshAvailability();
            if (sourceProject)
                runner.NativeBuildState.RefreshAvailability();
            if (sourceProject && !runner.NativeBuildState.HasSuccessfulBuild)
                return ProjectRunResult.Failed(ProjectRunFailure.BuildRequired, runner.NativeBuildState.Detail);
            if (!runner.ExportState.HasSuccessfulExport)
                return ProjectRunResult.Failed(ProjectRunFailure.ExportRequired, runner.ExportState.Detail);
        }
        using CancellationTokenSource operationCancellation = new();
        TaskCompletionSource operationCompletion = begin(operationCancellation);
        CancellationToken token = operationCancellation.Token;
        ProjectRunResult? result = null;
        bool building = action == EditorProjectOperationKind.Construct;
        Stopwatch stopwatch = Stopwatch.StartNew();
        EditorLog.Info("Operation", $"Started project operation {action} (source={sourceProject}, liveDebug={debugging}, automated={automatedExport is not null}).");
        try
        {
            if (action == EditorProjectOperationKind.Play)
                interaction.PrepareRun(debugging);
            setState(action switch
            {
                EditorProjectOperationKind.Construct => ProjectRunState.Building,
                EditorProjectOperationKind.Export => ProjectRunState.Exporting,
                _ => ProjectRunState.Preparing,
            });
            interaction.BeginOutput();
            if (action == EditorProjectOperationKind.Export)
            {
                result = automatedExport is null ? await interaction.ExportAsync(token) : await automatedExport(token);
                notifyCompleted(EditorProjectOperationKind.Export, result);
                return result;
            }
            while (true)
            {
                token.ThrowIfCancellationRequested();
                bool needsBuild = action == EditorProjectOperationKind.Construct
                    || sourceProject && !await runner.NativeBuildState.CheckAsync(token);
                if (needsBuild && action == EditorProjectOperationKind.Play)
                {
                    interaction.RestoreViewport();
                    if (automatedExport is not null)
                        return ProjectRunResult.Failed(ProjectRunFailure.BuildRequired, runner.NativeBuildState.Detail);
                    if (!await interaction.ConfirmRebuildAsync(token))
                    {
                        result = ProjectRunResult.CancelledResult();
                        return result;
                    }
                }
                result = null;
                building = needsBuild;
                setState(building ? ProjectRunState.Building : ProjectRunState.Preparing);
                token.ThrowIfCancellationRequested();
                if (automatedExport is null)
                {
                    if (needsBuild && !await interaction.PrepareCompilerAsync(token))
                        return ProjectRunResult.CancelledResult();
                    if (!await interaction.SaveAsync(needsBuild))
                        return ProjectRunResult.CancelledResult();
                }
                token.ThrowIfCancellationRequested();
                if (needsBuild)
                {
                    await using (IAsyncDisposable? suspension = OperatingSystem.IsWindows()
                        ? await interaction.SuspendNativeRuntimeAsync() : null)
                        result = await runner.BuildAsync(token);
                    notifyCompleted(EditorProjectOperationKind.Construct, result);
                    token.ThrowIfCancellationRequested();
                    if (!result.Success || action == EditorProjectOperationKind.Construct)
                        return result;
                    building = false;
                    setState(ProjectRunState.Preparing);
                }
                if (!await runner.ExportState.CheckAsync(token, liveDebug: debugging))
                {
                    interaction.RestoreViewport();
                    if (automatedExport is not null)
                        return ProjectRunResult.Failed(ProjectRunFailure.ExportRequired, runner.ExportState.Detail);
                    if (!await interaction.ConfirmReexportAsync(token))
                    {
                        result = ProjectRunResult.CancelledResult();
                        return result;
                    }
                    setState(ProjectRunState.Exporting);
                    result = await interaction.ExportAsync(token);
                    notifyCompleted(EditorProjectOperationKind.Export, result);
                    token.ThrowIfCancellationRequested();
                    if (!result.Success)
                        return result;
                    setState(ProjectRunState.Preparing);
                }
                ProjectWindowMode mode = interaction.IndividualWindow
                    ? ProjectWindowMode.Individual : ProjectWindowMode.Embedded;
                nint handle = await interaction.PrepareViewportAsync(mode);
                token.ThrowIfCancellationRequested();
                if (mode == ProjectWindowMode.Embedded && handle == nint.Zero)
                {
                    result = ProjectRunResult.Failed(ProjectRunFailure.EmbeddedHandleUnavailable, string.Empty);
                    return result;
                }
                result = await runner.StartAsync(new ProjectRunOptions(
                    config.IsStandalone, mode, handle, debugging, config.RunLocalServer), token);
                token.ThrowIfCancellationRequested();
                if (automatedExport is not null || result.Failure is not (ProjectRunFailure.BuildRequired or ProjectRunFailure.ExportRequired))
                    return result;
            }
        }
        catch (OperationCanceledException)
        {
            result = ProjectRunResult.CancelledResult();
            return result;
        }
        catch (ProjectStateCheckException exception)
        {
            result = ProjectRunResult.Failed(ProjectRunFailure.LaunchFailed, exception.Message);
            return result;
        }
        finally
        {
            if (result is { Success: true })
                EditorLog.Info("Operation", $"Project operation {action} completed in {stopwatch.ElapsedMilliseconds} ms.");
            else if (result is null || result.Cancelled)
                EditorLog.Info("Operation", $"Project operation {action} cancelled after {stopwatch.ElapsedMilliseconds} ms.");
            else
                EditorLog.Warning("Operation", $"Project operation {action} failed after {stopwatch.ElapsedMilliseconds} ms ({result.Failure}): {result.Detail}");
            interaction.EndOutput();
            finish(operationCompletion);
            if (automatedExport is null && result is { Success: false, Cancelled: false } && !interaction.IsClosing)
                await interaction.ShowFailureAsync(result, building);
        }
    }

    public Task PackAsync(Func<CancellationToken, Task> pack) => ExecuteExclusiveAsync(ProjectRunState.Packing, pack);

    internal async Task<bool> ExecuteExclusiveAsync(ProjectRunState state, Func<CancellationToken, Task> execute)
    {
        if (!canBegin())
            return false;
        using CancellationTokenSource operationCancellation = new();
        TaskCompletionSource operationCompletion = begin(operationCancellation);
        try
        {
            setState(state);
            await execute(operationCancellation.Token);
            return true;
        }
        finally
        {
            finish(operationCompletion);
        }
    }

    public void Dispose()
    {
        if (disposed)
            return;
        disposed = true;
        Cancel();
    }

    public async Task<bool> ChangeCompilerAsync(Func<Task<bool>> change)
    {
        if (disposed || changingCompiler || State is not (ProjectRunState.Idle or ProjectRunState.Running)
            || IsPending && State != ProjectRunState.Running)
            return false;
        Task previousOperation = completion?.Task ?? Task.CompletedTask;
        TaskCompletionSource switchCompletion = new(TaskCreationOptions.RunContinuationsAsynchronously);
        compilerCompletion = switchCompletion;
        changingCompiler = true;
        setState(ProjectRunState.Building);
        try
        {
            await StopAsync();
            await previousOperation;
            using CancellationTokenSource source = new();
            TaskCompletionSource operationCompletion = begin(source);
            setState(ProjectRunState.Building);
            try
            {
                return await change();
            }
            finally
            {
                finish(operationCompletion);
            }
        }
        finally
        {
            changingCompiler = false;
            compilerCompletion = null;
            setState(runner.State);
            switchCompletion.TrySetResult();
        }
    }

    private bool canBegin() => !disposed && !changingCompiler && !IsPending
        && runner.State == ProjectRunState.Idle && State == ProjectRunState.Idle;

    private void notifyCompleted(EditorProjectOperationKind operation, ProjectRunResult result)
    {
        if (!disposed && !interaction.IsClosing && !result.Cancelled && cancellation?.IsCancellationRequested != true)
            interaction.NotifyOperationCompleted(operation, result);
    }

    private TaskCompletionSource begin(CancellationTokenSource source)
    {
        cancellation = source;
        completion = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        return completion;
    }

    private void finish(TaskCompletionSource operationCompletion)
    {
        cancellation = null;
        completion = null;
        setState(runner.State);
        operationCompletion.TrySetResult();
    }

    private void setState(ProjectRunState state)
    {
        State = changingCompiler ? ProjectRunState.Building : state;
        StateChanged?.Invoke(this, State);
    }
}
