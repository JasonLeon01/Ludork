using Avalonia.Controls;
using Avalonia.Input.Platform;
using Avalonia.Interactivity;
using Ludork.Plugin.Abstractions;
using Ludork.Services;
using Ludork.Views.Utils;
using System;
using System.IO;
using System.Threading.Tasks;

namespace Ludork.Views;

public partial class CrashReportWindow : Window
{
    private readonly EditorCrashReport report;

    public CrashReportWindow() : this(EditorCrashReportBuilder.Build(null, null, null))
    {
    }

    public CrashReportWindow(EditorCrashReport crashReport)
    {
        report = crashReport;
        InitializeComponent();
        EditorInputs.ApplyEditable(NotesTextBox);
        Title = LocaleService.Get("CRASH_REPORT_WINDOW_TITLE");
        HeadlineText.Text = LocaleService.Get("CRASH_REPORT_HEADLINE");
        DescriptionText.Text = LocaleService.Get("CRASH_REPORT_DESCRIPTION");
        NotesLabel.Text = LocaleService.Get("CRASH_REPORT_NOTES_LABEL");
        NotesTextBox.PlaceholderText = LocaleService.Get("CRASH_REPORT_NOTES_HINT");
        PreviewLabel.Text = LocaleService.Get("CRASH_REPORT_PREVIEW_LABEL");
        PreviewTextBox.Text = report.PreviewText;
        OpenLogFolderButton.Content = LocaleService.Get("CRASH_REPORT_OPEN_LOG_FOLDER");
        CopyReportButton.Content = LocaleService.Get("CRASH_REPORT_COPY");
        ReportGitHubButton.Content = LocaleService.Get("CRASH_REPORT_GITHUB");
        CloseButton.Content = LocaleService.Get("CLOSE");
    }

    private void onOpenLogFolder(object? sender, RoutedEventArgs args)
    {
        try
        {
            bool reveal = File.Exists(report.RevealPath);
            SystemLauncher.Open(report.RevealPath, reveal);
        }
        catch (Exception exception)
        {
            StatusText.Text = exception.Message;
        }
    }

    private async void onCopyReport(object? sender, RoutedEventArgs args)
    {
        bool copied = await copyMarkdownToClipboardAsync();
        StatusText.Text = copied
            ? LocaleService.Get("CRASH_REPORT_COPIED")
            : LocaleService.Get("CRASH_REPORT_COPY_FAILED");
    }

    private async void onReportGitHub(object? sender, RoutedEventArgs args)
    {
        await copyMarkdownToClipboardAsync();
        Uri issueUri = report.BuildGitHubIssueUri(NotesTextBox.Text);
        TopLevel? topLevel = TopLevel.GetTopLevel(this);
        bool opened = topLevel is not null && await topLevel.Launcher.LaunchUriAsync(issueUri);
        StatusText.Text = opened
            ? LocaleService.Get("CRASH_REPORT_GITHUB_OPENED")
            : LocaleService.Get("CRASH_REPORT_GITHUB_FAILED");
    }

    private void onClose(object? sender, RoutedEventArgs args)
    {
        Close();
    }

    private async Task<bool> copyMarkdownToClipboardAsync()
    {
        IClipboard? clipboard = TopLevel.GetTopLevel(this)?.Clipboard;
        if (clipboard is null)
            return false;
        try
        {
            await clipboard.SetTextAsync(report.BuildMarkdown(NotesTextBox.Text));
            return true;
        }
        catch (Exception)
        {
            return false;
        }
    }
}
