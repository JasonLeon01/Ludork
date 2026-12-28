using Avalonia.Controls;
using Avalonia.Interactivity;
using Avalonia.Media;
using Avalonia.Platform;
using Ludork.Services;
using Ludork.Views.Utils;
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Views;

public partial class PackSelectionDialog : Window
{
    private const string DevEcoStudioPath = "/Applications/DevEco-Studio.app";
    private const string DevEcoStudioEnvironment = "LUDORK_DEVECO_STUDIO";
    private bool? encryptionOptionsState;
    private bool encryptionOptionsExpanded;
    private readonly ProjectConfigService? projectConfig;
    private readonly string? projectPath;
    private readonly bool isStandalone;
    private readonly Func<Window, string?, Task<bool>>? applyCompiler;
    private CancellationTokenSource? validationCancellation;
    private int validationGeneration;
    private readonly MacOSSigningInputs macOSSigning = new();
    private readonly IOSSigningInputs iosSigning = new();
    private readonly HarmonySigningInputs harmonySigning;
    private readonly AndroidSigningInputs androidSigning = new();
    private readonly CancellationTokenSource lifetimeCancellation = new();
    private CancellationTokenSource? appNameCancellation;
    private int appNameGeneration;
    private string? appNameError;
    private bool versionValid;
    private bool appNameValid;
    private bool confirming;
    private bool opened;
    private bool closed;
    private bool? xcodeInstalled;
    private bool openingXcode;
    private string? wslDistribution;
    private readonly HashSet<ProjectPackPlatform> probingDevicePlatforms = [];
    private readonly HashSet<ProjectPackPlatform> unavailableDevicePlatforms = [];
    private bool updatingDeviceExportOption;

    public PackSelectionDialog() : this(null)
    {
    }

