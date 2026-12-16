using Avalonia;
using System;
using System.IO;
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
        if (args.Length > 0 && args[0] == "--mcp")
        {
            Environment.ExitCode = McpHost.RunAsync(args).GetAwaiter().GetResult();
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
            Environment.ExitCode = exportProjectAsync(Path.GetFullPath(args[1])).GetAwaiter().GetResult();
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
        string? argument = Array.Find(args, value => value.EndsWith(".proj", StringComparison.OrdinalIgnoreCase));
        string? projectPath = argument is null ? null : Path.GetFullPath(argument);
        using EditorLaunchService instance = new();
        if (!instance.AcquireOrForward(projectPath))
            return;
        launches = instance;
        BuildAvaloniaApp().StartWithClassicDesktopLifetime(projectPath is null ? [] : [projectPath]);
    }

    private static async Task<int> exportProjectAsync(string projectPath)
    {
        if (!Directory.Exists(Path.Combine(projectPath, "Data")) || !Directory.Exists(Path.Combine(projectPath, "Scripts")))
        {
            Console.Error.WriteLine($"Project Data and Scripts directories are required: {projectPath}");
            return 1;
        }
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
                return 0;
            Console.Error.WriteLine(result.Cancelled ? "Export cancelled." : result.Detail);
            return 1;
        }
        catch (OperationCanceledException) when (cancellation.IsCancellationRequested)
        {
            Console.Error.WriteLine("Export cancelled.");
            return 1;
        }
        finally
        {
            Console.CancelKeyPress -= cancel;
        }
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
        => AppBuilder.Configure<App>()
            .UsePlatformDetect()
            .WithInterFont()
            .LogToTrace();
}
