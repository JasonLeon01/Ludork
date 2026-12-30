using Ludork.Plugin.Abstractions;
using Ludork.Services.Mcp;
using Ludork.Models;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services.Plugins;

public sealed class PluginHost : IEditorPluginRuntime, IDisposable
{
    private readonly string editorLanguage;
    private readonly List<PluginRuntimeEntry> runtimePlugins = [];
    private readonly SemaphoreSlim initializationGate = new(1, 1);
    private bool initialized;
    private bool disposed;

    public PluginHost(string editorLanguage, PluginEnvironment? environment = null)
    {
        this.editorLanguage = string.IsNullOrWhiteSpace(editorLanguage)
            ? "en_GB"
            : editorLanguage;
        Environment = environment ?? PluginPaths.Resolve();
        Management = new PluginManagementService(Environment);
    }

    public PluginEnvironment Environment { get; }

    public PluginManagementService Management { get; }

    internal PluginHost? GlobalHost { get; init; }

    public bool IsInitialized => initialized;

    internal IEnumerable<McpTool> Tools => runtimePlugins
        .Where(plugin => plugin.Status == PluginRuntimeStatus.Loaded).SelectMany(plugin => plugin.Tools);

    public IReadOnlyList<PluginRuntimeInfo> Plugins =>
        runtimePlugins.Select(plugin => plugin.ToInfo()).ToArray();

    public IReadOnlyList<RegisteredPluginMenuCommand> MenuCommands =>
        runtimePlugins
            .Where(plugin => plugin.Status == PluginRuntimeStatus.Loaded)
            .SelectMany(plugin => plugin.MenuCommands.Select(command =>
                new RegisteredPluginMenuCommand(
                    plugin.RegistryEntry.Id,
                    plugin.Name,
                    plugin.SourcePath,
                    PluginPaths.GetPluginDataDirectory(
                        Environment,
                        plugin.RegistryEntry.Id),
                    PluginPaths.GetSecretStoreId(Environment, plugin.RegistryEntry.Id),
                    command)))
            .OrderBy(command => command.Command.Location)
            .ThenBy(command => command.Command.Order)
            .ToArray();

    public IReadOnlyList<RegisteredPluginMapContextMenuCommand> MapContextMenuCommands =>
        runtimePlugins
            .Where(plugin => plugin.Status == PluginRuntimeStatus.Loaded)
            .SelectMany(plugin => plugin.MapContextMenuCommands.Select(command =>
                new RegisteredPluginMapContextMenuCommand(
                    plugin.RegistryEntry.Id,
                    plugin.Name,
                    plugin.SourcePath,
                    PluginPaths.GetPluginDataDirectory(
                        Environment,
                        plugin.RegistryEntry.Id),
                    PluginPaths.GetSecretStoreId(Environment, plugin.RegistryEntry.Id),
                    command)))
            .OrderBy(command => command.Command.Order)
            .ToArray();

    public IReadOnlyList<RegisteredTextHintProvider> TextHintProviders =>
        runtimePlugins
            .Where(plugin => plugin.Status == PluginRuntimeStatus.Loaded)
            .SelectMany(plugin => plugin.TextHintProviders.Select(provider =>
                new RegisteredTextHintProvider(
                    plugin.RegistryEntry.Id,
                    plugin.Name,
                    provider)))
            .ToArray();

    public IReadOnlyList<RegisteredDisplayNameProvider> DisplayNameProviders =>
        runtimePlugins
            .Where(plugin => plugin.Status == PluginRuntimeStatus.Loaded)
            .SelectMany(plugin => plugin.DisplayNameProviders.Select(provider =>
                new RegisteredDisplayNameProvider(
                    plugin.RegistryEntry.Id,
                    plugin.Name,
                    provider)))
            .ToArray();

    public IReadOnlyList<RegisteredProjectOperationHook> BeforeRunHooks =>
        runtimePlugins
            .Where(plugin => plugin.Status == PluginRuntimeStatus.Loaded)
            .SelectMany(plugin => plugin.BeforeRunHooks.Select(hook =>
                new RegisteredProjectOperationHook(
                    plugin.RegistryEntry.Id,
                    plugin.Name,
                    hook)))
            .ToArray();

    public IReadOnlyList<RegisteredProjectOperationHook> BeforePackHooks =>
        runtimePlugins
            .Where(plugin => plugin.Status == PluginRuntimeStatus.Loaded)
            .SelectMany(plugin => plugin.BeforePackHooks.Select(hook =>
                new RegisteredProjectOperationHook(
                    plugin.RegistryEntry.Id,
                    plugin.Name,
                    hook)))
            .ToArray();