    public PackSelectionDialog(ProjectConfigService? projectConfig, string? projectPath = null,
        Func<Window, string?, Task<bool>>? applyCompiler = null)
    {
        this.projectConfig = projectConfig;
        this.projectPath = projectPath;
        this.applyCompiler = applyCompiler;
        isStandalone = projectConfig?.IsStandalone ?? true;
        InitializeComponent();
        CompilerSelection.StateChanged += (_, _) => updateConfirmState();
        harmonySigning = new(projectPath);
        MacOSSigningHost.Content = macOSSigning;
        IOSSigningHost.Content = iosSigning;
        HarmonySigningHost.Content = harmonySigning;
        AndroidSigningHost.Content = androidSigning;
        macOSSigning.StateChanged += (_, _) => updateConfirmState();
        iosSigning.StateChanged += (_, _) => updateConfirmState();
        harmonySigning.StateChanged += (_, _) => updateConfirmState();
        androidSigning.StateChanged += (_, _) => updateConfirmState();
        VersionLabel.Text = LocaleService.Get("PACK_RELEASE_VERSION");
        DevOption.Content = LocaleService.Get("PACK_DEV");
        H5motaApiOption.Content = LocaleService.Get("PACK_ENABLE_H5MOTA_API");
        VirtualJoystickOption.Content = LocaleService.Get("PACK_ENABLE_VIRTUAL_JOYSTICK");
        PerformanceMonitorOption.Content = LocaleService.Get("PACK_PERFORMANCE_MONITOR");
        XcodeProjectHint.Text = LocaleService.Get("PACK_XCODE_PROJECT_HINT");
        EditorInputs.ApplyEditable(VersionBox);
        VersionBox.Text = projectConfig?.PackagingVersion ?? "1.0.0";
        DevOption.IsVisible = !isStandalone;
        DevOption.IsChecked = !isStandalone && projectConfig?.PackagingDev == true;
        if (projectConfig?.IncludeServer == true && projectPath is not null)
        {
            ServerProjectLabel.Text = LocaleService.Get("NEW_PROJECT_NAME");
            ServerGamePortLabel.Text = LocaleService.Get("PACK_SERVER_GAME_PORT");
            ServerManagementPortLabel.Text = LocaleService.Get("PACK_SERVER_MANAGEMENT_PORT");
            ServerKeyLabel.Text = LocaleService.Get("LUDORK_SERVER_KEY");
            ServerPasswordLabel.Text = LocaleService.Get("PACK_SERVER_PASSWORD");
            EditorInputs.ApplyEditable(ServerProjectBox);
            EditorInputs.ApplyEditable(ServerGamePortBox);
            EditorInputs.ApplyEditable(ServerManagementPortBox);
            EditorInputs.ApplyEditable(ServerKeyBox);
            EditorInputs.ApplyEditable(ServerPasswordBox);
            ServerProjectBox.Text = Path.GetFileName(Path.TrimEndingDirectorySeparator(projectPath));
            ServerProjectBox.TextChanged += (_, _) => updateConfirmState();
            ServerGamePortBox.TextChanged += (_, _) => updateConfirmState();
            ServerManagementPortBox.TextChanged += (_, _) => updateConfirmState();
            ServerKeyBox.TextChanged += (_, _) => updateConfirmState();
            ServerPasswordBox.TextChanged += (_, _) => updateConfirmState();
        }
        VersionBox.TextChanged += async (_, _) => await validateVersionAsync();
        DevOption.IsCheckedChanged += async (_, _) => await validateVersionAsync();
        Closed += (_, _) =>
        {
            closed = true;
            ++validationGeneration;
            ++appNameGeneration;
            validationCancellation?.Cancel();
            appNameCancellation?.Cancel();
            lifetimeCancellation.Cancel();
            macOSSigning.CancelPendingOperations();
            iosSigning.CancelPendingOperations();
            harmonySigning.CancelPendingOperations();
            androidSigning.CancelPendingOperations();
            CompilerSelection.CancelPendingOperations();
            lifetimeCancellation.Dispose();
        };
        Activated += async (_, _) =>
        {
            if (opened && !confirming)
            {
                await Task.WhenAll(validateAppNameAsync(), refreshCompilerAsync());
            }
        };
        Closing += (_, args) => args.Cancel = confirming;
        Title = LocaleService.Get("PACK_PROJECT");
        MacOSSigningOption.Content = LocaleService.Get("PACK_MACOS_SIGN_APP");
        IosSignOption.Content = LocaleService.Get("PACK_IOS_SIGN_APP");
        IosSigningOption.Content = LocaleService.Get("PACK_IOS_MANUAL_SIGNING");
        HarmonySigningOption.Content = LocaleService.Get("PACK_HARMONY_SIGN_HAP");
        ExportToHarmonyDeviceOption.Content = LocaleService.Get("PACK_EXPORT_TO_HARMONY_DEVICE");
        AndroidSigningOption.Content = LocaleService.Get("PACK_ANDROID_SIGN_APK");
        TemporaryAndroidSigningOption.Content = LocaleService.Get("PACK_ANDROID_TEMPORARY_SIGNING");
        ExportToAndroidDeviceOption.Content = LocaleService.Get("PACK_EXPORT_TO_ANDROID_DEVICE");
        ExportToIPhoneOption.Content = LocaleService.Get("PACK_EXPORT_TO_IPHONE");
        EncryptionOptionsTitle.Text = LocaleService.Get("PACK_ENCRYPT_GAME_DATA");
        LuacOption.Content = LocaleService.Get("PACK_USE_LUAC");
        EncryptShadersOption.Content = LocaleService.Get("PACK_ENCRYPT_SHADERS");
        EncryptDataOption.Content = LocaleService.Get("PACK_ENCRYPT_DATA");
        EncryptSavesOption.Content = LocaleService.Get("PACK_ENCRYPT_SAVES");
        UseLdPakOption.Content = LocaleService.Get("PACK_USE_LDPAK");
        ConfirmButton.Content = LocaleService.Get("CONFIRM");
        CancelButton.Content = LocaleService.Get("CANCEL");
        EncryptSavesOption.IsEnabled = !isStandalone;
        PlatformList.SelectionChanged += (_, _) =>
        {
            updatePlatformOptions();
            OptionsScroll.Offset = default;
        };
        MacOSSigningOption.IsCheckedChanged += (_, _) => updatePlatformOptions();
        IosSignOption.IsCheckedChanged += (_, _) => updatePlatformOptions();
        IosSigningOption.IsCheckedChanged += (_, _) => updatePlatformOptions();
        HarmonySigningOption.IsCheckedChanged += (_, _) => updatePlatformOptions();
        AndroidSigningOption.IsCheckedChanged += (_, _) => updatePlatformOptions();
        TemporaryAndroidSigningOption.IsCheckedChanged += (_, _) => updatePlatformOptions();
        ExportToIPhoneOption.IsCheckedChanged += async (_, _) =>
            await onDeviceExportOptionChangedAsync(ProjectPackPlatform.IOS, ExportToIPhoneOption);
        ExportToHarmonyDeviceOption.IsCheckedChanged += async (_, _) =>
            await onDeviceExportOptionChangedAsync(ProjectPackPlatform.HarmonyOS, ExportToHarmonyDeviceOption);
        ExportToAndroidDeviceOption.IsCheckedChanged += async (_, _) =>
            await onDeviceExportOptionChangedAsync(ProjectPackPlatform.Android, ExportToAndroidDeviceOption);
        EncryptGameDataOption.Click += (_, _) => toggleEncryptionOptions();
        LuacOption.IsCheckedChanged += (_, _) => updateEncryptionOptionsState();
        EncryptShadersOption.IsCheckedChanged += (_, _) => updateEncryptionOptionsState();
        EncryptDataOption.IsCheckedChanged += (_, _) => updateEncryptionOptionsState();
        EncryptSavesOption.IsCheckedChanged += (_, _) => updateEncryptionOptionsState();
        updateEncryptionOptionsState();
        if (OperatingSystem.IsWindows())
            addPlatform(ProjectPackPlatform.Win32, "PACK_PLATFORM_WIN32");
        if (OperatingSystem.IsMacOS())
        {
            addPlatform(ProjectPackPlatform.MacOS, "PACK_PLATFORM_MACOS");
            if (!isStandalone)
                addPlatform(ProjectPackPlatform.IOS, "PACK_PLATFORM_IOS");
        }
        if (!isStandalone && (OperatingSystem.IsWindows() || OperatingSystem.IsMacOS()))
        {
            addPlatform(ProjectPackPlatform.MacOS, "PACK_MACOS_XCODE_PROJECT", ProjectPackKind.XcodeProject);
            addPlatform(ProjectPackPlatform.IOS, "PACK_IOS_XCODE_PROJECT", ProjectPackKind.XcodeProject);
            if (OperatingSystem.IsMacOS() && hasDevEcoStudio())
                addPlatform(ProjectPackPlatform.HarmonyOS, "PACK_PLATFORM_HARMONYOS");
            if (AndroidStudioInstallation.FindPath() is not null)
                addPlatform(ProjectPackPlatform.Android, "PACK_PLATFORM_ANDROID");
            addPlatform(ProjectPackPlatform.WebGL, "PACK_PLATFORM_WEBGL");
            ProjectPackPlatform host = OperatingSystem.IsWindows() ? ProjectPackPlatform.Win32 : ProjectPackPlatform.MacOS;
            addPlatform(host, "PACK_KIND_STANDALONE", ProjectPackKind.Standalone);
            if (projectConfig?.IncludeServer == true && projectPath is not null)
                addPlatform(host, "PACK_KIND_SERVER", ProjectPackKind.Server);
        }
        PlatformList.SelectedIndex = PlatformList.ItemCount > 0 ? 0 : -1;
        updatePlatformOptions();
        Opened += async (_, _) =>
        {
            if (opened)
                return;
            opened = true;
            Screen? screen = Screens.ScreenFromWindow(this) ?? Screens.Primary;
            if (screen is not null)
            {
                MaxWidth = Math.Max(1, screen.WorkingArea.Width / screen.Scaling - 40);
                MaxHeight = Math.Max(1, screen.WorkingArea.Height / screen.Scaling - 80);
                MinWidth = Math.Min(MinWidth, MaxWidth);
                MinHeight = Math.Min(MinHeight, MaxHeight);
                Width = Math.Min(Width, MaxWidth);
                Height = Math.Min(Height, MaxHeight);
            }
            if (PlatformList.SelectedItem is ListBoxItem selectedItem)
                selectedItem.Focus();
            else
                PlatformList.Focus();
            await Task.WhenAll(validateVersionAsync(true), validateAppNameAsync(), refreshCompilerAsync(),
                detectXcodeAsync(), detectWslAsync());
        };
    }

