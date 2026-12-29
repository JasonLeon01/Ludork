using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;
using Ludork.Plugin.Abstractions;

namespace Ludork.Services;

public enum ProjectPackFailure
{
    None,
    ProjectInvalid,
    PluginPreparationFailed,
    ExportFailed,
    Cancelled,
    PlatformUnsupported,
    ToolMissing,
    LaunchFailed,
    ToolchainUnavailable,
    DeviceUnavailable,
    SigningUnavailable,
    MacOSSigningUnavailable,
    IOSProjectUnsupported,
    HarmonyToolchainUnavailable,
    HarmonyDeviceUnavailable,
    HarmonySigningUnavailable,
    HarmonyProjectUnsupported,
    AndroidToolchainUnavailable,
    AndroidDeviceUnavailable,
    AndroidSigningUnavailable,
    AndroidProjectUnsupported,
    WebToolchainUnavailable,
    WebProjectUnsupported,
    SaveEncryptionProjectUnsupported,
    ServerConfigurationInvalid,
    ServerProjectUnsupported,
    ServerCleanupFailed,
    PackFailed,
    LinuxToolchainUnavailable,
    LinuxProjectUnsupported,
    AndroidTemporarySigningFailed,
}

public enum ProjectPackPlatform
{
    Win32,
    MacOS,
    IOS,
    HarmonyOS,
    Android,
    WebGL,
    Linux,
}

public sealed record AndroidSigningOptions(
    string KeystorePath,
    string KeyAlias,
    string KeystorePassword,
    string KeyPassword)
{
    public override string ToString() =>
        nameof(AndroidSigningOptions) + " { Redacted }";
}

public sealed record MacOSNotarizationOptions(
    string AppleId,
    string TeamId,
    string AppSpecificPassword,
    string KeyPath,
    string KeyId,
    string KeyIssuer)
{
    public bool UsesApiKey => KeyPath.Length != 0;
    public override string ToString() =>
        nameof(MacOSNotarizationOptions) + " { Redacted }";
}

public sealed record MacOSSigningOptions(
    string SigningIdentity,
    string CertificatePath,
    string CertificatePassword,
    MacOSNotarizationOptions? Notarization)
{
    public override string ToString() =>
        nameof(MacOSSigningOptions) + " { Redacted }";
}

public sealed record IOSSigningOptions(
    string TeamId,
    string CertificatePath,
    string CertificatePassword,
    string ProvisioningProfilePath,
    string SigningIdentity)
{
    public override string ToString() =>
        nameof(IOSSigningOptions) + " { Redacted }";
}

public sealed record ProjectPackOptions(
    ProjectPackPlatform Platform,
    bool UseLuac,
    bool EncryptShaders,
    bool EncryptData,
    bool EncryptSaves,
    bool UseLdPak)
{
    public ProjectPackKind Kind { get; init; } = ProjectPackKind.Game;
    public string Version { get; init; } = "1.0.0";
    public bool Dev { get; init; }
    public bool EnableH5motaApi { get; init; }
    public bool EnableVirtualJoystick { get; init; }
    public bool EnablePerformanceMonitor { get; init; }
    public bool ExportToIPhone { get; init; }
    public bool SignIOS { get; init; } = true;
    public bool ExportToHarmonyDevice { get; init; }
    public bool ExportToAndroidDevice { get; init; }
    public string? WslDistribution { get; init; }
    public AndroidSigningOptions? AndroidSigning { get; init; }
    public bool UseTemporaryAndroidSigning { get; init; }
    public HarmonySigningOptions? HarmonySigning { get; init; }
    public MacOSSigningOptions? MacOSSigning { get; init; }
    public IOSSigningOptions? IOSSigning { get; init; }
    public LudorkServerSettings Server { get; init; } = LudorkServerSettings.Disabled;
    internal ServerPackSettings? ServerPackage { get; init; }

    internal static bool SupportsVirtualJoystick(ProjectPackKind kind, ProjectPackPlatform? platform) =>
        IsMobileTarget(kind, platform)
        || (kind == ProjectPackKind.Game && platform == ProjectPackPlatform.WebGL);

    internal static bool IsMobileTarget(ProjectPackKind kind, ProjectPackPlatform? platform) =>
        kind switch
        {
            ProjectPackKind.Game => platform is ProjectPackPlatform.IOS or ProjectPackPlatform.HarmonyOS
                or ProjectPackPlatform.Android,
            ProjectPackKind.XcodeProject => platform == ProjectPackPlatform.IOS,
            _ => false,
        };
}

public sealed record ProjectPackResult(
    bool Success,
    ProjectPackFailure Failure,
    string Detail)
{
    public static ProjectPackResult Completed() => new(true, ProjectPackFailure.None, string.Empty);
    public static ProjectPackResult Failed(ProjectPackFailure failure, string detail) => new(false, failure, detail);
}

public sealed class ProjectPackService
{
    private const string LinuxPackCommand = "linux-pack";
    private static readonly UTF8Encoding utf8 = new(false);
    private readonly string projectPath;
    private readonly ProjectOperationPipeline operationPipeline;
    private readonly ProjectExportService exportState;
    private readonly Func<Action<string>, CancellationToken, Task<ProjectExportResult>> exportProject;

    public ProjectPackService(
        string projectPath,
        ProjectExportService exportState,
        Func<Action<string>, CancellationToken, Task<ProjectExportResult>> exportProject,
        IEditorPluginRuntime? pluginRuntime = null)
    {
        if (!Path.IsPathFullyQualified(projectPath))
            throw new ArgumentException(nameof(projectPath));
        this.projectPath = Path.TrimEndingDirectorySeparator(Path.GetFullPath(projectPath));
        this.exportState = exportState;
        operationPipeline = new ProjectOperationPipeline(this.projectPath, pluginRuntime);
        this.exportProject = exportProject;
    }

    public event EventHandler<string>? OutputReceived;

    internal static bool IsPackToolAvailable(ProjectPackOptions options) =>
        options.Kind == ProjectPackKind.Server
            ? EditorRuntimePaths.FindToolchainExecutable() is not null
            : getPackCommand(options)?.FindTool() is not null;

    internal static async Task<string?> DetectWslDistributionAsync(CancellationToken cancellationToken)
    {
        try
        {
            ProcessStartInfo startInfo = ToolchainProcess.CreateStartInfo(ToolchainTool.Pack, [LinuxPackCommand, "--probe"]);
            ToolProcessResult result = await ToolProcessRunner.CaptureAsync(startInfo, cancellationToken).ConfigureAwait(false);
            if (result.ExitCode != 0)
                return null;
            using JsonDocument response = JsonDocument.Parse(result.StandardOutput);
            return response.RootElement.ValueKind == JsonValueKind.Object
                && response.RootElement.TryGetProperty("distribution", out JsonElement distribution)
                && distribution.ValueKind == JsonValueKind.String
                && distribution.GetString() is string name && !string.IsNullOrWhiteSpace(name) ? name : null;
        }
        catch (Exception exception) when (exception is Win32Exception or IOException or InvalidOperationException or JsonException)
        {
            return null;
        }
    }