    public IReadOnlyList<RegisteredProjectOperationHook> BeforeExportHooks =>
        runtimePlugins
            .Where(plugin => plugin.Status == PluginRuntimeStatus.Loaded)
            .SelectMany(plugin => plugin.BeforeExportHooks.Select(hook =>
                new RegisteredProjectOperationHook(
                    plugin.RegistryEntry.Id,
                    plugin.Name,
                    hook)))
            .ToArray();

    public IReadOnlyList<RegisteredProjectTemplateMergeHook> TemplateMergeHooks =>
        runtimePlugins
            .Where(plugin => plugin.Status == PluginRuntimeStatus.Loaded)
            .SelectMany(plugin => plugin.TemplateMergeHooks.Select(hook =>
                new RegisteredProjectTemplateMergeHook(
                    plugin.RegistryEntry.Id,
                    plugin.Name,
                    hook)))
            .ToArray();

    public bool HasStartupFailures =>
        Management.RegistryDiagnostic.Length != 0
        || Management.StartupDiagnostics.Count != 0
        || runtimePlugins.Any(plugin => plugin.Status != PluginRuntimeStatus.Loaded);

    public string StartupFailureSummary
    {
        get
        {
            List<string> diagnostics = [];
            if (Management.RegistryDiagnostic.Length != 0)
                diagnostics.Add(Management.RegistryDiagnostic);
            diagnostics.AddRange(Management.StartupDiagnostics);
            foreach (PluginRuntimeEntry plugin in runtimePlugins)
            {
                if (plugin.Status == PluginRuntimeStatus.Loaded)
                    continue;
                diagnostics.Add(
                    $"{plugin.RegistryEntry.Id} ({plugin.Status}): {plugin.Diagnostic}");
            }
            return string.Join(
                System.Environment.NewLine + System.Environment.NewLine,
                diagnostics);
        }
    }

    public async Task InitializeAsync(CancellationToken cancellationToken = default,
        IProgress<EditorOperationProgress>? progress = null)
    {
        ObjectDisposedException.ThrowIf(disposed, this);
        await initializationGate.WaitAsync(cancellationToken);
        try
        {
            if (initialized)
                return;
            progress?.Report(new EditorOperationProgress("EDIT_OPERATION_PREPARING"));
            await Management.InitializeAsync(cancellationToken);
            PluginRegistryDocument registry = Management.Registry;
            HashSet<string> commandIds = new(StringComparer.Ordinal);
            if (GlobalHost is not null)
            {
                commandIds.UnionWith(GlobalHost.MenuCommands.Select(value => value.Command.Id));
                commandIds.UnionWith(GlobalHost.MapContextMenuCommands.Select(value => value.Command.Id));
            }
            for (int index = 0; index < registry.Plugins.Count; index++)
            {
                cancellationToken.ThrowIfCancellationRequested();
                PluginRegistryEntry registryEntry = registry.Plugins[index];
                progress?.Report(new EditorOperationProgress("EDIT_OPERATION_VALIDATING", registryEntry.Id));
                PluginRuntimeEntry runtime = await loadPluginAsync(
                    registryEntry,
                    index,
                    commandIds,
                    cancellationToken);
                runtimePlugins.Add(runtime);
            }
            initialized = true;
            int loadedCount = runtimePlugins.Count(plugin => plugin.Status == PluginRuntimeStatus.Loaded);
            int failedCount = runtimePlugins.Count - loadedCount;
            string scope = GlobalHost is null ? "global" : "project";
            if (HasStartupFailures)
            {
                EditorLog.Warning("Plugins", $"Initialized {scope} plugin host ({Environment.RegistryPath}): loaded={loadedCount}, failed={failedCount}.{System.Environment.NewLine}{StartupFailureSummary}");
            }
            else
            {
                EditorLog.Info("Plugins", $"Initialized {scope} plugin host ({Environment.RegistryPath}): loaded={loadedCount}.");
            }
        }
        finally
        {
            initializationGate.Release();
        }
    }

    public string? ResolveTextHint(TextHintContext context)
    {
        ObjectDisposedException.ThrowIf(disposed, this);
        foreach (PluginRuntimeEntry plugin in runtimePlugins)
        {
            if (plugin.Status != PluginRuntimeStatus.Loaded)
                continue;
            foreach (ITextHintProvider provider in plugin.TextHintProviders)
            {
                try
                {
                    string? result = provider.Resolve(context);
                    if (!string.IsNullOrWhiteSpace(result))
                        return result;
                }
                catch (Exception exception)
                {
                    EditorLog.Warning("Plugins", $"Text hint provider failed in plugin '{plugin.RegistryEntry.Id}': {exception.Message}", exception);
                    plugin.AddDiagnostic(
                        $"Text hint provider failed: {formatException(exception)}");
                }
            }
        }
        return null;
    }

