using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Platform.Storage;
using Ludork.Services;
using Ludork.ViewModels;
using Ludork.Views.Utils;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Net.Http;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Views;

public partial class NewProjectWindow : Window
{
    private readonly EditorSettings editorSettings;
    private bool standalone = true;
    private bool creating;
    private bool opened;
    private bool closed;
    private bool closingDownload;
    private bool? xcodeInstalled;
    private bool openingXcode;
    private readonly CancellationTokenSource lifetimeCancellation = new();
    private CancellationTokenSource? creationCancellation;

    public NewProjectWindow() : this(EditorLayoutService.Settings ?? new EditorSettings())
    {
    }

    public NewProjectWindow(EditorSettings settings)
    {
        editorSettings = settings;
        InitializeComponent();
        AddHandler(KeyDownEvent, onKeyDown, RoutingStrategies.Tunnel);
        Title = LocaleService.Get("NEW_PROJECT");
        EditorInputs.ApplyReadOnly(ProjectLocationBox);
        EditorInputs.ApplyEditable(ProjectNameBox);
        EditorInputs.ApplyEditable(AppNameBox);
        applyLocale();
        GameTemplateList.ItemsSource = GameTemplateOption.All;
        GameTemplateList.SelectedItem = GameTemplateOption.All.FirstOrDefault(option => option.Key == ProjectTemplateService.EmptyGameTemplate);

        ProjectLocationBox.Text = EditorPaths.ProjectsDirectory;
        ProjectNameBox.TextChanged += (_, _) => updateValidation();
        AppNameBox.TextChanged += (_, _) => updateValidation();
        GameTemplateList.SelectionChanged += (_, _) => updateValidation();
        IncludeServerCheckBox.IsCheckedChanged += (_, _) => updateValidation();
        FfmpegToggle.IsCheckedChanged += (_, _) => onFfmpegChanged();
        CompilerSelection.StateChanged += (_, _) => updateValidation();
        Opened += async (_, _) =>
        {
            if (opened)
                return;
            opened = true;
            ProjectNameBox.Focus();
            _ = detectNodeAsync();
            if (OperatingSystem.IsWindows())
                await CompilerSelection.RefreshAsync(selectDefault: true);
            else if (OperatingSystem.IsMacOS())
                await detectXcodeAsync();
        };
        Activated += async (_, _) =>
        {
            if (opened && !creating && !closingDownload && OperatingSystem.IsWindows() && !CompilerSelection.IsBusy)
                await CompilerSelection.RefreshAsync(preferredCompiler: CompilerSelection.SelectedCompilerPath,
                    selectDefault: !CompilerSelection.HasSelection);
        };
        Closed += (_, _) =>
        {
            closed = true;
            CompilerSelection.CancelPendingOperations();
            lifetimeCancellation.Cancel();
            lifetimeCancellation.Dispose();
        };
        selectTemplate(true);
    }

    public static Task<string?> ShowAsync(Window owner, EditorSettings settings)
    {
        return new NewProjectWindow(settings).ShowDialog<string?>(owner);
    }

    private void applyLocale()
    {
        HeaderSubtitle.Text = LocaleService.Get("NEW_PROJECT_SUBTITLE");
        GameTemplatesTitle.Text = LocaleService.Get("NEW_PROJECT_GAME_TEMPLATE");
        ChooseTemplateText.Text = LocaleService.Get("NEW_PROJECT_CHOOSE_TEMPLATE");
        StandaloneTitle.Text = LocaleService.Get("NEW_PROJECT_STANDALONE");
        StandaloneSummary.Text = LocaleService.Get("NEW_PROJECT_STANDALONE_SUMMARY");
        CppTitle.Text = LocaleService.Get("NEW_PROJECT_CPP");
        CppSummary.Text = LocaleService.Get("NEW_PROJECT_CPP_SUMMARY");
        FeaturesTitle.Text = LocaleService.Get("NEW_PROJECT_FEATURES");
        RequirementsTitle.Text = LocaleService.Get("NEW_PROJECT_REQUIREMENTS");
        ProjectSettingsTitle.Text = LocaleService.Get("NEW_PROJECT_SETTINGS");
        LocationLabel.Text = LocaleService.Get("NEW_PROJECT_LOCATION");
        NameLabel.Text = LocaleService.Get("NEW_PROJECT_NAME");
        AppNameLabel.Text = LocaleService.Get("NEW_PROJECT_APP_NAME");
        IncludeServerCheckBox.Content = LocaleService.Get("NEW_PROJECT_INCLUDE_SERVER");
        ServerRequirement.Text = LocaleService.Get("LUDORK_SERVER_NODE_REQUIRED");
        AgentTemplatesTitle.Text = LocaleService.Get("NEW_PROJECT_AGENT_TEMPLATES");
        Avalonia.Automation.AutomationProperties.SetName(InstallAgentTemplatesCheckBox, AgentTemplatesTitle.Text);
        AgentTemplatesSummary.Text = LocaleService.Get("NEW_PROJECT_AGENT_TEMPLATES_SUMMARY");
        FfmpegTitle.Text = LocaleService.Get("NEW_PROJECT_FFMPEG");
        FfmpegSummary.Text = LocaleService.Get("NEW_PROJECT_FFMPEG_SUMMARY");
        FinalPathCaption.Text = LocaleService.Get("NEW_PROJECT_FINAL_PATH");
        BrowseButton.Content = LocaleService.Get("BROWSE");
        CancelButton.Content = LocaleService.Get("CANCEL");
        CreateButton.Content = LocaleService.Get("CREATE");
        XcodeLabel.Text = LocaleService.Get("COMPILER_LABEL") + " Xcode";
        GetXcodeButton.Content = LocaleService.Get("XCODE_GET");
        ProgressText.Text = LocaleService.Get("NEW_PROJECT_CREATING");
    }