    internal static async Task<bool> DetectConnectedDeviceAsync(
        ProjectPackPlatform platform,
        CancellationToken cancellationToken)
    {
        string? subcommand = platform switch
        {
            ProjectPackPlatform.IOS when OperatingSystem.IsMacOS() => "ios-pack",
            ProjectPackPlatform.HarmonyOS when OperatingSystem.IsMacOS() => "harmony-pack",
            ProjectPackPlatform.Android when OperatingSystem.IsWindows() || OperatingSystem.IsMacOS() => "android-pack",
            _ => null,
        };
        if (subcommand is null)
            return false;
        try
        {
            ProcessStartInfo startInfo = ToolchainProcess.CreateStartInfo(
                ToolchainTool.Pack, [subcommand, "--probe-device"]);
            ToolProcessResult result = await ToolProcessRunner.CaptureAsync(
                startInfo, cancellationToken, TimeSpan.FromSeconds(15)).ConfigureAwait(false);
            return result.ExitCode == 0;
        }
        catch (Exception exception) when (exception is Win32Exception or IOException
            or InvalidOperationException or TimeoutException)
        {
            return false;
        }
    }

    private static PackCommand? getPackCommand(ProjectPackOptions options)
    {
        bool windows = OperatingSystem.IsWindows();
        bool macOS = OperatingSystem.IsMacOS();
        bool desktop = windows && options.Platform == ProjectPackPlatform.Win32
            || macOS && options.Platform == ProjectPackPlatform.MacOS;
        if (options.Kind == ProjectPackKind.XcodeProject)
            return (windows || macOS) && options.Platform is ProjectPackPlatform.MacOS or ProjectPackPlatform.IOS
                ? new("xcode-project", XcodePlatform: options.Platform == ProjectPackPlatform.MacOS ? "macos" : "ios")
                : null;
        if (options.Kind == ProjectPackKind.Standalone)
            return desktop ? new("standalone-pack") : null;
        if (desktop)
            return new(windows ? "pack_project.bat" : "pack_project.sh", IsScript: true);
        return options.Platform switch
        {
            ProjectPackPlatform.IOS when macOS => new("ios-pack"),
            ProjectPackPlatform.HarmonyOS when macOS => new("harmony-pack"),
            ProjectPackPlatform.Android when windows || macOS => new("android-pack"),
            ProjectPackPlatform.Linux when windows => new(LinuxPackCommand),
            ProjectPackPlatform.WebGL when windows || macOS => new("web-pack"),
            _ => null,
        };
    }

    public async Task<ProjectPackResult> PackAsync(
        ProjectPackOptions options,
        CancellationToken cancellationToken = default)
    {
        if (options.EnableH5motaApi && (options.Kind != ProjectPackKind.Game || options.Platform != ProjectPackPlatform.WebGL))
            return ProjectPackResult.Failed(ProjectPackFailure.ProjectInvalid,
                "The h5mota API requires a WebGL game package.");
        if (options.EnablePerformanceMonitor && !ProjectPackOptions.IsMobileTarget(options.Kind, options.Platform))
            return ProjectPackResult.Failed(ProjectPackFailure.ProjectInvalid,
                "Performance monitoring requires an Android, iOS or HarmonyOS game package or an iOS Xcode project.");
        if (options.Kind == ProjectPackKind.XcodeProject
            && (options.Server.Enabled || options.ServerPackage is not null
                || options.MacOSSigning is not null || options.IOSSigning is not null
                || options.AndroidSigning is not null || options.HarmonySigning is not null
                || options.UseTemporaryAndroidSigning || options.ExportToIPhone
                || options.ExportToHarmonyDevice || options.ExportToAndroidDevice))
            return ProjectPackResult.Failed(ProjectPackFailure.ProjectInvalid,
                "Xcode project export does not accept server, signing or device options.");
        if (options.Kind == ProjectPackKind.Server)
        {
            ProjectPackResult? failure = inspectProject(Path.Combine(projectPath, "Main.proj"),
                out bool standalone, out bool includeServer);
            if (failure is not null)
                return failure;
            if (standalone || !includeServer || options.ServerPackage is null)
                return ProjectPackResult.Failed(ProjectPackFailure.ServerProjectUnsupported, string.Empty);
            return await ServerPackService.PackAsync(projectPath, options.ServerPackage, options.Version,
                writeOutput, cancellationToken);
        }
        ProjectPackResult result;
        string? cleanupError;
        string? signingCleanupError;
        TemporaryAndroidSigning? temporarySigning = options.Platform == ProjectPackPlatform.Android
            && options.UseTemporaryAndroidSigning ? new() : null;
        try
        {
            result = await packAsync(options, temporarySigning, cancellationToken);
        }
        finally
        {
            signingCleanupError = temporarySigning?.Cleanup();
            if (signingCleanupError is not null)
                writeOutput(signingCleanupError);
            cleanupError = options.Server.Enabled
                ? await cleanupServerConfigurationAsync(options)
                : null;
        }
        if (signingCleanupError is not null)
            return ProjectPackResult.Failed(ProjectPackFailure.AndroidTemporarySigningFailed, signingCleanupError);
        return cleanupError is null
            ? result
            : ProjectPackResult.Failed(ProjectPackFailure.ServerCleanupFailed, cleanupError);
    }

