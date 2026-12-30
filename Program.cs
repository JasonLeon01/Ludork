using Avalonia;
using Avalonia.Logging;
using System;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Runtime.InteropServices;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;
using Avalonia.Threading;
using Ludork.Services;
using Ludork.Services.Mcp;
using Ludork.Services.Plugins;

namespace Ludork;

sealed class Program
{
    private static EditorLaunchService? launches;

    [STAThread]
    public static void Main(string[] args)
    {
        registerGlobalExceptionHandlers();
        if (args.Length > 0 && args[0] == "--mcp")
        {
            EditorLog.StartProcess("Mcp", lazy: true);
            try
            {
                Environment.ExitCode = McpHost.RunAsync(args).GetAwaiter().GetResult();
            }
            catch (Exception exception)
            {
                EditorLog.RecordCrash("McpMain", exception);
                throw;
            }
            finally
            {
                EditorLog.Shutdown();
            }
            return;
        }
        if (args.Length > 0 && args[0] == "--export-project")
        {
            if (args.Length != 2)
            {
                Console.Error.WriteLine("Usage: Ludork --export-project <project-directory>");
                Environment.ExitCode = 1;
                return;
            }
            EditorLog.StartProcess("Export", lazy: true);
            try
            {
                Environment.ExitCode = exportProjectAsync(Path.GetFullPath(args[1])).GetAwaiter().GetResult();
            }
            catch (Exception exception)
            {
                EditorLog.RecordCrash("ExportMain", exception);
                throw;
            }
            finally
            {
                EditorLog.Shutdown();
            }
            return;
        }
        if (args.Length > 0 && string.Equals(args[0], "--check-build-info", StringComparison.Ordinal))
        {
            try
            {
                if (args.Length != 2)
                    throw new ArgumentException("Usage: Ludork --check-build-info <metadata-file>");
                EditorVersionService.ValidateBuildInfo(args[1]);
            }
            catch (Exception exception) when (exception is IOException or UnauthorizedAccessException
                or JsonException or InvalidOperationException or ArgumentException)
            {
                Console.Error.WriteLine(exception.Message);
                Environment.ExitCode = 1;
            }
            return;
        }
        if (args.Length > 0 && string.Equals(args[0], "--compile-locale", StringComparison.OrdinalIgnoreCase))
        {
            LocaleService.Compile();
            return;
        }
        if (args.Length > 0 && string.Equals(args[0], "--notify-shell-association-changed", StringComparison.OrdinalIgnoreCase))
        {
            ShellAssociationService.NotifyChanged();
            return;
        }
        if (args.Length > 0 && string.Equals(args[0], "--crash-monitor", StringComparison.Ordinal))
        {
            Environment.ExitCode = runCrashMonitor(args);
            return;
        }
        if (args.Length > 0 && string.Equals(args[0], "--crash-report", StringComparison.Ordinal))
        {
            Environment.ExitCode = runCrashReport(args);
            return;
        }
        string? argument = Array.Find(args, value => value.EndsWith(".proj", StringComparison.OrdinalIgnoreCase));
        string? projectPath = argument is null ? null : Path.GetFullPath(argument);
        try
        {
            using EditorLaunchService instance = new();
            if (!instance.AcquireOrForward(projectPath))
            {
                EditorCrashSession.MarkForwarded();
                return;
            }
            EditorLog.StartDesktop();
            EditorCrashSession.StartDesktop();
            EditorCrashSession.StartFallbackMonitorIfNeeded();
            logStartupBanner(projectPath);
            launches = instance;
            int exitCode = BuildAvaloniaApp().StartWithClassicDesktopLifetime(projectPath is null ? [] : [projectPath]);
            EditorLog.Info("App", $"Desktop lifetime exited with code {exitCode}.");
        }
        catch (Exception exception)
        {
            EditorLog.RecordCrash("Main", exception);
            throw;
        }
        finally
        {
            launches = null;
            EditorLog.Shutdown();
        }
    }

    private static async Task<int> exportProjectAsync(string projectPath)
    {
        if (!Directory.Exists(Path.Combine(projectPath, "Data")) || !Directory.Exists(Path.Combine(projectPath, "Scripts")))
        {
            string message = $"Project Data and Scripts directories are required: {projectPath}";
            EditorLog.Error("Export", message);
            Console.Error.WriteLine(message);
            return 1;
        }
        Stopwatch stopwatch = Stopwatch.StartNew();
        EditorLog.Info("Export", $"CLI export started for {projectPath}.");
        using CancellationTokenSource cancellation = new();
        void cancel(object? sender, ConsoleCancelEventArgs args)
        {
            args.Cancel = true;
            cancellation.Cancel();
        }
        Console.CancelKeyPress += cancel;
        try
        {
            LocaleService.Initialize(EditorSettings.Load().Language);
            using PluginWorkspace plugins = new(LocaleService.CurrentLanguage);
            await plugins.InitializeProjectAsync(projectPath, cancellation.Token);
            using ProjectStateWorker worker = new(projectPath);
            using ProjectExportService export = new(projectPath, worker, plugins);
            ProjectExportResult result = await export.ExportAsync(Console.WriteLine, cancellation.Token);
            if (result.Success)
            {
                EditorLog.Info("Export", $"CLI export succeeded for {projectPath} in {stopwatch.ElapsedMilliseconds} ms.");
                return 0;
            }
            string detail = result.Cancelled ? "Export cancelled." : result.Detail;
            if (result.Cancelled)
                EditorLog.Warning("Export", $"CLI export cancelled for {projectPath} after {stopwatch.ElapsedMilliseconds} ms.");
            else
                EditorLog.Error("Export", $"CLI export failed for {projectPath} after {stopwatch.ElapsedMilliseconds} ms: {detail}");
            Console.Error.WriteLine(detail);
            return 1;
        }
        catch (OperationCanceledException) when (cancellation.IsCancellationRequested)
        {
            EditorLog.Warning("Export", $"CLI export cancelled for {projectPath} after {stopwatch.ElapsedMilliseconds} ms.");
            Console.Error.WriteLine("Export cancelled.");
            return 1;
        }
        finally
        {
            Console.CancelKeyPress -= cancel;
        }
    }

