using Avalonia.Interactivity;
using Ludork.Services;
using Ludork.Views.Utils;
using System;
using System.IO;
using System.Text.Json;

namespace Ludork.Views;

public partial class MainWindow
{
    private async void onRunLocalServerClick(object? sender, RoutedEventArgs args)
    {
        if (viewModel?.CanEdit != true || !viewModel.ProjectConfig.IncludeServer)
            return;
        try
        {
            viewModel.ProjectConfig.RunLocalServer = RunLocalServerMenuItem.IsChecked;
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException or JsonException)
        {
            updateRunButtons();
            await AlertDialog.ShowAsync(this, LocaleService.Get("RUN_LOCAL_SERVER"), exception.Message);
        }
    }
}