    private void selectTemplate(bool selectStandalone)
    {
        standalone = selectStandalone;
        StandaloneTemplateButton.IsChecked = standalone;
        CppTemplateButton.IsChecked = !standalone;
        StandaloneHeroIcon.IsVisible = standalone;
        CppHeroIcon.IsVisible = !standalone;
        ServerPanel.IsVisible = !standalone;
        if (standalone)
            IncludeServerCheckBox.IsChecked = false;
        CompilerSelection.IsVisible = !standalone && OperatingSystem.IsWindows();

        string prefix = standalone ? "NEW_PROJECT_STANDALONE" : "NEW_PROJECT_CPP";
        DetailTitle.Text = LocaleService.Get(prefix);
        DetailDescription.Text = LocaleService.Get(prefix + "_DESCRIPTION");
        DetailPrimaryBadge.Text = LocaleService.Get(
            standalone ? "NEW_PROJECT_RECOMMENDED" : "NEW_PROJECT_ADVANCED"
        );
        DetailSecondaryBadge.Text = LocaleService.Get(
            standalone ? "NEW_PROJECT_READY_TO_RUN" : "NEW_PROJECT_NATIVE_DEBUG"
        );
        DetailFeature1.Text = "• " + LocaleService.Get(prefix + "_FEATURE_1");
        DetailFeature2.Text = "• " + LocaleService.Get(prefix + "_FEATURE_2");
        DetailFeature3.Text = "• " + LocaleService.Get(prefix + "_FEATURE_3");
        string requirementSuffix = OperatingSystem.IsMacOS() ? "_MACOS" : string.Empty;
        DetailRequirement1.Text = LocaleService.Get(prefix + "_REQUIREMENT_1" + requirementSuffix);
        DetailRequirement2.Text = LocaleService.Get(prefix + "_REQUIREMENT_2" + requirementSuffix);
        updateCompatibility();
        updateValidation();
    }

    private void onFfmpegChanged()
    {
        updateCompatibility();
        updateValidation();
    }

    private void updateCompatibility()
    {
        bool visible = FfmpegToggle.IsChecked == true && OperatingSystem.IsMacOS();
        CompatibilityPanel.IsVisible = visible;
        CompatibilityText.Text = visible
            ? LocaleService.Get("NEW_PROJECT_FFMPEG_APPLE_HINT")
            : string.Empty;
    }

    private void onStandaloneTemplateClick(object? sender, RoutedEventArgs args)
    {
        selectTemplate(true);
    }

    private void onCppTemplateClick(object? sender, RoutedEventArgs args)
    {
        selectTemplate(false);
    }

    private async void onBrowse(object? sender, RoutedEventArgs args)
    {
        string location = ProjectLocationBox.Text ?? string.Empty;
        IStorageFolder? startLocation = string.IsNullOrWhiteSpace(location)
            ? null
            : await StorageProvider.TryGetFolderFromPathAsync(new Uri(Path.GetFullPath(location)));
        IReadOnlyList<IStorageFolder> folders = await StorageProvider.OpenFolderPickerAsync(
            new FolderPickerOpenOptions
            {
                Title = LocaleService.Get("SELECT_PROJECT_DIR"),
                AllowMultiple = false,
                SuggestedStartLocation = startLocation,
            }
        );
        if (folders.Count == 0)
            return;
        ProjectLocationBox.Text = folders[0].Path.LocalPath;
        updateValidation();
    }