    private async Task<ProjectPackResult> packAsync(
        ProjectPackOptions options,
        TemporaryAndroidSigning? temporarySigning,
        CancellationToken cancellationToken)
    {
        string projectFilePath = Path.Combine(projectPath, "Main.proj");
        if (!Directory.Exists(projectPath))
            return ProjectPackResult.Failed(ProjectPackFailure.ProjectInvalid, projectPath);
        if (!File.Exists(projectFilePath))
            return ProjectPackResult.Failed(ProjectPackFailure.ProjectInvalid, projectFilePath);

        ProjectPackResult? optionsFailure = validateOptions(options, projectFilePath);
        if (optionsFailure is not null)
            return optionsFailure;

        bool standalone = options.Kind == ProjectPackKind.Standalone;
        if (!standalone)
        {
            ProjectPackResult? metadataFailure = await validatePackageMetadataAsync(options, cancellationToken);
            if (metadataFailure is not null)
                return metadataFailure;
        }

        PackCommand? command = getPackCommand(options);
        if (command is null)
            return ProjectPackResult.Failed(ProjectPackFailure.PlatformUnsupported, options.Platform.ToString());

        string? tool = command.FindTool();
        if (tool is null)
            return ProjectPackResult.Failed(ProjectPackFailure.ToolMissing,
                command.IsScript ? command.Name : EditorRuntimePaths.ToolchainExecutableName);

        if (temporarySigning is not null)
        {
            try
            {
                options = options with { AndroidSigning = await temporarySigning.GenerateAsync(cancellationToken) };
            }
            catch (OperationCanceledException) when (cancellationToken.IsCancellationRequested)
            {
                return ProjectPackResult.Failed(ProjectPackFailure.Cancelled, string.Empty);
            }
            catch (Exception exception) when (exception is IOException or UnauthorizedAccessException
                or Win32Exception or InvalidOperationException or TimeoutException or CryptographicException)
            {
                return ProjectPackResult.Failed(ProjectPackFailure.AndroidTemporarySigningFailed,
                    string.Format(LocaleService.Get("PACK_ANDROID_TEMPORARY_SIGNING_GENERATION_FAILED"), exception.Message));
            }
        }
        bool exportToIPhone = options.Platform == ProjectPackPlatform.IOS
            && options.SignIOS
            && options.ExportToIPhone;
        bool exportToDevice = (options.Platform == ProjectPackPlatform.HarmonyOS && options.ExportToHarmonyDevice)
            || (options.Platform == ProjectPackPlatform.Android && options.ExportToAndroidDevice);
        PackSigning signing = createSigning(options);
        bool requiresPreflight = standalone || options.Kind == ProjectPackKind.XcodeProject
            || options.Platform == ProjectPackPlatform.IOS
            || options.Platform == ProjectPackPlatform.HarmonyOS
            || options.Platform == ProjectPackPlatform.Android
            || options.Platform == ProjectPackPlatform.WebGL
            || options.Platform == ProjectPackPlatform.Linux
            || (options.Platform == ProjectPackPlatform.MacOS && signing.MacOS is not null);
        ProjectPackaging packaging = new(
            projectPath,
            options.UseLuac,
            options.UseLdPak);
        Task<PackExecutionResult> executeAsync(string? mode = null) => executeCommandAsync(
            command, tool,
            mode,
            exportToIPhone,
            exportToDevice,
            signing,
            packaging,
            options,
            cancellationToken);
        if (requiresPreflight && !standalone)
        {
            if (options.Platform == ProjectPackPlatform.Linux)
            {
                ProjectPackResult? prepareFailure = executionFailure(await executeAsync("--prepare"), options);
                if (prepareFailure is not null)
                    return prepareFailure;
            }
            PackExecutionResult preflight = await executeAsync("--check");
            ProjectPackResult? preflightFailure = executionFailure(preflight, options);
            if (preflightFailure is not null)
                return preflightFailure;
        }

        try
        {
            ProjectExportResult exported = await exportProject(writeOutput, cancellationToken);
            if (!exported.Success)
                return ProjectPackResult.Failed(exported.Cancelled ? ProjectPackFailure.Cancelled : ProjectPackFailure.ExportFailed, exported.Detail);
            if (!standalone)
            {
                PluginResult preparation = await operationPipeline.ExecuteAsync(
                    ProjectOperationKind.Pack,
                    writeOutput,
                    cancellationToken,
                    packaging);
                if (!preparation.Success)
                {
                    return ProjectPackResult.Failed(
                        ProjectPackFailure.PluginPreparationFailed,
                        preparation.Error);
                }
                if (!await exportState.CheckAsync(cancellationToken, options.Kind == ProjectPackKind.XcodeProject))
                    return ProjectPackResult.Failed(ProjectPackFailure.ExportFailed, exportState.Detail);
            }
        }
        catch (OperationCanceledException)
        {
            return ProjectPackResult.Failed(
                ProjectPackFailure.Cancelled,
                string.Empty);
        }
        if (cancellationToken.IsCancellationRequested)
            return ProjectPackResult.Failed(ProjectPackFailure.Cancelled, string.Empty);

        if (requiresPreflight)
        {
            PackExecutionResult buildPreflight = await executeAsync("--check");
            ProjectPackResult? buildPreflightFailure = executionFailure(buildPreflight, options);
            if (buildPreflightFailure is not null)
                return buildPreflightFailure;
        }

        PackExecutionResult execution = await executeAsync();
        return executionFailure(execution, options)
            ?? ProjectPackResult.Completed();
    }

    private static ProjectPackResult? validateOptions(
        ProjectPackOptions options,
        string projectFilePath)
    {
        ProjectPackResult? signingFailure = validateSigning(options, Path.GetDirectoryName(projectFilePath));
        if (signingFailure is not null)
            return signingFailure;

        ProjectPackResult? projectFailure = inspectProject(
            projectFilePath,
            out bool isStandalone, out _);
        if (projectFailure is not null)
            return projectFailure;
        string? serverError = options.Server.GetValidationError();
        if (serverError is not null)
            return ProjectPackResult.Failed(ProjectPackFailure.ServerConfigurationInvalid, LocaleService.Get(serverError));
        if (options.EnableVirtualJoystick && !ProjectPackOptions.SupportsVirtualJoystick(options.Kind, options.Platform))
            return ProjectPackResult.Failed(ProjectPackFailure.ProjectInvalid,
                "The virtual joystick requires an Android, iOS, HarmonyOS or WebGL target.");
        if (options.Kind == ProjectPackKind.XcodeProject && isStandalone)
            return ProjectPackResult.Failed(ProjectPackFailure.ProjectInvalid, "Xcode project export requires a C++ Source project.");
        if (options.Platform == ProjectPackPlatform.WebGL &&
            (options.EncryptShaders || options.EncryptData || options.EncryptSaves || options.UseLdPak))
        {
            return ProjectPackResult.Failed(ProjectPackFailure.ProjectInvalid,
                "WebGL packages use loose resources and plain saves.");
        }
        if (options.Kind == ProjectPackKind.Standalone)
        {
            if (isStandalone)
                return ProjectPackResult.Failed(ProjectPackFailure.ProjectInvalid, projectFilePath);
            if (getPackCommand(options) is null)
                return ProjectPackResult.Failed(ProjectPackFailure.PlatformUnsupported, options.Platform.ToString());
            if (options.UseLuac || options.EncryptShaders || options.EncryptData
                || options.EncryptSaves || options.UseLdPak || options.Dev
                || options.ExportToIPhone || options.ExportToHarmonyDevice || options.ExportToAndroidDevice)
                return ProjectPackResult.Failed(ProjectPackFailure.ProjectInvalid, "Standalone conversion does not support game package options.");
        }
        if (options.Platform == ProjectPackPlatform.Linux)
        {
            if (isStandalone)
                return ProjectPackResult.Failed(ProjectPackFailure.LinuxProjectUnsupported, projectFilePath);
            if (string.IsNullOrWhiteSpace(options.WslDistribution))
                return ProjectPackResult.Failed(ProjectPackFailure.LinuxToolchainUnavailable, string.Empty);
        }
        if (!isStandalone)
            return null;
        if (options.Platform == ProjectPackPlatform.WebGL)
            return ProjectPackResult.Failed(ProjectPackFailure.WebProjectUnsupported, projectFilePath);
        if (options.Server.Enabled)
            return ProjectPackResult.Failed(ProjectPackFailure.ServerProjectUnsupported, string.Empty);
        if (options.EncryptSaves)
        {
            return ProjectPackResult.Failed(
                ProjectPackFailure.SaveEncryptionProjectUnsupported,
                projectFilePath);
        }
        if (options.Platform == ProjectPackPlatform.IOS)
        {
            return ProjectPackResult.Failed(
                ProjectPackFailure.IOSProjectUnsupported,
                projectFilePath);
        }
        if (options.Platform == ProjectPackPlatform.HarmonyOS)
        {
            return ProjectPackResult.Failed(
                ProjectPackFailure.HarmonyProjectUnsupported,
                projectFilePath);
        }
        if (options.Platform == ProjectPackPlatform.Android)
        {
            return ProjectPackResult.Failed(
                ProjectPackFailure.AndroidProjectUnsupported,
                projectFilePath);
        }
        return null;
    }