    public string? ResolveDisplayName(DisplayNameContext context)
    {
        ObjectDisposedException.ThrowIf(disposed, this);
        foreach (PluginRuntimeEntry plugin in runtimePlugins)
        {
            if (plugin.Status != PluginRuntimeStatus.Loaded)
                continue;
            foreach (IDisplayNameProvider provider in plugin.DisplayNameProviders)
            {
                try
                {
                    string? result = provider.Resolve(context);
                    if (!string.IsNullOrWhiteSpace(result))
                        return result;
                }
                catch (Exception exception)
                {
                    EditorLog.Warning("Plugins", $"Display name provider failed in plugin '{plugin.RegistryEntry.Id}': {exception.Message}", exception);
                    plugin.AddDiagnostic(
                        $"Display name provider failed: {formatException(exception)}");
                }
            }
        }
        return null;
    }

    public IReadOnlyList<ProjectExportParticipant> GetExportParticipants(string projectPath)
    {
        ObjectDisposedException.ThrowIf(disposed, this);
        List<ProjectExportParticipant> participants = [];
        foreach (PluginRuntimeEntry plugin in runtimePlugins)
        {
            if (plugin.Status != PluginRuntimeStatus.Loaded)
                continue;
            foreach (IProjectExportHook hook in plugin.BeforeExportHooks)
            {
                try
                {
                    ProjectExportFiles files = hook.GetFiles(projectPath);
                    if (files is null || files.InputPaths is null || files.OutputPaths is null
                        || files.InputPaths.Any(string.IsNullOrWhiteSpace)
                        || files.OutputPaths.Any(string.IsNullOrWhiteSpace))
                    {
                        throw new InvalidDataException("Export hooks must declare non-null file lists with non-empty paths.");
                    }
                    Type hookType = hook.GetType();
                    string identity = string.Join(":",
                        plugin.RegistryEntry.Id,
                        plugin.Version,
                        hookType.FullName ?? hookType.Name,
                        hookType.Assembly.ManifestModule.ModuleVersionId.ToString("D"));
                    if (Environment.ProjectKey is not null)
                        identity = Environment.ProjectKey + ":" + identity;
                    participants.Add(new ProjectExportParticipant(identity, files));
                }
                catch (OperationCanceledException)
                {
                    throw;
                }
                catch (Exception exception)
                {
                    string message = $"[{plugin.Name}] Export file declaration failed: {formatException(exception)}";
                    plugin.AddDiagnostic(message);
                    throw new InvalidDataException(message, exception);
                }
            }
        }
        return participants;
    }

    public async Task<PluginResult> ExecuteBeforeProjectOperationAsync(
        ProjectOperationContext context)
    {
        ObjectDisposedException.ThrowIf(disposed, this);
        IReadOnlyList<RegisteredProjectOperationHook> hooks = context.Operation switch
        {
            ProjectOperationKind.Run => BeforeRunHooks,
            ProjectOperationKind.Pack => BeforePackHooks,
            ProjectOperationKind.Export => BeforeExportHooks,
            _ => [],
        };
        foreach (RegisteredProjectOperationHook registration in hooks)
        {
            context.CancellationToken.ThrowIfCancellationRequested();
            try
            {
                PluginResult result = await registration.Hook.ExecuteAsync(context);
                if (result.Success)
                    continue;
                string error = result.Error.Length == 0
                    ? "Plugin hook reported failure."
                    : result.Error;
                string message = $"[{registration.PluginName}] {error}";
                addRuntimeDiagnostic(registration.PluginId, message);
                context.Output.WriteLine(message);
                return PluginResult.Failed(message);
            }
            catch (OperationCanceledException) when (context.CancellationToken.IsCancellationRequested)
            {
                throw;
            }
            catch (Exception exception)
            {
                string message =
                    $"[{registration.PluginName}] {formatException(exception)}";
                addRuntimeDiagnostic(registration.PluginId, message);
                context.Output.WriteLine(message);
                return PluginResult.Failed(message);
            }
        }
        return PluginResult.Completed();
    }

