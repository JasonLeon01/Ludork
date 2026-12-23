using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Platform.Storage;
using Ludork.Plugin.Avalonia;
using Ludork.Plugins.OfficialRandomMap.MapML;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Net.Http;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Plugins.OfficialRandomMap.UI;

internal sealed partial class AiMapPage
{
    private Task<bool> confirmAsync(string title, string message, bool information = false)
    {
        Window dialog = new()
        {
            Title = text.Text(title),
            Width = 468,
            SizeToContent = SizeToContent.Height,
            WindowStartupLocation = WindowStartupLocation.CenterOwner,
            CanResize = false,
            Background = PluginTheme.Brush("Background")
        };
        Button accept = new() { Content = text.Text(information ? "confirm" : title), MinWidth = 86 };
        Button decline = new() { Content = text.Text("cancel"), MinWidth = 86, IsVisible = !information };
        accept.Click += (_, _) => dialog.Close(true);
        decline.Click += (_, _) => dialog.Close(false);
        StackPanel buttons = line(decline, accept);
        buttons.HorizontalAlignment = HorizontalAlignment.Right;
        dialog.Content = new StackPanel
        {
            Margin = new Thickness(20),
            Spacing = 18,
            Children = { Heading(text),
                new ScrollViewer
                {
                    MaxHeight = 320,
                    Content = new TextBlock { Text = message, TextWrapping = TextWrapping.Wrap }
                }, buttons }
        };
        return dialog.ShowDialog<bool>(owner);
    }

    private Task showHelpAsync() => confirmAsync("aiHelpTitle", text.Text("aiHelp"), true);

    public Task PrepareAsync() => runAsync(ct => prepareAsync(null, ct));

    private async Task choosePythonAsync(CancellationToken token)
    {
        IReadOnlyList<IStorageFile> files = await owner.StorageProvider.OpenFilePickerAsync(new()
        {
            Title = text.Text("pythonPicker"),
            AllowMultiple = false
        });
        if (files.FirstOrDefault()?.TryGetLocalPath() is string path)
            await prepareAsync(path, token);
    }

    private async Task prepareAsync(string? chosen, CancellationToken token)
    {
        python = null;
        model = null;
        invalidate();
        string data = context.PluginDataDirectory;
        PythonSettings config = PythonSettings.Read(data);
        if (!config.Introduced)
        {
            await showHelpAsync();
            token.ThrowIfCancellationRequested();
            config = config with { Introduced = true };
            remember(config);
        }
        state.Text = text.Text("checkingPython");
        pythonText.Text = text.Text("checkingPython");
        modelText.Text = text.Text("checkingModel");
        Task<ModelRelease?> update = checkModelAsync(token);
        ModelRelease? cached = await cache.CachedAsync(token);
        modelText.Text = cached is null ? text.Text("noCache") : text.Format("cached", cached.Tag);
        string path = chosen ?? (File.Exists(config.Interpreter) ? config.Interpreter : PythonSettings.Detect());
        if (string.IsNullOrEmpty(path))
        {
            pythonText.Text = text.Text("noPython");
            state.Text = text.Text("chooseInterpreter");
            return;
        }
        PythonRunner runner = new(context.PluginDirectory, path);
        ToolTip.SetTip(pythonText, path);
        pythonText.Text = text.Text("testing");
        JsonObject result = await runner.ProbeAsync(token);
        if (result["success"]?.GetValue<bool>() != true)
        {
            pythonText.Text = text.Text("missingPackages");
            if (!await confirmAsync("initEnvironment", text.Format("initPrompt", path, result["error"]?.ToString() ?? "")))
            {
                state.Text = text.Text("cancelled");
                return;
            }
            token.ThrowIfCancellationRequested();
            state.Text = text.Text("installing");
            path = await runner.InstallAsync(data, token);
            runner = new(context.PluginDirectory, path);
            result = await runner.RunAsync(new { operation = "probe" }, token);
        }
        token.ThrowIfCancellationRequested();
        python = runner;
        pythonText.Text = text.Format("pythonReady", result["python"]!.ToString(), result["torch"]!.ToString());
        ToolTip.SetTip(pythonText, path);
        remember(new(true, path));
        if (cached is not null)
        {
            try
            {
                await runner.ValidateAsync(cache.Runs(cached), token);
                model = cached;
            }
            catch (Exception e) when (e is InvalidDataException or IOException)
            {
                modelText.Text = text.Text("invalidCache");
            }
        }
        ModelRelease? latest = await update;
        token.ThrowIfCancellationRequested();
        if (latest is null)
        {
            modelText.Text = model is null ? text.Text("offlineMissing") : text.Format("offline", model.Tag);
            state.Text = model is null ? text.Text("retryHint") : instructions();
            return;
        }
        if (model is null || ModelRelease.Patch(latest.Tag) > ModelRelease.Patch(model.Tag))
        {
            string previous = model?.Tag ?? text.Text("noCache");
            long bytes = 0;
            try
            {
                bytes = await ModelCache.DownloadSizeAsync(latest, token);
            }
            catch (Exception e) when (!token.IsCancellationRequested && isNetworkFailure(e))
            {
                bytes = 0;
            }
            token.ThrowIfCancellationRequested();
            string amount = bytes > 0 ? $"{bytes / 1000000.0:F2} MB" : text.Text("sizeUnknown");
            if (!await confirmAsync("download", text.Format("downloadPrompt", previous, latest.Tag, amount)))
            {
                modelText.Text = model is null ? text.Text("noCache") : text.Format("cached", model.Tag);
                state.Text = instructions();
                return;
            }
            state.Text = text.Format("downloading", latest.Tag);
            await cache.InstallAsync(latest, runner, token);
            model = latest;
        }
        modelText.Text = text.Format("cached", model.Tag);
        state.Text = instructions();
    }

    private void remember(PythonSettings settings)
    {
        try
        {
            settings.Save(context.PluginDataDirectory);
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException)
        {
            state.Text = text.Text("settingsError");
        }
    }

    private static bool isNetworkFailure(Exception e) =>
        e is HttpRequestException or TaskCanceledException or JsonException or InvalidDataException or IOException;

    private static async Task<ModelRelease?> checkModelAsync(CancellationToken token)
    {
        try
        {
            return await ModelCache.CheckAsync(token);
        }
        catch (Exception e) when (isNetworkFailure(e))
        {
            return null;
        }
    }
}