    private static ProjectPackResult? validateSigning(ProjectPackOptions options, string? projectPath)
    {
        if (options.Platform == ProjectPackPlatform.HarmonyOS)
        {
            HarmonySigningOptions? harmony = options.HarmonySigning;
            if ((options.ExportToHarmonyDevice && harmony is null)
                || (harmony is not null
                    && (!SigningInput.IsReadableFile(harmony.KeystorePath)
                        || !SigningInput.IsReadableFile(harmony.CertificatePath)
                        || !SigningInput.IsReadableFile(harmony.ProfilePath)
                        || !HarmonySigningInput.IsOutsideProject(harmony.KeystorePath, projectPath)
                        || !HarmonySigningInput.IsOutsideProject(harmony.CertificatePath, projectPath)
                        || !HarmonySigningInput.IsOutsideProject(harmony.ProfilePath, projectPath)
                        || string.IsNullOrWhiteSpace(harmony.KeyAlias)
                        || SigningInput.HasInvalidCharacters(harmony.KeyAlias)
                        || !SigningInput.IsNonEmptySingleLine(harmony.KeystorePassword)
                        || !SigningInput.IsNonEmptySingleLine(harmony.KeyPassword))))
            {
                return ProjectPackResult.Failed(
                    ProjectPackFailure.HarmonySigningUnavailable, string.Empty);
            }
            return null;
        }
        if (options.Platform == ProjectPackPlatform.Android)
        {
            if ((options.ExportToAndroidDevice && !options.UseTemporaryAndroidSigning && options.AndroidSigning is null)
                || (!options.UseTemporaryAndroidSigning && options.AndroidSigning is { } android
                    && (!SigningInput.IsReadableFile(android.KeystorePath)
                        || string.IsNullOrWhiteSpace(android.KeyAlias)
                        || SigningInput.HasInvalidCharacters(android.KeyAlias)
                        || !SigningInput.IsNonEmptySingleLine(android.KeystorePassword)
                        || !SigningInput.IsNonEmptySingleLine(android.KeyPassword))))
            {
                return ProjectPackResult.Failed(
                    ProjectPackFailure.AndroidSigningUnavailable,
                    string.Empty);
            }
            return null;
        }
        if (options.Platform == ProjectPackPlatform.MacOS)
        {
            MacOSSigningOptions? signing = options.MacOSSigning;
            if (options.Kind == ProjectPackKind.Standalone && signing is not null)
                signing = signing with { Notarization = null };
            return validateMacOSSigning(signing);
        }
        if (options.Platform == ProjectPackPlatform.IOS)
            return validateIOSSigning(options.IOSSigning);
        return null;
    }

    private static ProjectPackResult? validateMacOSSigning(MacOSSigningOptions? signing)
    {
        if (signing is null)
            return null;
        if (SigningInput.HasInvalidCharacters(signing.SigningIdentity)
            || !SigningInput.IsOptionalReadableFile(signing.CertificatePath)
            || (signing.CertificatePath.Length != 0
                && !SigningInput.IsNonEmptySingleLine(signing.CertificatePassword)))
        {
            return ProjectPackResult.Failed(
                ProjectPackFailure.MacOSSigningUnavailable,
                string.Empty);
        }
        if (signing.Notarization is not { } notarization)
            return null;
        if (signing.SigningIdentity.Length == 0 && signing.CertificatePath.Length == 0)
        {
            return ProjectPackResult.Failed(
                ProjectPackFailure.MacOSSigningUnavailable,
                string.Empty);
        }
        bool validCredentials = notarization.UsesApiKey
            ? SigningInput.IsReadableFile(notarization.KeyPath)
                && SigningInput.IsNonEmptySingleLine(notarization.KeyId)
                && SigningInput.IsNonEmptySingleLine(notarization.KeyIssuer)
            : SigningInput.IsNonEmptySingleLine(notarization.AppleId)
                && AppleSigningInput.IsValidTeamId(notarization.TeamId)
                && SigningInput.IsNonEmptySingleLine(notarization.AppSpecificPassword);
        if (!validCredentials)
        {
            return ProjectPackResult.Failed(
                ProjectPackFailure.MacOSSigningUnavailable,
                string.Empty);
        }
        return null;
    }

    private static ProjectPackResult? validateIOSSigning(IOSSigningOptions? signing)
    {
        if (signing is null)
            return null;
        bool hasCertificate = signing.CertificatePath.Length != 0;
        bool hasProfile = signing.ProvisioningProfilePath.Length != 0;
        if (hasCertificate != hasProfile
            || SigningInput.HasInvalidCharacters(signing.SigningIdentity)
            || (signing.TeamId.Length != 0 && !AppleSigningInput.IsValidTeamId(signing.TeamId)))
        {
            return ProjectPackResult.Failed(
                ProjectPackFailure.SigningUnavailable,
                string.Empty);
        }
        if (hasCertificate
            && (!SigningInput.IsReadableFile(signing.CertificatePath)
                || !SigningInput.IsReadableFile(signing.ProvisioningProfilePath)
                || !SigningInput.IsNonEmptySingleLine(signing.CertificatePassword)))
        {
            return ProjectPackResult.Failed(
                ProjectPackFailure.SigningUnavailable,
                string.Empty);
        }
        return null;
    }

