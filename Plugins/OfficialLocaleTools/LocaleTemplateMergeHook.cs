using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using Ludork.Plugin.Abstractions;

namespace Ludork.Plugins.OfficialLocaleTools;

internal sealed class LocaleTemplateMergeHook : IProjectTemplateMergeHook
{
    private readonly PluginLocalizer _localizer;

    public LocaleTemplateMergeHook(PluginLocalizer localizer)
    {
        _localizer = localizer;
    }

    public IReadOnlyList<string> GetManagedFiles(ProjectTemplateMergeContext context)
    {
        context.CancellationToken.ThrowIfCancellationRequested();
        string baseLocaleDir = Path.Combine(
            context.BaseProjectPath,
            LocaleProjectPaths.LocaleDirectoryRelativePath.Replace('/', Path.DirectorySeparatorChar));
        string overlayLocaleDir = Path.Combine(
            context.GameTemplatePath,
            LocaleProjectPaths.LocaleDirectoryRelativePath.Replace('/', Path.DirectorySeparatorChar));
        if (!Directory.Exists(baseLocaleDir) || !Directory.Exists(overlayLocaleDir))
            return Array.Empty<string>();

        SortedSet<string> managed = new SortedSet<string>(StringComparer.Ordinal);
        foreach (string overlayFile in Directory.EnumerateFiles(overlayLocaleDir, "*.xlsx", SearchOption.TopDirectoryOnly))
        {
            string fileName = Path.GetFileName(overlayFile);
            if (fileName.StartsWith(".", StringComparison.Ordinal) ||
                fileName.StartsWith("~$", StringComparison.Ordinal))
            {
                continue;
            }
            string baseFile = Path.Combine(baseLocaleDir, fileName);
            if (File.Exists(baseFile))
                managed.Add(LocaleProjectPaths.LocaleDirectoryRelativePath + "/" + fileName);
        }
        return managed.ToArray();
    }

    public async Task<PluginResult> MergeAsync(ProjectTemplateMergeContext context)
    {
        context.CancellationToken.ThrowIfCancellationRequested();
        IReadOnlyList<string> managedFiles = GetManagedFiles(context);
        if (managedFiles.Count == 0)
            return PluginResult.Completed();

        try
        {
            await Task.Run(() =>
            {
                FileBatch.Run(
                    managedFiles,
                    relativePath =>
                    {
                        string relativeOsPath = relativePath.Replace('/', Path.DirectorySeparatorChar);
                        string baseFile = Path.Combine(context.BaseProjectPath, relativeOsPath);
                        string overlayFile = Path.Combine(context.GameTemplatePath, relativeOsPath);
                        XlsxLocaleWorkbookWriter.MergeToFile(
                            baseFile,
                            overlayFile,
                            baseFile,
                            _localizer,
                            context.CancellationToken);
                        return 0;
                    },
                    context.CancellationToken);
            }, context.CancellationToken).ConfigureAwait(false);
            return PluginResult.Completed();
        }
        catch (OperationCanceledException)
        {
            throw;
        }
        catch (Exception exception)
        {
            return PluginResult.Failed(
                _localizer.Format("LOCALE_TEMPLATE_MERGE_FAILED", exception.Message));
        }
    }
}
