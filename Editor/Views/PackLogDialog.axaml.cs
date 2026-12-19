using Avalonia.Controls;
using Avalonia.Interactivity;
using Avalonia.Threading;
using Ludork.Services;
using Ludork.Views.Utils;
using System;

namespace Ludork.Views;

public partial class PackLogDialog : Window
{
    private bool closeEnabled;
    private readonly LogTextViewController logView;

    public PackLogDialog()
    {
        InitializeComponent();
        logView = new LogTextViewController(LogArea);
        Title = LocaleService.Get("PACK_TITLE");
        CloseButton.Content = LocaleService.Get("CLOSE");
        Closing += onClosing;
        Closed += (_, _) => logView.Dispose();
    }

    public void AppendLog(string text)
    {
        logView.Append(text);
    }

    public void Finish(ProjectPackResult result)
    {
        if (!Dispatcher.UIThread.CheckAccess())
        {
            Dispatcher.UIThread.Post(() => Finish(result));
            return;
        }

        if (result.Success)
        {
            AppendLog(Environment.NewLine + LocaleService.Get("PACK_SUCCESS") + Environment.NewLine);
        }
        else if (result.Failure == ProjectPackFailure.Cancelled)
        {
            AppendLog(Environment.NewLine + LocaleService.Get("PACK_CANCELLED") + Environment.NewLine);
        }
        else
        {
            string detail = result.Failure switch
            {
                ProjectPackFailure.ProjectInvalid => LocaleService.Get("PACK_NO_PROJECT") + Environment.NewLine + result.Detail,
                ProjectPackFailure.ExportFailed => LocaleService.Get("PACK_EXPORT_FAILED") + Environment.NewLine + result.Detail,
                ProjectPackFailure.PluginPreparationFailed => LocaleService.Get("PACK_PLUGIN_PREPARATION_FAILED") + Environment.NewLine + result.Detail,
                ProjectPackFailure.PlatformUnsupported => LocaleService.Get("PACK_PLATFORM_NOT_IMPLEMENTED") + Environment.NewLine + result.Detail,
                ProjectPackFailure.ToolMissing => LocaleService.Get("PACK_TOOL_MISSING") + Environment.NewLine + result.Detail,
                ProjectPackFailure.LaunchFailed => LocaleService.Get("PACK_LAUNCH_FAILED") + Environment.NewLine + result.Detail,
                ProjectPackFailure.ToolchainUnavailable => LocaleService.Get("PACK_IOS_TOOLCHAIN_UNAVAILABLE"),
                ProjectPackFailure.DeviceUnavailable => LocaleService.Get("PACK_IOS_DEVICE_UNAVAILABLE"),
                ProjectPackFailure.SigningUnavailable => LocaleService.Get("PACK_IOS_SIGNING_UNAVAILABLE"),
                ProjectPackFailure.MacOSSigningUnavailable => LocaleService.Get("PACK_MACOS_SIGNING_UNAVAILABLE"),
                ProjectPackFailure.IOSProjectUnsupported => LocaleService.Get("PACK_IOS_PROJECT_UNSUPPORTED"),
                ProjectPackFailure.HarmonyToolchainUnavailable => LocaleService.Get("PACK_HARMONY_TOOLCHAIN_UNAVAILABLE"),
                ProjectPackFailure.HarmonyDeviceUnavailable => LocaleService.Get("PACK_HARMONY_DEVICE_UNAVAILABLE"),
                ProjectPackFailure.HarmonySigningUnavailable => LocaleService.Get("PACK_HARMONY_SIGNING_UNAVAILABLE"),
                ProjectPackFailure.HarmonyProjectUnsupported => LocaleService.Get("PACK_HARMONY_PROJECT_UNSUPPORTED"),
                ProjectPackFailure.AndroidToolchainUnavailable => LocaleService.Get("PACK_ANDROID_TOOLCHAIN_UNAVAILABLE"),
                ProjectPackFailure.AndroidDeviceUnavailable => LocaleService.Get("PACK_ANDROID_DEVICE_UNAVAILABLE"),
                ProjectPackFailure.AndroidSigningUnavailable => LocaleService.Get("PACK_ANDROID_SIGNING_UNAVAILABLE"),
                ProjectPackFailure.AndroidProjectUnsupported => LocaleService.Get("PACK_ANDROID_PROJECT_UNSUPPORTED"),
                ProjectPackFailure.WebToolchainUnavailable => LocaleService.Get("PACK_WEB_TOOLCHAIN_UNAVAILABLE"),
                ProjectPackFailure.WebProjectUnsupported => LocaleService.Get("PACK_WEB_PROJECT_UNSUPPORTED"),
                ProjectPackFailure.LinuxToolchainUnavailable => LocaleService.Get("PACK_LINUX_TOOLCHAIN_UNAVAILABLE"),
                ProjectPackFailure.LinuxProjectUnsupported => LocaleService.Get("PACK_LINUX_PROJECT_UNSUPPORTED"),
                ProjectPackFailure.SaveEncryptionProjectUnsupported => LocaleService.Get("PACK_ENCRYPT_SAVES_PROJECT_UNSUPPORTED"),
                ProjectPackFailure.ServerProjectUnsupported => LocaleService.Get("LUDORK_SERVER_SOURCE_REQUIRED"),
                ProjectPackFailure.PackFailed => string.Format(LocaleService.Get("PACK_EXIT_CODE"), result.Detail),
                _ => result.Detail,
            };
            AppendLog(Environment.NewLine + detail + Environment.NewLine);
            AppendLog(Environment.NewLine + LocaleService.Get("PACK_FAILED") + Environment.NewLine);
        }

        closeEnabled = true;
        OperationProgress.IsVisible = false;
        CloseButton.IsEnabled = true;
    }

    private void onClosing(object? sender, WindowClosingEventArgs args)
    {
        if (!closeEnabled)
            args.Cancel = true;
    }

    private void onClose(object? sender, RoutedEventArgs args)
    {
        if (closeEnabled)
            Close();
    }
}