    private async void onKeyDown(object? sender, KeyEventArgs args)
    {
        if (closingDownload)
            return;
        if (creating)
        {
            if (args.Key == Key.Escape)
            {
                creationCancellation?.Cancel();
                args.Handled = true;
            }
            return;
        }
        if (args.Key == Key.Escape)
        {
            Close((string?)null);
            args.Handled = true;
            return;
        }
        if (args.Key == Key.Enter && CreateButton.IsEnabled && !CompilerSelection.IsKeyboardFocusWithin)
        {
            args.Handled = true;
            await createProjectAsync();
            return;
        }
        if (!StandaloneTemplateButton.IsFocused && !CppTemplateButton.IsFocused)
            return;
        if (args.Key is Key.Left or Key.Up)
        {
            selectTemplate(true);
            StandaloneTemplateButton.Focus();
            args.Handled = true;
        }
        else if (args.Key is Key.Right or Key.Down)
        {
            selectTemplate(false);
            CppTemplateButton.Focus();
            args.Handled = true;
        }
    }

    private async void onClosing(object? sender, WindowClosingEventArgs args)
    {
        if (creating)
        {
            args.Cancel = true;
            creationCancellation?.Cancel();
            return;
        }
        if (closingDownload)
        {
            args.Cancel = true;
            return;
        }
        if (!CompilerSelection.IsDownloading)
            return;
        args.Cancel = true;
        closingDownload = true;
        IsEnabled = false;
        await CompilerSelection.StopAsync();
        closingDownload = false;
        Close((string?)null);
    }

    private void onCancel(object? sender, RoutedEventArgs args)
    {
        if (creating)
            creationCancellation?.Cancel();
        else
            Close((string?)null);
    }

    private async void onCreate(object? sender, RoutedEventArgs args)
    {
        await createProjectAsync();
    }

    private void updateValidation()
    {
        XcodePanel.IsVisible = !standalone && OperatingSystem.IsMacOS() && xcodeInstalled == false;
        GetXcodeButton.IsEnabled = !openingXcode;
        FinalPathText.Text = getTargetPath();
        string? message = getValidationMessage();
        ValidationText.Text = message ?? string.Empty;
        CreateButton.IsEnabled = !creating && !closingDownload && !CompilerSelection.IsDownloading && message is null;
    }

    private string? getValidationMessage()
    {
        if (GameTemplateOption.ConflictingKeys is string keys)
            return string.Format(LocaleService.Get("NEW_PROJECT_GAME_TEMPLATE_CONFLICT"), keys);
        if (GameTemplateList.SelectedItem is null)
            return LocaleService.Get("PROJECT_TEMPLATE_MISSING");
        if (!standalone && OperatingSystem.IsMacOS() && xcodeInstalled != true)
            return LocaleService.Get(xcodeInstalled is null ? "XCODE_DETECTING" : "XCODE_NOT_FOUND");
        if (!standalone && OperatingSystem.IsWindows())
        {
            if (CompilerSelection.IsBusy)
                return LocaleService.Get("COMPILER_DETECTING");
            if (!CompilerSelection.HasSelection)
                return LocaleService.Get("COMPILER_NOT_FOUND");
        }
        string location = ProjectLocationBox.Text ?? string.Empty;
        if (string.IsNullOrWhiteSpace(location)
            || !Path.IsPathFullyQualified(location)
            || !Directory.Exists(location))
            return LocaleService.Get("SELECT_PROJECT_DIR");

        string name = ProjectNameBox.Text?.Trim() ?? string.Empty;
        if (name.Length == 0)
            return LocaleService.Get("ENTER_PROJECT_NAME");
        if (!ProjectNameValidation.IsValidDirectoryName(name))
            return LocaleService.Get("NEW_PROJECT_NAME_INVALID");
        if (IncludeServerCheckBox.IsChecked == true && !ProjectNameValidation.IsValidServerProjectName(name))
            return LocaleService.Get("LUDORK_SERVER_PROJECT_NAME_INVALID");
        if (Directory.Exists(Path.Combine(location, name)) || File.Exists(Path.Combine(location, name)))
            return LocaleService.Get("PROJECT_EXISTS");
        string? appNameError = ProjectNameValidation.GetAppNameError(AppNameBox.Text ?? string.Empty);
        if (appNameError is not null)
            return LocaleService.Get(appNameError);

        return null;
    }

    private async Task detectNodeAsync()
    {
        try
        {
            bool available = await ServerNodeService.IsAvailableAsync(lifetimeCancellation.Token);
            if (!closed)
            {
                IncludeServerCheckBox.IsEnabled = available;
                ServerRequirement.IsVisible = !available;
            }
        }
        catch (OperationCanceledException) when (closed)
        {
        }
    }

    private async Task detectXcodeAsync()
    {
        try
        {
            bool installed = await XcodeToolchainService.IsInstalledAsync(lifetimeCancellation.Token);
            if (closed)
                return;
            xcodeInstalled = installed;
            updateValidation();
        }
        catch (OperationCanceledException) when (closed)
        {
        }
    }