    public IReadOnlyList<string> GetTemplateMergeFiles(ProjectTemplateMergeContext context)
    {
        ObjectDisposedException.ThrowIf(disposed, this);
        SortedSet<string> managed = new(StringComparer.Ordinal);
        HashSet<string> owners = new(StringComparer.OrdinalIgnoreCase);
        foreach (RegisteredProjectTemplateMergeHook registration in TemplateMergeHooks)
        {
            context.CancellationToken.ThrowIfCancellationRequested();
            try
            {
                IReadOnlyList<string> files = registration.Hook.GetManagedFiles(context);
                if (files is null)
                    throw new InvalidDataException("Template merge hooks must return a non-null file list.");
                foreach (string rawPath in files)
                {
                    string normalized = normalizeTemplateRelativePath(rawPath);
                    if (!owners.Add(normalized))
                        throw new InvalidDataException($"Template merge path has multiple owners: {normalized}");
                    managed.Add(normalized);
                }
            }
            catch (OperationCanceledException) when (context.CancellationToken.IsCancellationRequested)
            {
                throw;
            }
            catch (Exception exception)
            {
                string message = $"[{registration.PluginName}] Template merge file declaration failed: {formatException(exception)}";
                addRuntimeDiagnostic(registration.PluginId, message);
                throw new InvalidDataException(message, exception);
            }
        }
        return managed.ToArray();
    }

    public async Task<PluginResult> ExecuteTemplateMergeAsync(ProjectTemplateMergeContext context)
    {
        ObjectDisposedException.ThrowIf(disposed, this);
        foreach (RegisteredProjectTemplateMergeHook registration in TemplateMergeHooks)
        {
            context.CancellationToken.ThrowIfCancellationRequested();
            try
            {
                PluginResult result = await registration.Hook.MergeAsync(context);
                if (result.Success)
                    continue;
                string error = result.Error.Length == 0
                    ? "Plugin template merge hook reported failure."
                    : result.Error;
                string message = $"[{registration.PluginName}] {error}";
                addRuntimeDiagnostic(registration.PluginId, message);
                return PluginResult.Failed(message);
            }
            catch (OperationCanceledException) when (context.CancellationToken.IsCancellationRequested)
            {
                throw;
            }
            catch (Exception exception)
            {
                string message = $"[{registration.PluginName}] {formatException(exception)}";
                addRuntimeDiagnostic(registration.PluginId, message);
                return PluginResult.Failed(message);
            }
        }
        return PluginResult.Completed();
    }

    private static string normalizeTemplateRelativePath(string relativePath)
    {
        if (string.IsNullOrWhiteSpace(relativePath)
            || Path.IsPathRooted(relativePath)
            || relativePath.Contains('\\', StringComparison.Ordinal)
            || relativePath.Contains(':', StringComparison.Ordinal))
        {
            throw new InvalidDataException("Template merge paths must be project-relative paths using '/': " + relativePath);
        }
        string[] parts = relativePath.Split('/');
        if (parts.Any(part => part.Length == 0 || part is "." or ".."))
            throw new InvalidDataException("Template merge paths must not contain empty or traversal segments: " + relativePath);
        return string.Join('/', parts);
    }

    public async Task<IReadOnlyList<PluginManagementItem>> GetManagementItemsAsync(
        CancellationToken cancellationToken = default)
    {
        return await Management.GetItemsAsync(Plugins, cancellationToken);
    }

    public void Dispose()
    {
        if (disposed)
            return;
        disposed = true;
        foreach (PluginRuntimeEntry plugin in runtimePlugins)
            plugin.Dispose();
        runtimePlugins.Clear();
        initializationGate.Dispose();
    }