    private static PackSigning createSigning(ProjectPackOptions options)
    {
        AndroidSigningOptions? android = null;
        if (options.Platform == ProjectPackPlatform.Android
            && options.AndroidSigning is { } androidSigning)
        {
            android = androidSigning with
            {
                KeystorePath = Path.GetFullPath(androidSigning.KeystorePath),
            };
        }
        MacOSSigningOptions? macOS = null;
        if (options.Platform == ProjectPackPlatform.MacOS
            && options.MacOSSigning is { } macOSSigning)
        {
            macOS = macOSSigning with
            {
                CertificatePath = normalizeOptionalPath(macOSSigning.CertificatePath),
                Notarization = options.Kind == ProjectPackKind.Game && macOSSigning.Notarization is { } notarization
                    ? notarization with
                    {
                        KeyPath = normalizeOptionalPath(notarization.KeyPath),
                    }
                    : null,
            };
        }
        IOSSigningOptions? ios = null;
        if (options.Platform == ProjectPackPlatform.IOS
            && options.IOSSigning is { } iosSigning)
        {
            ios = iosSigning with
            {
                CertificatePath = normalizeOptionalPath(iosSigning.CertificatePath),
                ProvisioningProfilePath =
                    normalizeOptionalPath(iosSigning.ProvisioningProfilePath),
            };
        }
        HarmonySigningOptions? harmony = null;
        if (options.Platform == ProjectPackPlatform.HarmonyOS
            && options.HarmonySigning is { } harmonySigning)
        {
            harmony = harmonySigning with
            {
                KeystorePath = Path.GetFullPath(harmonySigning.KeystorePath),
                CertificatePath = Path.GetFullPath(harmonySigning.CertificatePath),
                ProfilePath = Path.GetFullPath(harmonySigning.ProfilePath),
            };
        }
        return new PackSigning(android, macOS, ios, harmony);
    }

    private static string normalizeOptionalPath(string path) =>
        path.Length == 0 ? string.Empty : Path.GetFullPath(path);

    private static ProjectPackResult? inspectProject(
        string projectFilePath,
        out bool isStandalone,
        out bool includeServer)
    {
        isStandalone = true;
        includeServer = false;
        try
        {
            using JsonDocument document = JsonDocument.Parse(
                File.ReadAllText(projectFilePath, Encoding.UTF8));
            if (document.RootElement.ValueKind != JsonValueKind.Object)
            {
                return ProjectPackResult.Failed(
                    ProjectPackFailure.ProjectInvalid,
                    projectFilePath);
            }
            isStandalone = !document.RootElement.TryGetProperty(
                "Cpp",
                out JsonElement cppElement)
            || cppElement.ValueKind != JsonValueKind.True;
            includeServer = document.RootElement.TryGetProperty("IncludeServer", out JsonElement server)
                && server.ValueKind == JsonValueKind.True;
            return null;
        }
        catch (IOException exception)
        {
            return ProjectPackResult.Failed(
                ProjectPackFailure.ProjectInvalid,
                projectFilePath + Environment.NewLine + exception.Message);
        }
        catch (UnauthorizedAccessException exception)
        {
            return ProjectPackResult.Failed(
                ProjectPackFailure.ProjectInvalid,
                projectFilePath + Environment.NewLine + exception.Message);
        }
        catch (JsonException exception)
        {
            return ProjectPackResult.Failed(
                ProjectPackFailure.ProjectInvalid,
                projectFilePath + Environment.NewLine + exception.Message);
        }
    }

    private async Task<PackExecutionResult> executeCommandAsync(
        PackCommand command,
        string tool,
        string? mode,
        bool exportToIPhone,
        bool exportToDevice,
        PackSigning signing,
        ProjectPackaging packaging,
        ProjectPackOptions options,
        CancellationToken cancellationToken)
    {
        ProcessStartInfo startInfo = createStartInfo(
            command, tool,
            mode,
            exportToIPhone,
            exportToDevice,
            signing,
            packaging,
            options);
        string optionText = options.Kind == ProjectPackKind.Standalone ? string.Empty : " --version " + options.Version
            + (options.Dev ? " --dev" : " --release")
            + (options.UseLuac ? " --compile-lua" : string.Empty)
            + (options.EnableH5motaApi ? " --enable-h5mota-api" : string.Empty)
            + (options.EnableVirtualJoystick ? " --enable-virtual-joystick" : string.Empty)
            + (options.EnablePerformanceMonitor ? " --enable-performance-monitor" : string.Empty)
            + (options.EncryptShaders ? " --encrypt-shaders" : string.Empty)
            + (options.EncryptData ? " --encrypt-data" : string.Empty)
            + (options.EncryptSaves ? " --encrypt-saves" : string.Empty)
            + (options.UseLdPak ? " --use-ldpak" : string.Empty)
            + (exportToIPhone ? " --export-to-iphone" : string.Empty)
            + (exportToDevice ? " --export-to-device" : string.Empty)
            + (signing.Android is not null || signing.Harmony is not null ? " --sign" : string.Empty);
        if (options.Platform == ProjectPackPlatform.Linux)
            optionText += $" --distribution \"{options.WslDistribution}\"";
        string invocation = command.IsScript ? tool : tool + " " + command.Name;
        if (command.XcodePlatform is not null)
            invocation += " --platform " + command.XcodePlatform;
        writeOutput($"> {invocation}{(mode is null ? string.Empty : " " + mode)}{optionText} \"{projectPath}\"");

        try
        {
            ToolProcessResult result = await ToolProcessRunner.StreamAsync(
                startInfo,
                async (writer, token) =>
                {
                    foreach (string secret in signing.Secrets())
                        await writer.WriteLineAsync(secret.AsMemory(), token).ConfigureAwait(false);
                },
                line => writeOutput(redactSensitiveValues(line, signing, options.Server)),
                line => writeOutput(redactSensitiveValues(line, signing, options.Server)),
                cancellationToken).ConfigureAwait(false);
            return PackExecutionResult.Exited(result.ExitCode);
        }
        catch (OperationCanceledException)
        {
            return PackExecutionResult.CancelledResult();
        }
        catch (Win32Exception exception)
        {
            return PackExecutionResult.LaunchFailed(
                redactSensitiveValues(exception.Message, signing, options.Server));
        }
        catch (InvalidOperationException exception)
        {
            return PackExecutionResult.LaunchFailed(
                redactSensitiveValues(exception.Message, signing, options.Server));
        }
        catch (IOException exception)
        {
            return PackExecutionResult.LaunchFailed(
                redactSensitiveValues(exception.Message, signing, options.Server));
        }
    }