    private ProjectPackPlatform? selectedPlatform =>
        PlatformList.SelectedItem is ListBoxItem { Tag: ValueTuple<ProjectPackPlatform, ProjectPackKind> target }
            ? target.Item1 : null;

    private ProjectPackKind selectedKind =>
        PlatformList.SelectedItem is ListBoxItem { Tag: ValueTuple<ProjectPackPlatform, ProjectPackKind> target }
            ? target.Item2 : ProjectPackKind.Game;

    private bool convertsToStandalone => selectedKind == ProjectPackKind.Standalone;

    private bool packsServer => selectedKind == ProjectPackKind.Server;

    private bool exportsXcodeProject => selectedKind == ProjectPackKind.XcodeProject;

    private ServerPackSettings serverPackage => new(ServerProjectBox.Text?.Trim() ?? string.Empty,
        ServerKeyBox.Text ?? string.Empty, ServerPasswordBox.Text ?? string.Empty,
        parsePort(ServerGamePortBox.Text), parsePort(ServerManagementPortBox.Text));

    private static int parsePort(string? text) =>
        int.TryParse(text, NumberStyles.None, CultureInfo.InvariantCulture, out int port) ? port : 0;

    private bool supportsEncryptionAndArchives => exportsXcodeProject
        || selectedKind == ProjectPackKind.Game && selectedPlatform != ProjectPackPlatform.WebGL;