    private async void onGetXcode(object? sender, RoutedEventArgs args)
    {
        if (closed || openingXcode)
            return;
        openingXcode = true;
        updateValidation();
        bool launched = await XcodeToolchainService.OpenAppStoreAsync(Launcher);
        if (closed)
            return;
        openingXcode = false;
        updateValidation();
        if (!launched)
            await AlertDialog.ShowAsync(this, LocaleService.Get("ERROR"), LocaleService.Get("XCODE_OPEN_FAILED"));
    }

    private string getTargetPath()
    {
        string location = ProjectLocationBox.Text ?? string.Empty;
        string name = ProjectNameBox.Text?.Trim() ?? string.Empty;
        string targetPath = name.Length == 0 ? location : Path.Combine(location, name);
        return Path.IsPathFullyQualified(targetPath)
            ? Path.GetFullPath(targetPath)
            : targetPath;
    }

    private void setCreating(bool value)
    {
        creating = value;
        TemplateAndDetails.IsEnabled = !value;
        GameTemplateList.IsEnabled = !value;
        ProjectSettingsPanel.IsEnabled = !value;
        CopyProgress.IsVisible = value;
        ProgressText.IsVisible = value;
        if (value)
        {
            CreateButton.IsEnabled = false;
            CopyProgress.IsIndeterminate = true;
            CopyProgress.Value = 0;
            ProgressText.Text = LocaleService.Get("NEW_PROJECT_CREATING");
        }
        else
            updateValidation();
    }

    private async Task createProjectAsync()
    {
        if (creating || closingDownload || CompilerSelection.IsDownloading)
            return;
        string? validationMessage = getValidationMessage();
        if (validationMessage is not null)
        {
            updateValidation();
            return;
        }

        string targetPath = getTargetPath();
        using CancellationTokenSource cancellation = new();
        creationCancellation = cancellation;
        setCreating(true);

        try
        {
            ProjectTemplateService service = new();
            Progress<ProjectTemplateProgress> progress = new(updateProgress);
            ProjectCreationResult result = await service.CreateAsync(targetPath, AppNameBox.Text ?? string.Empty, standalone,
                FfmpegToggle.IsChecked == true, progress, cancellation.Token,
                !standalone && OperatingSystem.IsWindows() ? CompilerSelection.SelectedCompilerPath : null,
                IncludeServerCheckBox.IsChecked == true, ((GameTemplateOption)GameTemplateList.SelectedItem!).Key,
                InstallAgentTemplatesCheckBox.IsChecked == true);
            if (result.AgentLinkMissing)
            {
                string command = OperatingSystem.IsWindows()
                    ? "cmd /c mklink CLAUDE.md AGENTS.md" : "ln -s AGENTS.md CLAUDE.md";
                await AlertDialog.ShowAsync(this, LocaleService.Get("NEW_PROJECT_AGENT_TEMPLATES"),
                    string.Format(LocaleService.Get("NEW_PROJECT_AGENT_LINK_MISSING"), command));
            }
            creating = false;
            Close(result.ProjectFilePath);
        }
        catch (OperationCanceledException) when (cancellation.IsCancellationRequested)
        {
            creating = false;
            Close((string?)null);
        }
        catch (Exception exception) when (
            exception is IOException
                or InvalidDataException
                or InvalidOperationException
                or System.ComponentModel.Win32Exception
                or UnauthorizedAccessException
                or ArgumentException
                or NotSupportedException
                or HttpRequestException
        )
        {
            setCreating(false);
            await AlertDialog.ShowAsync(
                this,
                LocaleService.Get("ERROR"),
                LocaleService.Get("NEW_PROJECT_FAILED") + Environment.NewLine + exception.Message
            );
        }
        finally
        {
            creationCancellation = null;
        }
    }

    private void updateProgress(ProjectTemplateProgress progress)
    {
        if (!creating)
            return;
        string stage = LocaleService.Get(progress.Stage switch
        {
            ProjectTemplateStage.Downloading => "NEW_PROJECT_DOWNLOADING",
            ProjectTemplateStage.Extracting => "NEW_PROJECT_EXTRACTING",
            _ => "NEW_PROJECT_COPYING",
        });
        double completed = progress.CompletedBytes / 1048576d;
        if (progress.TotalBytes is > 0)
        {
            double percent = Math.Clamp(progress.CompletedBytes * 100d / progress.TotalBytes.Value, 0, 100);
            CopyProgress.IsIndeterminate = false;
            CopyProgress.Value = percent;
            ProgressText.Text = string.Format(LocaleService.Get("NEW_PROJECT_PROGRESS"),
                stage, percent, completed, progress.TotalBytes.Value / 1048576d);
        }
        else
        {
            CopyProgress.IsIndeterminate = true;
            ProgressText.Text = string.Format(LocaleService.Get("NEW_PROJECT_PROGRESS_UNKNOWN"), stage, completed);
        }
    }

}