    private async Task<string?> cleanupServerConfigurationAsync(ProjectPackOptions options)
    {
        string? tool = EditorRuntimePaths.FindToolchainExecutable();
        string detail = string.Empty;
        if (tool is not null)
        {
            try
            {
                ProcessStartInfo startInfo = ToolchainProcess.CreateStartInfo(
                    ToolchainTool.Pack, ["server-config", "cleanup", projectPath]);
                LudorkServerConfiguration.ApplyPackEnvironment(startInfo, LudorkServerSettings.Disabled);
                ToolProcessResult result = await ToolProcessRunner.CaptureAsync(startInfo, CancellationToken.None).ConfigureAwait(false);
                if (result.ExitCode == 0)
                    return null;
                string errorText = result.StandardError.Trim();
                detail = errorText.Length != 0 ? errorText : result.StandardOutput.Trim();
            }
            catch (Exception exception) when (exception is Win32Exception or IOException or InvalidOperationException)
            {
                detail = exception.Message;
            }
        }
        string message = LocaleService.Get("LUDORK_SERVER_CLEANUP_FAILED");
        if (detail.Length != 0)
            message += Environment.NewLine + redactSensitiveValues(detail, createSigning(options), options.Server);
        writeOutput(message);
        return message;
    }

    private static ProjectPackResult? executionFailure(
        PackExecutionResult execution,
        ProjectPackOptions options)
    {
        if (execution.Cancelled)
            return ProjectPackResult.Failed(ProjectPackFailure.Cancelled, string.Empty);
        if (execution.LaunchError.Length != 0)
            return ProjectPackResult.Failed(ProjectPackFailure.LaunchFailed, execution.LaunchError);
        if (execution.ExitCode == 0)
            return null;
        if (options.Kind == ProjectPackKind.XcodeProject)
            return ProjectPackResult.Failed(ProjectPackFailure.PackFailed, execution.ExitCode.ToString());
        ProjectPackPlatform platform = options.Platform;
        if (platform == ProjectPackPlatform.IOS)
        {
            ProjectPackFailure failure = execution.ExitCode switch
            {
                ProjectToolConstants.ToolchainExitCode => ProjectPackFailure.ToolchainUnavailable,
                ProjectToolConstants.DeviceExitCode => ProjectPackFailure.DeviceUnavailable,
                ProjectToolConstants.SigningExitCode => ProjectPackFailure.SigningUnavailable,
                ProjectToolConstants.ProjectExitCode => ProjectPackFailure.IOSProjectUnsupported,
                _ => ProjectPackFailure.PackFailed,
            };
            return ProjectPackResult.Failed(failure, execution.ExitCode.ToString());
        }
        if (platform == ProjectPackPlatform.HarmonyOS)
        {
            ProjectPackFailure failure = execution.ExitCode switch
            {
                ProjectToolConstants.ToolchainExitCode => ProjectPackFailure.HarmonyToolchainUnavailable,
                ProjectToolConstants.DeviceExitCode => ProjectPackFailure.HarmonyDeviceUnavailable,
                ProjectToolConstants.SigningExitCode => ProjectPackFailure.HarmonySigningUnavailable,
                ProjectToolConstants.ProjectExitCode => ProjectPackFailure.HarmonyProjectUnsupported,
                _ => ProjectPackFailure.PackFailed,
            };
            return ProjectPackResult.Failed(failure, execution.ExitCode.ToString());
        }
        if (platform == ProjectPackPlatform.Android)
        {
            ProjectPackFailure failure = execution.ExitCode switch
            {
                ProjectToolConstants.ToolchainExitCode => ProjectPackFailure.AndroidToolchainUnavailable,
                ProjectToolConstants.DeviceExitCode => ProjectPackFailure.AndroidDeviceUnavailable,
                ProjectToolConstants.SigningExitCode => ProjectPackFailure.AndroidSigningUnavailable,
                ProjectToolConstants.ProjectExitCode => ProjectPackFailure.AndroidProjectUnsupported,
                _ => ProjectPackFailure.PackFailed,
            };
            return ProjectPackResult.Failed(failure, execution.ExitCode.ToString());
        }
        if (platform == ProjectPackPlatform.MacOS)
        {
            ProjectPackFailure failure = execution.ExitCode switch
            {
                ProjectToolConstants.ToolchainExitCode => ProjectPackFailure.ToolchainUnavailable,
                ProjectToolConstants.SigningExitCode => ProjectPackFailure.MacOSSigningUnavailable,
                _ => ProjectPackFailure.PackFailed,
            };
            return ProjectPackResult.Failed(failure, execution.ExitCode.ToString());
        }
        if (platform == ProjectPackPlatform.WebGL)
        {
            ProjectPackFailure failure = execution.ExitCode switch
            {
                ProjectToolConstants.ToolchainExitCode => ProjectPackFailure.WebToolchainUnavailable,
                ProjectToolConstants.ProjectExitCode => ProjectPackFailure.WebProjectUnsupported,
                _ => ProjectPackFailure.PackFailed,
            };
            return ProjectPackResult.Failed(failure, execution.ExitCode.ToString());
        }
        if (platform == ProjectPackPlatform.Linux)
        {
            ProjectPackFailure failure = execution.ExitCode switch
            {
                ProjectToolConstants.ToolchainExitCode => ProjectPackFailure.LinuxToolchainUnavailable,
                ProjectToolConstants.ProjectExitCode => ProjectPackFailure.LinuxProjectUnsupported,
                _ => ProjectPackFailure.PackFailed,
            };
            return ProjectPackResult.Failed(failure, execution.ExitCode.ToString());
        }
        return ProjectPackResult.Failed(
            ProjectPackFailure.PackFailed,
            execution.ExitCode.ToString());
    }

    private async Task<ProjectPackResult?> validatePackageMetadataAsync(
        ProjectPackOptions options,
        CancellationToken cancellationToken)
    {
        ProjectPackageMetadataResult result;
        try
        {
            result = await ProjectPackageMetadataService.ExecuteAsync(
                "check", projectPath, options.Version, options.Dev, cancellationToken);
        }
        catch (OperationCanceledException)
        {
            return ProjectPackResult.Failed(ProjectPackFailure.Cancelled, string.Empty);
        }
        if (result.Output.Length != 0)
            writeOutput(result.Output);
        if (result.Error.Length != 0)
            writeOutput(result.Error);
        if (result.ExitCode == 0)
            return null;
        ProjectPackFailure failure = result.ExitCode switch
        {
            -1 => ProjectPackFailure.LaunchFailed,
            _ => ProjectPackFailure.ProjectInvalid,
        };
        return ProjectPackResult.Failed(failure,
            result.Error.Length != 0 ? result.Error : result.Output);
    }

