using System;
using System.Text;

namespace Ludork.Services;

public sealed class EditorCrashReport
{
    public const string GitHubNewIssueBaseUrl = "https://github.com/JasonLeon01/Ludork/issues/new";
    private const int MaxIssueUrlLength = 3500;

    public EditorCrashReport(
        string title,
        string environmentSummary,
        string crashDetails,
        string logTail,
        string? sessionPath,
        string? crashFilePath,
        string? logFilePath,
        string? diagnosticReportPath,
        string revealPath)
    {
        Title = title;
        EnvironmentSummary = environmentSummary;
        CrashDetails = crashDetails;
        LogTail = logTail;
        SessionPath = sessionPath;
        CrashFilePath = crashFilePath;
        LogFilePath = logFilePath;
        DiagnosticReportPath = diagnosticReportPath;
        RevealPath = revealPath;
    }

    public string Title { get; }
    public string EnvironmentSummary { get; }
    public string CrashDetails { get; }
    public string LogTail { get; }
    public string? SessionPath { get; }
    public string? CrashFilePath { get; }
    public string? LogFilePath { get; }
    public string? DiagnosticReportPath { get; }
    public string RevealPath { get; }

    public string PreviewText => BuildMarkdown(null);

    public string BuildMarkdown(string? userNotes)
    {
        StringBuilder builder = new();
        builder.AppendLine("### Description");
        builder.AppendLine(string.IsNullOrWhiteSpace(userNotes)
            ? "_Describe what you were doing before the crash._"
            : userNotes.Trim());
        builder.AppendLine();
        builder.AppendLine("### Environment");
        builder.AppendLine(EnvironmentSummary);
        if (!string.IsNullOrWhiteSpace(CrashDetails))
        {
            builder.AppendLine();
            builder.AppendLine("### Crash Details");
            builder.AppendLine("```text");
            builder.AppendLine(CrashDetails.TrimEnd());
            builder.AppendLine("```");
        }
        if (!string.IsNullOrWhiteSpace(LogTail))
        {
            builder.AppendLine();
            builder.AppendLine("### Editor Log Tail");
            builder.AppendLine("```text");
            builder.AppendLine(LogTail.TrimEnd());
            builder.AppendLine("```");
        }
        return builder.ToString().TrimEnd();
    }

    public Uri BuildGitHubIssueUri(string? userNotes)
    {
        string encodedTitle = Uri.EscapeDataString(Title);
        string prefix = $"{GitHubNewIssueBaseUrl}?title={encodedTitle}&body=";
        int availableBodyChars = Math.Max(256, MaxIssueUrlLength - prefix.Length);

        string fullBody = BuildMarkdown(userNotes);
        string encodedBody = Uri.EscapeDataString(fullBody);
        if (encodedBody.Length <= availableBodyChars)
            return new Uri(prefix + encodedBody);

        const string truncationNotice = "\n\n_(Truncated to fit URL length limit. The full sanitized report has been copied to your clipboard — please paste it here or attach the log file.)_";
        int low = 0;
        int high = fullBody.Length;
        string bestEncoded = Uri.EscapeDataString(truncationNotice.TrimStart());
        while (low <= high)
        {
            int mid = low + ((high - low) / 2);
            string candidate = closeOpenCodeFence(fullBody[..mid].TrimEnd()) + truncationNotice;
            string encoded = Uri.EscapeDataString(candidate);
            if (encoded.Length <= availableBodyChars)
            {
                bestEncoded = encoded;
                low = mid + 1;
            }
            else
            {
                high = mid - 1;
            }
        }
        return new Uri(prefix + bestEncoded);
    }

    private static string closeOpenCodeFence(string markdown)
    {
        int fenceCount = 0;
        int searchIndex = 0;
        while ((searchIndex = markdown.IndexOf("```", searchIndex, StringComparison.Ordinal)) >= 0)
        {
            fenceCount++;
            searchIndex += 3;
        }
        return fenceCount % 2 == 1 ? markdown + "\n```" : markdown;
    }
}