    private async Task<PluginRuntimeEntry> loadPluginAsync(
        PluginRegistryEntry registryEntry,
        int registryIndex,
        HashSet<string> commandIds,
        CancellationToken cancellationToken)
    {
        PluginEnvironment sourceEnvironment = Management.GetSourceEnvironment(registryEntry.Id);
        string sourcePath = Path.Combine(sourceEnvironment.PluginsDirectory, registryEntry.Directory);
        PluginRuntimeEntry runtime = new(registryIndex, registryEntry, sourcePath);
        PluginCompilation? compilation = null;
        try
        {
            if (GlobalHost is not null
                && (GlobalHost.Plugins.Any(value => value.Id == registryEntry.Id)
                    || GlobalHost.Management.Registry.Plugins.Any(value => value.Id == registryEntry.Id)))
            {
                throw new InvalidDataException($"Plugin ID conflicts with a global plugin: {registryEntry.Id}");
            }
            PluginPackage package = await Task.Run(() =>
            {
                PluginPaths.EnsureEnvironmentIsSafe(sourceEnvironment);
                PluginPackageInspector.EnsureManagedDirectoryIsSafe(
                    sourceEnvironment.PluginsDirectory,
                    registryEntry.Directory);
                return PluginPackageInspector.Inspect(sourcePath);
            }, cancellationToken);
            runtime.Name = package.Manifest.Name;
            runtime.Version = package.Manifest.Version;
            if (!string.Equals(package.Manifest.Id, registryEntry.Id, StringComparison.Ordinal))
            {
                throw new InvalidDataException(
                    $"Registry ID '{registryEntry.Id}' does not match manifest ID '{package.Manifest.Id}'.");
            }

            try
            {
                compilation = await Task.Run(() => PluginCompiler.Compile(
                    package,
                    registryIndex,
                    cancellationToken), cancellationToken);
            }
            catch (PluginCompilationException exception)
            {
                runtime.Status = PluginRuntimeStatus.CompileFailed;
                runtime.AddDiagnostic(exception.Message);
                return runtime;
            }

            cancellationToken.ThrowIfCancellationRequested();
            runtime.AddDiagnostic(compilation.Diagnostics);
            ConstructorInfo constructor = PluginEntryPoint.GetConstructor(
                package,
                compilation.Assembly);

            IEditorPlugin instance = (IEditorPlugin)constructor.Invoke(null);
            string pluginDataDirectory = PluginPaths.GetPluginDataDirectory(
                Environment,
                package.Manifest.Id);
            Directory.CreateDirectory(pluginDataDirectory);
            PluginRegistrar registrar = new(
                sourcePath,
                pluginDataDirectory,
                editorLanguage);
            instance.Register(registrar);
            IReadOnlyList<McpTool> tools = PluginTools.Create(package.Manifest.Id, sourcePath, registrar.Toolsets,
                Tools.Concat(GlobalHost?.Tools ?? []));
            foreach (PluginMenuCommand command in registrar.MenuCommands)
            {
                if (commandIds.Contains(command.Id))
                {
                    throw new InvalidOperationException(
                        $"Plugin command ID is already registered: {command.Id}");
                }
            }
            foreach (PluginMapContextMenuCommand command in registrar.MapContextMenuCommands)
            {
                if (commandIds.Contains(command.Id))
                {
                    throw new InvalidOperationException(
                        $"Plugin command ID is already registered: {command.Id}");
                }
            }
            foreach (PluginMenuCommand command in registrar.MenuCommands)
                commandIds.Add(command.Id);
            foreach (PluginMapContextMenuCommand command in registrar.MapContextMenuCommands)
                commandIds.Add(command.Id);
            runtime.LoadContext = compilation.LoadContext;
            runtime.Instance = instance;
            runtime.Tools = tools;
            runtime.MenuCommands = registrar.MenuCommands;
            runtime.MapContextMenuCommands = registrar.MapContextMenuCommands;
            runtime.TextHintProviders = registrar.TextHintProviders;
            runtime.DisplayNameProviders = registrar.DisplayNameProviders;
            runtime.BeforeRunHooks = registrar.BeforeRunHooks;
            runtime.BeforePackHooks = registrar.BeforePackHooks;
            runtime.BeforeExportHooks = registrar.BeforeExportHooks;
            runtime.TemplateMergeHooks = registrar.TemplateMergeHooks;
            runtime.Status = PluginRuntimeStatus.Loaded;
            compilation = null;
            return runtime;
        }
        catch (Exception exception) when (
            exception is IOException
            or UnauthorizedAccessException
            or InvalidDataException
            or JsonException)
        {
            runtime.Status = PluginRuntimeStatus.ManifestInvalid;
            runtime.AddDiagnostic(formatException(exception));
            return runtime;
        }
        catch (OperationCanceledException)
        {
            throw;
        }
        catch (Exception exception)
        {
            runtime.Status = PluginRuntimeStatus.InitializationFailed;
            runtime.AddDiagnostic(formatException(exception));
            return runtime;
        }
        finally
        {
            compilation?.LoadContext.Unload();
        }
    }

    private void addRuntimeDiagnostic(string pluginId, string diagnostic)
    {
        PluginRuntimeEntry? plugin = runtimePlugins.FirstOrDefault(
            value => string.Equals(
                value.RegistryEntry.Id,
                pluginId,
                StringComparison.Ordinal));
        plugin?.AddDiagnostic(diagnostic);
    }

    private static string formatException(Exception exception)
    {
        Exception current = exception;
        while (current is TargetInvocationException invocation
            && invocation.InnerException is not null)
        {
            current = invocation.InnerException;
        }
        return current.ToString();
    }
}