    private bool usesManualIosSigning => IosPanel.IsVisible && IosSignOption.IsChecked == true
        && IosSigningOption.IsChecked == true;

    private bool signsAndroidApk => selectedPlatform == ProjectPackPlatform.Android && AndroidSigningOption.IsChecked == true;

    private bool usesPersonalAndroidSigning => signsAndroidApk && TemporaryAndroidSigningOption.IsChecked != true;

    private bool requiresXcode => OperatingSystem.IsMacOS() && !isStandalone && !packsServer && !exportsXcodeProject
        && selectedPlatform is ProjectPackPlatform.MacOS or ProjectPackPlatform.IOS;

    private async Task detectXcodeAsync()
    {
        if (!OperatingSystem.IsMacOS() || isStandalone || closed)
            return;
        try
        {
            bool installed = await XcodeToolchainService.IsInstalledAsync(lifetimeCancellation.Token);
            if (closed)
                return;
            xcodeInstalled = installed;
            updateConfirmState();
        }
        catch (OperationCanceledException) when (closed)
        {
        }
    }

    private async Task refreshCompilerAsync()
    {
        if (!OperatingSystem.IsWindows() || isStandalone || closed || CompilerSelection.IsBusy)
            return;
        try
        {
            string? configuredCompiler = projectConfig?.CompilerPath;
            await CompilerSelection.RefreshAsync(projectPath,
                CompilerSelection.HasSelection ? CompilerSelection.SelectedCompilerPath : configuredCompiler,
                lifetimeCancellation.Token);
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException
            or JsonException or ArgumentException)
        {
            if (!closed)
                CompilerSelection.SetUnavailable(exception.Message);
        }
    }

    private async Task detectWslAsync()
    {
        if (!OperatingSystem.IsWindows() || isStandalone || closed)
            return;
        try
        {
            wslDistribution = await ProjectPackService.DetectWslDistributionAsync(lifetimeCancellation.Token);
            if (!closed && wslDistribution is not null)
                addPlatform(ProjectPackPlatform.Linux, "PACK_PLATFORM_LINUX", index: 1);
        }
        catch (OperationCanceledException) when (closed)
        {
        }
    }

    private void addPlatform(ProjectPackPlatform platform, string localeKey, ProjectPackKind kind = ProjectPackKind.Game,
        int? index = null)
    {
        PlatformList.Items.Insert(index ?? PlatformList.Items.Count, new ListBoxItem
        {
            Content = LocaleService.Get(localeKey),
            Tag = (platform, kind),
        });
    }