    private static int runCrashMonitor(string[] args)
    {
        (int? pid, string? sessionPath, uint? exitCode) = parseCrashArguments(args);
        if (!pid.HasValue || string.IsNullOrWhiteSpace(sessionPath))
            return 1;

        try
        {
            using Process target = Process.GetProcessById(pid.Value);
            target.WaitForExit();
            if (OperatingSystem.IsWindows())
            {
                try
                {
                    exitCode = unchecked((uint)target.ExitCode);
                }
                catch (InvalidOperationException)
                {
                }
            }
        }
        catch (ArgumentException)
        {
        }
        catch (InvalidOperationException)
        {
        }

        EditorCrashSessionData? session = EditorCrashSession.Read(sessionPath);
        if (!EditorCrashSession.ShouldReportCrash(session, exitCode))
        {
            EditorCrashSession.TryDelete(sessionPath);
            return 0;
        }
        return showCrashReportDialog(sessionPath, pid, exitCode);
    }

    private static int runCrashReport(string[] args)
    {
        (int? pid, string? sessionPath, uint? exitCode) = parseCrashArguments(args);
        return showCrashReportDialog(sessionPath, pid, exitCode);
    }

    private static int showCrashReportDialog(string? sessionPath, int? pid, uint? exitCode)
    {
        try
        {
            LocaleService.Initialize(EditorSettings.Load().Language);
        }
        catch (Exception)
        {
        }
        EditorCrashReport report = EditorCrashReportBuilder.Build(sessionPath, pid, exitCode);
        App.PendingCrashReport = report;
        try
        {
            return BuildAvaloniaApp().StartWithClassicDesktopLifetime([]);
        }
        finally
        {
            App.PendingCrashReport = null;
            EditorCrashSession.TryDelete(sessionPath);
        }
    }

    private static (int? Pid, string? SessionPath, uint? ExitCode) parseCrashArguments(string[] args)
    {
        int? pid = null;
        string? sessionPath = null;
        uint? exitCode = null;
        for (int index = 1; index + 1 < args.Length; index += 2)
        {
            string flag = args[index];
            string value = args[index + 1];
            if (flag == "--pid" && int.TryParse(value, NumberStyles.Integer, CultureInfo.InvariantCulture, out int parsedPid))
                pid = parsedPid;
            else if (flag == "--session")
                sessionPath = value;
            else if (flag == "--exit-code" && uint.TryParse(value, NumberStyles.Integer, CultureInfo.InvariantCulture, out uint parsedCode))
                exitCode = parsedCode;
            else if (flag == "--exit-code" && int.TryParse(value, NumberStyles.Integer, CultureInfo.InvariantCulture, out int signedCode))
                exitCode = unchecked((uint)signedCode);
        }
        return (pid, sessionPath, exitCode);
    }

    private static void registerGlobalExceptionHandlers()
    {
        AppDomain.CurrentDomain.UnhandledException += (_, args) =>
        {
            if (args.ExceptionObject is Exception exception)
                EditorLog.RecordCrash(args.IsTerminating ? "AppDomain(Terminating)" : "AppDomain", exception);
            else
                EditorLog.Fatal("Crash", $"Unhandled non-exception object ({args.IsTerminating}): {args.ExceptionObject}");
        };
        TaskScheduler.UnobservedTaskException += (_, args) =>
        {
            EditorLog.Error("Crash", "Unobserved task exception.", args.Exception);
        };
    }

    private static void logStartupBanner(string? initialProjectPath)
    {
        string version = EditorVersionService.BaseVersion;
        try
        {
            version = EditorVersionService.FullVersion;
        }
        catch (Exception exception)
        {
            EditorLog.Warning("App", "Failed to read full build version.", exception);
        }
        EditorLog.Info(
            "App",
            $"Ludork Editor started (version={version}, dev={EditorVersionService.IsDevelopment}, "
            + $"os={RuntimeInformation.OSDescription}, arch={RuntimeInformation.ProcessArchitecture}/{RuntimeInformation.OSArchitecture}, "
            + $"runtime={RuntimeInformation.FrameworkDescription}, pid={Environment.ProcessId}, "
            + $"initialProject={(initialProjectPath ?? "(none)")}).");
    }

    internal static void ListenForLaunches(Func<string?, bool> activate)
        => launches?.Listen(async (path, token) => await Dispatcher.UIThread.InvokeAsync(
            () => activate(path), DispatcherPriority.Normal, token));

    internal static void ListenForMcp(App app)
    {
        if (launches is not null)
            McpDesktop.Listen(app, launches.McpPipeName, launches.Stopping);
    }

    public static AppBuilder BuildAvaloniaApp()
    {
        Logger.Sink = new AvaloniaEditorLogSink();
        return AppBuilder.Configure<App>()
            .UsePlatformDetect()
            .WithInterFont();
    }
}