    private ProcessStartInfo createStartInfo(
        PackCommand command,
        string tool,
        string? mode,
        bool exportToIPhone,
        bool exportToDevice,
        PackSigning signing,
        ProjectPackaging packaging,
        ProjectPackOptions options)
    {
        ProcessStartInfo startInfo = command.CreateStartInfo(tool, projectPath);
        startInfo.RedirectStandardInput = true;
        startInfo.StandardInputEncoding = utf8;
        startInfo.Environment[ProjectToolConstants.ProcessorCountEnvironment] =
            EditorValidationBatch.FileWorkers.ToString(CultureInfo.InvariantCulture);
        LudorkServerConfiguration.ApplyPackEnvironment(startInfo, options.Server);
        startInfo.Environment.Remove(ProjectToolConstants.CompileLuaDirectoriesEnvironment);
        startInfo.Environment.Remove(ProjectToolConstants.ExcludedFilesEnvironment);
        if (packaging.CompileLuaDirectories.Count != 0)
        {
            startInfo.Environment[ProjectToolConstants.CompileLuaDirectoriesEnvironment] =
                string.Join('\n', packaging.CompileLuaDirectories);
        }
        if (packaging.ExcludedFiles.Count != 0)
        {
            startInfo.Environment[ProjectToolConstants.ExcludedFilesEnvironment] =
                string.Join('\n', packaging.ExcludedFiles);
        }
        if (command.XcodePlatform is not null)
        {
            startInfo.ArgumentList.Add("--platform");
            startInfo.ArgumentList.Add(command.XcodePlatform);
        }
        if (options.Kind is ProjectPackKind.Game or ProjectPackKind.XcodeProject)
        {
            startInfo.ArgumentList.Add("--version");
            startInfo.ArgumentList.Add(options.Version);
            startInfo.ArgumentList.Add(options.Dev ? "--dev" : "--release");
        }
        if (mode is not null)
            startInfo.ArgumentList.Add(mode);
        if (options.Platform == ProjectPackPlatform.Linux && options.WslDistribution is { } distribution)
        {
            startInfo.ArgumentList.Add("--distribution");
            startInfo.ArgumentList.Add(distribution);
        }
        if (options.UseLuac)
            startInfo.ArgumentList.Add("--compile-lua");
        if (options.EnableH5motaApi)
            startInfo.ArgumentList.Add("--enable-h5mota-api");
        if (options.EnableVirtualJoystick)
            startInfo.ArgumentList.Add("--enable-virtual-joystick");
        if (options.EnablePerformanceMonitor)
            startInfo.ArgumentList.Add("--enable-performance-monitor");
        if (options.EncryptShaders)
            startInfo.ArgumentList.Add("--encrypt-shaders");
        if (options.EncryptData)
            startInfo.ArgumentList.Add("--encrypt-data");
        if (options.EncryptSaves)
            startInfo.ArgumentList.Add("--encrypt-saves");
        if (options.UseLdPak)
            startInfo.ArgumentList.Add("--use-ldpak");
        if (exportToIPhone)
            startInfo.ArgumentList.Add("--export-to-iphone");
        if (exportToDevice)
            startInfo.ArgumentList.Add("--export-to-device");
        if (signing.Android is { } androidSigning)
        {
            startInfo.ArgumentList.Add("--sign");
            startInfo.ArgumentList.Add("--keystore");
            startInfo.ArgumentList.Add(Path.GetFullPath(androidSigning.KeystorePath));
            startInfo.ArgumentList.Add("--key-alias=" + androidSigning.KeyAlias);
        }
        if (signing.Harmony is { } harmonySigning)
        {
            startInfo.ArgumentList.Add("--sign");
            startInfo.ArgumentList.Add("--keystore");
            startInfo.ArgumentList.Add(harmonySigning.KeystorePath);
            startInfo.ArgumentList.Add("--certificate");
            startInfo.ArgumentList.Add(harmonySigning.CertificatePath);
            startInfo.ArgumentList.Add("--profile");
            startInfo.ArgumentList.Add(harmonySigning.ProfilePath);
            startInfo.ArgumentList.Add("--key-alias");
            startInfo.ArgumentList.Add(harmonySigning.KeyAlias);
        }
        if (signing.MacOS is { } macOSSigning)
        {
            startInfo.ArgumentList.Add("--ignore-environment");
            if (macOSSigning.SigningIdentity.Length != 0)
            {
                startInfo.ArgumentList.Add("--signing-identity");
                startInfo.ArgumentList.Add(macOSSigning.SigningIdentity);
            }
            if (macOSSigning.CertificatePath.Length != 0)
            {
                startInfo.ArgumentList.Add("--certificate");
                startInfo.ArgumentList.Add(macOSSigning.CertificatePath);
            }
            if (macOSSigning.Notarization is { } notarization)
            {
                startInfo.ArgumentList.Add("--notarize");
                if (notarization.UsesApiKey)
                {
                    startInfo.ArgumentList.Add("--notary-key");
                    startInfo.ArgumentList.Add(notarization.KeyPath);
                    startInfo.ArgumentList.Add("--notary-key-id");
                    startInfo.ArgumentList.Add(notarization.KeyId);
                    startInfo.ArgumentList.Add("--notary-key-issuer");
                    startInfo.ArgumentList.Add(notarization.KeyIssuer);
                }
                else
                {
                    startInfo.ArgumentList.Add("--notary-apple-id");
                    startInfo.ArgumentList.Add(notarization.AppleId);
                    startInfo.ArgumentList.Add("--notary-team-id");
                    startInfo.ArgumentList.Add(notarization.TeamId);
                }
            }
        }
        if (options.Kind == ProjectPackKind.Game && options.Platform == ProjectPackPlatform.IOS && options.SignIOS)
            startInfo.ArgumentList.Add("--sign");
        if (signing.IOS is { } iosSigning)
        {
            startInfo.ArgumentList.Add("--ignore-environment");
            if (iosSigning.TeamId.Length != 0)
            {
                startInfo.ArgumentList.Add("--team-id");
                startInfo.ArgumentList.Add(iosSigning.TeamId);
            }
            if (iosSigning.CertificatePath.Length != 0)
            {
                startInfo.ArgumentList.Add("--certificate");
                startInfo.ArgumentList.Add(iosSigning.CertificatePath);
            }
            if (iosSigning.ProvisioningProfilePath.Length != 0)
            {
                startInfo.ArgumentList.Add("--provisioning-profile");
                startInfo.ArgumentList.Add(iosSigning.ProvisioningProfilePath);
            }
            if (iosSigning.SigningIdentity.Length != 0)
            {
                startInfo.ArgumentList.Add("--signing-identity");
                startInfo.ArgumentList.Add(iosSigning.SigningIdentity);
            }
        }
        startInfo.ArgumentList.Add(projectPath);
        return startInfo;
    }