    private static bool hasDevEcoStudio()
    {
        string? configuredPath = Environment.GetEnvironmentVariable(
            DevEcoStudioEnvironment);
        if (!string.IsNullOrWhiteSpace(configuredPath))
        {
            string userProfile = Environment.GetFolderPath(
                Environment.SpecialFolder.UserProfile);
            string expandedPath = configuredPath == "~"
                ? userProfile
                : configuredPath.StartsWith("~/", StringComparison.Ordinal)
                    ? Path.Combine(userProfile, configuredPath[2..])
                    : configuredPath;
            if (Directory.Exists(expandedPath))
                return true;
        }

        string userApplicationsPath = Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.UserProfile),
            "Applications",
            "DevEco-Studio.app");
        return Directory.Exists(DevEcoStudioPath)
            || Directory.Exists(userApplicationsPath);
    }

    private async Task<bool> validateVersionAsync(bool immediate = false)
    {
        if (closed)
            return false;
        int generation = ++validationGeneration;
        validationCancellation?.Cancel();
        using CancellationTokenSource cancellation = new();
        validationCancellation = cancellation;
        versionValid = false;
        VersionErrorText.IsVisible = false;
        updateConfirmState();
        try
        {
            if (!immediate)
                await Task.Delay(200, cancellation.Token);
            ProjectPackageMetadataResult result = await ProjectPackageMetadataService.ExecuteAsync(
                "release-version", null, VersionBox.Text ?? string.Empty,
                !isStandalone && !packsServer && DevOption.IsChecked == true, cancellation.Token);
            if (closed || generation != validationGeneration)
                return false;
            if (result.ExitCode != 0)
            {
                showVersionError(result.Error.Length != 0 ? result.Error : result.Output);
                return false;
            }
            using JsonDocument document = JsonDocument.Parse(result.Output);
            if (document.RootElement.ValueKind != JsonValueKind.Object
                || !document.RootElement.TryGetProperty("fullVersion", out JsonElement fullVersion)
                || fullVersion.ValueKind != JsonValueKind.String)
            {
                showVersionError(LocaleService.Get("PACK_VERSION_RESPONSE_INVALID"));
                return false;
            }
            versionValid = true;
            return true;
        }
        catch (OperationCanceledException)
        {
            return false;
        }
        catch (JsonException exception)
        {
            if (!closed && generation == validationGeneration)
                showVersionError(exception.Message);
            return false;
        }
        finally
        {
            if (ReferenceEquals(validationCancellation, cancellation))
                validationCancellation = null;
            if (!closed && generation == validationGeneration)
                updateConfirmState();
        }
    }

    private async Task<bool> validateAppNameAsync()
    {
        if (closed)
            return false;
        int generation = ++appNameGeneration;
        appNameCancellation?.Cancel();
        using CancellationTokenSource cancellation = new();
        appNameCancellation = cancellation;
        appNameValid = false;
        updateConfirmState();
        try
        {
            ProjectPackageMetadataResult result = string.IsNullOrWhiteSpace(projectPath)
                ? new(-1, string.Empty, LocaleService.Get("PACK_NO_PROJECT"))
                : await ProjectPackageMetadataService.ReadAppNameAsync(projectPath, cancellation.Token);
            if (closed || generation != appNameGeneration)
                return false;
            appNameValid = result.ExitCode == 0;
            appNameError = appNameValid ? null
                : result.Error.Length != 0 ? result.Error : result.Output;
            return appNameValid;
        }
        catch (OperationCanceledException)
        {
            return false;
        }
        finally
        {
            if (ReferenceEquals(appNameCancellation, cancellation))
                appNameCancellation = null;
            if (!closed && generation == appNameGeneration)
                updateConfirmState();
        }
    }

    private void updateConfirmState()
    {
        if (requiresXcode && xcodeInstalled != true)
        {
            ConfirmButton.Content = LocaleService.Get(xcodeInstalled is null ? "XCODE_DETECTING" : "XCODE_GET");
            ConfirmButton.IsEnabled = !closed && !confirming && !openingXcode && xcodeInstalled == false;
            ToolTip.SetTip(ConfirmButtonHint,
                LocaleService.Get(xcodeInstalled is null ? "XCODE_DETECTING" : "XCODE_NOT_FOUND"));
            return;
        }
        ConfirmButton.Content = LocaleService.Get("CONFIRM");
        if (packsServer)
        {
            ServerPackSettings settings = serverPackage;
            string? error = settings.GetValidationError();
            ServerPackageError.Text = error is null ? string.Empty : LocaleService.Get(error);
            ServerPackageError.IsVisible = error is not null
                && !(error == "LUDORK_SERVER_KEY_REQUIRED" && settings.Key.Length == 0)
                && !(error == "PACK_SERVER_PASSWORD_INVALID" && settings.Password.Length == 0);
            ConfirmButton.IsEnabled = !closed && !confirming && versionValid && error is null;
            ToolTip.SetTip(ConfirmButtonHint, ServerPackageError.Text);
            return;
        }
        bool signingValid = exportsXcodeProject || selectedPlatform switch
        {
            ProjectPackPlatform.MacOS => MacOSSigningOption.IsChecked != true || macOSSigning.CanConfirm,
            ProjectPackPlatform.IOS => !usesManualIosSigning || iosSigning.CanConfirm,
            ProjectPackPlatform.HarmonyOS => HarmonySigningOption.IsChecked != true || harmonySigning.CanConfirm,
            ProjectPackPlatform.Android => !usesPersonalAndroidSigning || androidSigning.CanConfirm,
            _ => true,
        };
        ConfirmButton.IsEnabled = !closed && !confirming && !openingXcode
            && (convertsToStandalone || (appNameValid && versionValid))
            && selectedPlatform is not null && signingValid
            && (exportsXcodeProject || selectedPlatform is not ProjectPackPlatform currentPlatform || !probingDevicePlatforms.Contains(currentPlatform))
            && (!CompilerSelection.IsVisible || CompilerSelection.HasSelection && !CompilerSelection.IsBusy);
        ToolTip.SetTip(ConfirmButtonHint, convertsToStandalone || appNameValid ? null : appNameError);
    }

    private void showVersionError(string message)
    {
        VersionErrorText.Text = message;
        VersionErrorText.IsVisible = true;
    }

    private async void onConfirm(object? sender, RoutedEventArgs args)
    {
        if (!ConfirmButton.IsEnabled || selectedPlatform is not ProjectPackPlatform platform)
            return;
        if (requiresXcode && xcodeInstalled == false)
        {
            openingXcode = true;
            updateConfirmState();
            bool launched = await XcodeToolchainService.OpenAppStoreAsync(Launcher);
            if (closed)
                return;
            openingXcode = false;
            updateConfirmState();
            if (!launched)
                await AlertDialog.ShowAsync(this, LocaleService.Get("ERROR"), LocaleService.Get("XCODE_OPEN_FAILED"));
            return;
        }
        confirming = true;
        CancelButton.IsEnabled = false;
        OptionsPanel.IsEnabled = false;
        updateConfirmState();
        try
        {
            if (packsServer)
            {
                if (!await validateVersionAsync(true) || closed || serverPackage.GetValidationError() is not null)
                    return;
                confirming = false;
                Close(new ProjectPackOptions(platform, false, false, false, false, false)
                {
                    Kind = ProjectPackKind.Server,
                    Version = VersionBox.Text ?? string.Empty,
                    ServerPackage = serverPackage,
                });
                return;
            }
            if ((!convertsToStandalone && (!await validateAppNameAsync() || !await validateVersionAsync(true))) || closed)
                return;
            LudorkServerSettings serverSettings = LudorkServerSettings.Disabled;
            if (ServerOptions.IsVisible && !ServerOptions.TryGetSettings(out serverSettings))
                return;
            CancellationToken token = lifetimeCancellation.Token;
            AndroidSigningOptions? androidOptions = null;
            HarmonySigningOptions? harmonyOptions = null;
            MacOSSigningOptions? macOSOptions = null;
            IOSSigningOptions? iosOptions = null;
            if (platform == ProjectPackPlatform.HarmonyOS && HarmonySigningOption.IsChecked == true)
            {
                if (!await harmonySigning.TryPrepareAsync(token) || closed)
                    return;
                harmonyOptions = harmonySigning.Options;
            }
            if (usesPersonalAndroidSigning)
            {
                if (!await androidSigning.TryPrepareAsync(token) || closed)
                    return;
                androidOptions = androidSigning.Options;
            }
            if (MacOSPanel.IsVisible && MacOSSigningOption.IsChecked == true)
            {
                if (!await macOSSigning.TryPrepareAsync(token) || closed)
                    return;
                macOSOptions = macOSSigning.Options;
            }
            if (usesManualIosSigning)
            {
                if (!await iosSigning.TryPrepareAsync(token) || closed)
                    return;
                iosOptions = iosSigning.Options;
            }
            ProjectPackOptions options = new(
                platform,
                !convertsToStandalone && LuacOption.IsChecked == true,
                supportsEncryptionAndArchives && EncryptShadersOption.IsChecked == true,
                supportsEncryptionAndArchives && EncryptDataOption.IsChecked == true,
                supportsEncryptionAndArchives && EncryptSavesOption.IsChecked == true,
                supportsEncryptionAndArchives && UseLdPakOption.IsChecked == true)
            {
                Kind = selectedKind,
                Version = VersionBox.Text ?? string.Empty,
                Dev = !convertsToStandalone && !isStandalone && DevOption.IsChecked == true,
                EnableH5motaApi = H5motaApiOption.IsVisible && H5motaApiOption.IsChecked == true,
                EnableVirtualJoystick = VirtualJoystickOption.IsVisible && VirtualJoystickOption.IsChecked == true,
                EnablePerformanceMonitor = PerformanceMonitorOption.IsVisible && PerformanceMonitorOption.IsChecked == true,
                ExportToIPhone = IosPanel.IsVisible
                    && exportsToDevice(ProjectPackPlatform.IOS, ExportToIPhoneOption),
                SignIOS = !IosPanel.IsVisible || IosSignOption.IsChecked == true,
                WslDistribution = platform == ProjectPackPlatform.Linux ? wslDistribution : null,
                ExportToHarmonyDevice = platform == ProjectPackPlatform.HarmonyOS
                    && exportsToDevice(ProjectPackPlatform.HarmonyOS, ExportToHarmonyDeviceOption),
                ExportToAndroidDevice = platform == ProjectPackPlatform.Android
                    && exportsToDevice(ProjectPackPlatform.Android, ExportToAndroidDeviceOption),
                AndroidSigning = androidOptions,
                UseTemporaryAndroidSigning = signsAndroidApk && TemporaryAndroidSigningOption.IsChecked == true,
                HarmonySigning = harmonyOptions,
                MacOSSigning = macOSOptions,
                IOSSigning = iosOptions,
                Server = serverSettings,
            };
            if (CompilerSelection.IsVisible && (applyCompiler is null
                || !await applyCompiler(this, CompilerSelection.SelectedCompilerPath)))
                return;
            if (!convertsToStandalone)
                projectConfig?.SetPackaging(options.Version, options.Dev);
            if (projectConfig is not null && await projectConfig.FlushSaveAsync() is string configError)
            {
                showVersionError(configError);
                return;
            }
            confirming = false;
            Close(options);
        }
        catch (OperationCanceledException) when (closed)
        {
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException)
        {
            showVersionError(exception.Message);
        }
        finally
        {
            if (!closed)
            {
                confirming = false;
                CancelButton.IsEnabled = true;
                OptionsPanel.IsEnabled = true;
                updateConfirmState();
            }
        }
    }

    private void onToggleEncryptionOptions(object? sender, RoutedEventArgs args)
    {
        encryptionOptionsExpanded = !encryptionOptionsExpanded;
        EncryptionOptionsPanel.IsVisible = encryptionOptionsExpanded;
        if (EncryptionOptionsChevron.RenderTransform is RotateTransform rotate)
            rotate.Angle = encryptionOptionsExpanded ? 90 : 0;
    }

    private void toggleEncryptionOptions()
    {
        bool isChecked = encryptionOptionsState != true;
        LuacOption.IsChecked = isChecked;
        EncryptShadersOption.IsChecked = isChecked;
        EncryptDataOption.IsChecked = isChecked;
        if (EncryptSavesOption.IsEnabled)
            EncryptSavesOption.IsChecked = isChecked;
        updateEncryptionOptionsState();
    }

    private void updateEncryptionOptionsState()
    {
        bool useLuac = LuacOption.IsChecked == true;
        bool encryptShaders = EncryptShadersOption.IsChecked == true;
        bool encryptData = EncryptDataOption.IsChecked == true;
        bool encryptSaves = EncryptSavesOption.IsChecked == true;
        bool includeEncryptSaves = EncryptSavesOption.IsEnabled;
        bool allChecked = useLuac
            && encryptShaders
            && encryptData
            && (!includeEncryptSaves || encryptSaves);
        bool anyChecked = useLuac
            || encryptShaders
            || encryptData
            || (includeEncryptSaves && encryptSaves);
        if (allChecked)
            encryptionOptionsState = true;
        else if (anyChecked)
            encryptionOptionsState = null;
        else
            encryptionOptionsState = false;
        EncryptGameDataOption.IsChecked = encryptionOptionsState;
    }

    private void updatePlatformOptions()
    {
        ProjectPackPlatform? platform = selectedPlatform;
        ServerOptions.IsVisible = !isStandalone && !packsServer && !exportsXcodeProject;
        XcodeProjectHint.IsVisible = exportsXcodeProject;
        ServerPackagePanel.IsVisible = packsServer;
        DevOption.IsVisible = !isStandalone && !packsServer;
        CompilerSelection.IsVisible = !isStandalone && !packsServer && OperatingSystem.IsWindows()
            && platform == ProjectPackPlatform.Win32;
        ReleaseOptionsPanel.IsVisible = !convertsToStandalone;
        GameEncryptionPanel.IsVisible = supportsEncryptionAndArchives;
        UseLdPakOption.IsVisible = supportsEncryptionAndArchives;
        WebLuacOption.IsVisible = selectedKind == ProjectPackKind.Game && platform == ProjectPackPlatform.WebGL;
        H5motaApiOption.IsVisible = WebLuacOption.IsVisible;
        VirtualJoystickOption.IsVisible = ProjectPackOptions.SupportsVirtualJoystick(selectedKind, platform);
        PerformanceMonitorOption.IsVisible = ProjectPackOptions.IsMobileTarget(selectedKind, platform);
        macOSSigning.SupportsNotarization = !convertsToStandalone;
        MacOSSigningOption.Content = LocaleService.Get(convertsToStandalone
            ? "PACK_MACOS_SIGN_STANDALONE" : "PACK_MACOS_SIGN_APP");
        string? platformName = (PlatformList.SelectedItem as ListBoxItem)?.Content as string;
        PlatformTitle.Text = platform == ProjectPackPlatform.Linux && wslDistribution is not null
            ? $"{platformName} ({wslDistribution})" : platformName;
        MacOSPanel.IsVisible = !packsServer && !exportsXcodeProject && platform == ProjectPackPlatform.MacOS;
        IosPanel.IsVisible = !exportsXcodeProject && platform == ProjectPackPlatform.IOS;
        HarmonyPanel.IsVisible = platform == ProjectPackPlatform.HarmonyOS;
        AndroidPanel.IsVisible = platform == ProjectPackPlatform.Android;
        ExportToIPhoneOption.IsEnabled = canUseDeviceExport(ProjectPackPlatform.IOS);
        ExportToHarmonyDeviceOption.IsEnabled = canUseDeviceExport(ProjectPackPlatform.HarmonyOS);
        ExportToAndroidDeviceOption.IsEnabled = canUseDeviceExport(ProjectPackPlatform.Android);
        bool exportToIPhone = exportsToDevice(ProjectPackPlatform.IOS, ExportToIPhoneOption);
        if (exportToIPhone)
            IosSignOption.IsChecked = true;
        IosSignOption.IsEnabled = !exportToIPhone;
        IosSigningOption.IsEnabled = IosSignOption.IsChecked == true;
        bool exportToHarmony = exportsToDevice(ProjectPackPlatform.HarmonyOS, ExportToHarmonyDeviceOption);
        if (exportToHarmony)
            HarmonySigningOption.IsChecked = true;
        HarmonySigningOption.IsEnabled = !exportToHarmony;
        bool exportToAndroid = exportsToDevice(ProjectPackPlatform.Android, ExportToAndroidDeviceOption);
        if (exportToAndroid)
            AndroidSigningOption.IsChecked = true;
        AndroidSigningOption.IsEnabled = !exportToAndroid;
        MacOSSigningHost.IsVisible = MacOSPanel.IsVisible && MacOSSigningOption.IsChecked == true;
        IOSSigningHost.IsVisible = usesManualIosSigning;
        HarmonySigningHost.IsVisible = HarmonyPanel.IsVisible && HarmonySigningOption.IsChecked == true;
        AndroidSigningModePanel.IsVisible = signsAndroidApk;
        AndroidSigningHost.IsVisible = usesPersonalAndroidSigning;
        SigningSeparator.IsVisible = MacOSPanel.IsVisible || IosPanel.IsVisible
            || HarmonyPanel.IsVisible || AndroidPanel.IsVisible;
        updateConfirmState();
    }

    private async Task onDeviceExportOptionChangedAsync(ProjectPackPlatform platform, CheckBox option)
    {
        if (updatingDeviceExportOption || closed)
            return;
        if (option.IsChecked != true)
        {
            updatePlatformOptions();
            return;
        }
        if (unavailableDevicePlatforms.Contains(platform))
        {
            setDeviceExportChecked(option, false);
            updatePlatformOptions();
            return;
        }
        probingDevicePlatforms.Add(platform);
        updatePlatformOptions();
        try
        {
            bool connected = await ProjectPackService.DetectConnectedDeviceAsync(platform, lifetimeCancellation.Token);
            if (closed)
                return;
            if (!connected)
            {
                unavailableDevicePlatforms.Add(platform);
                setDeviceExportChecked(option, false);
            }
        }
        catch (OperationCanceledException) when (closed)
        {
            return;
        }
        finally
        {
            probingDevicePlatforms.Remove(platform);
            if (!closed)
                updatePlatformOptions();
        }
    }

    private void setDeviceExportChecked(CheckBox option, bool isChecked)
    {
        updatingDeviceExportOption = true;
        try
        {
            option.IsChecked = isChecked;
        }
        finally
        {
            updatingDeviceExportOption = false;
        }
    }

    private bool canUseDeviceExport(ProjectPackPlatform platform) =>
        !probingDevicePlatforms.Contains(platform) && !unavailableDevicePlatforms.Contains(platform);

    private bool exportsToDevice(ProjectPackPlatform platform, CheckBox option) =>
        option.IsChecked == true && canUseDeviceExport(platform);

    private void onCancel(object? sender, RoutedEventArgs args)
    {
        if (!confirming)
            Close((ProjectPackOptions?)null);
    }
}