    private static string redactSensitiveValues(string text, PackSigning signing, LudorkServerSettings server)
        => RedactSensitiveValues(text, signing.SensitiveValues().Append(server.Key));

    internal static string RedactSensitiveValues(string text, IEnumerable<string> values)
    {
        foreach (string value in values
            .Where(value => value.Length != 0)
            .Distinct(StringComparer.Ordinal)
            .OrderByDescending(value => value.Length))
        {
            text = text.Replace(value, "[REDACTED]", StringComparison.Ordinal);
        }
        return text;
    }

    private void writeOutput(string text)
    {
        OutputReceived?.Invoke(this, text + Environment.NewLine);
    }

    private sealed record PackCommand(string Name, bool IsScript = false, string? XcodePlatform = null)
    {
        public string? FindTool() => IsScript
            ? EditorRuntimePaths.FindBuildTool(Name)
            : EditorRuntimePaths.FindToolchainExecutable();

        public ProcessStartInfo CreateStartInfo(string tool, string workingDirectory)
        {
            if (!IsScript)
                return ToolchainProcess.CreateStartInfo(tool, ToolchainTool.Pack, [Name], workingDirectory);
            return OperatingSystem.IsWindows()
                ? ToolchainProcess.CreateStartInfo(Environment.GetEnvironmentVariable("COMSPEC") ?? "cmd.exe",
                    ["/d", "/s", "/c", "call", tool], workingDirectory)
                : ToolchainProcess.CreateStartInfo("/bin/bash", [tool], workingDirectory);
        }
    }

    private sealed record PackSigning(
        AndroidSigningOptions? Android,
        MacOSSigningOptions? MacOS,
        IOSSigningOptions? IOS,
        HarmonySigningOptions? Harmony)
    {
        public IEnumerable<string> Secrets()
        {
            if (Harmony is { } harmony)
            {
                yield return harmony.KeystorePassword;
                yield return harmony.KeyPassword;
            }
            if (Android is { } android)
            {
                yield return android.KeystorePassword;
                yield return android.KeyPassword;
            }
            if (MacOS is { } macOS)
            {
                if (macOS.CertificatePath.Length != 0)
                    yield return macOS.CertificatePassword;
                if (macOS.Notarization is { } notarization && !notarization.UsesApiKey)
                    yield return notarization.AppSpecificPassword;
            }
            if (IOS is { } ios && ios.CertificatePath.Length != 0)
                yield return ios.CertificatePassword;
        }

        public IEnumerable<string> SensitiveValues()
        {
            if (Harmony is { } harmony)
            {
                yield return harmony.KeystorePath;
                yield return harmony.CertificatePath;
                yield return harmony.ProfilePath;
                yield return harmony.KeyAlias;
                yield return harmony.KeystorePassword;
                yield return harmony.KeyPassword;
            }
            if (Android is { } android)
            {
                yield return android.KeystorePath;
                yield return android.KeyAlias;
                yield return android.KeystorePassword;
                yield return android.KeyPassword;
            }
            if (MacOS is { } macOS)
            {
                yield return macOS.CertificatePath;
                yield return macOS.CertificatePassword;
                if (macOS.Notarization is { } notarization)
                {
                    yield return notarization.AppleId;
                    yield return notarization.AppSpecificPassword;
                    yield return notarization.KeyPath;
                    yield return notarization.KeyId;
                    yield return notarization.KeyIssuer;
                }
            }
            if (IOS is { } ios)
            {
                yield return ios.CertificatePath;
                yield return ios.CertificatePassword;
                yield return ios.ProvisioningProfilePath;
            }
        }
    }

    private sealed class ProjectPackaging : IProjectPackaging
    {
        private readonly string projectPath;
        private readonly StringComparison pathComparison;
        private readonly HashSet<string> compileLuaDirectories;
        private readonly HashSet<string> excludedFiles;

        public ProjectPackaging(
            string projectPath,
            bool useLuac,
            bool useLdPak)
        {
            this.projectPath = projectPath;
            UseLuac = useLuac;
            UseLdPak = useLdPak;
            StringComparer comparer = FileSystemPathIdentity.GetProjectComparer(projectPath);
            pathComparison = FileSystemPathIdentity.GetComparison(comparer);
            compileLuaDirectories = new HashSet<string>(comparer);
            excludedFiles = new HashSet<string>(comparer);
        }

        public bool UseLuac { get; }

        public bool UseLdPak { get; }

        public IReadOnlyList<string> CompileLuaDirectories =>
            compileLuaDirectories.Order(StringComparer.Ordinal).ToArray();

        public IReadOnlyList<string> ExcludedFiles =>
            excludedFiles.Order(StringComparer.Ordinal).ToArray();

        public void CompileLuaDirectory(string relativePath)
        {
            compileLuaDirectories.Add(normalizeRelativePath(relativePath));
        }

        public void ExcludeFile(string relativePath)
        {
            excludedFiles.Add(normalizeRelativePath(relativePath));
        }

        public void ExcludeDirectory(string relativePath)
        {
            excludedFiles.Add(normalizeRelativePath(relativePath));
        }

        private string normalizeRelativePath(string relativePath)
        {
            if (string.IsNullOrWhiteSpace(relativePath) ||
                relativePath.IndexOfAny(['\r', '\n']) >= 0 ||
                Path.IsPathFullyQualified(relativePath))
            {
                throw new ArgumentException(
                    "Package paths must be non-empty project-relative paths.",
                    nameof(relativePath));
            }

            string normalizedSeparators = relativePath
                .Replace('\\', Path.DirectorySeparatorChar)
                .Replace('/', Path.DirectorySeparatorChar);
            string fullPath = Path.GetFullPath(
                Path.Combine(projectPath, normalizedSeparators));
            if (!FileSystemPaths.TryGetRelativePath(projectPath, fullPath, out string normalized, pathComparison) || normalized == ".")
            {
                throw new ArgumentException(
                    "Package paths must remain inside the project.",
                    nameof(relativePath));
            }
            return normalized.Replace(Path.DirectorySeparatorChar, '/');
        }
    }

    private sealed record PackExecutionResult(
        int ExitCode,
        bool Cancelled,
        string LaunchError)
    {
        public static PackExecutionResult Exited(int exitCode) =>
            new(exitCode, false, string.Empty);

        public static PackExecutionResult CancelledResult() =>
            new(-1, true, string.Empty);

        public static PackExecutionResult LaunchFailed(string error) =>
            new(-1, false, error);
    }
}
