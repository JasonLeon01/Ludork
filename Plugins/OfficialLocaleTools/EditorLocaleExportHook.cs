using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;
using Ludork.Plugin.Abstractions;

namespace Ludork.Plugins.OfficialLocaleTools;

internal sealed class EditorLocaleExportHook : IProjectExportHook
{
    private static readonly HashSet<string> EmptyNames =
        new HashSet<string>(StringComparer.OrdinalIgnoreCase);

    private readonly PluginLocalizer _localizer;
    private readonly EditorLocaleDisplayNameProvider _displayNameProvider;

    public EditorLocaleExportHook(
        PluginLocalizer localizer,
        EditorLocaleDisplayNameProvider displayNameProvider)
    {
        _localizer = localizer;
        _displayNameProvider = displayNameProvider;
    }

    public ProjectExportFiles GetFiles(string projectPath)
    {
        List<string> inputPaths = new List<string>(EditorLocaleCatalog.All.Count);
        SortedSet<string> outputPaths = new SortedSet<string>(StringComparer.Ordinal);
        foreach (EditorLocaleCatalog catalog in EditorLocaleCatalog.All)
        {
            inputPaths.Add(catalog.WorkbookRelativePath);
            string workbookPath = catalog.GetWorkbookPath(projectPath);
            HashSet<string> expectedNames = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            if (File.Exists(workbookPath))
            {
                LocaleWorkbookData workbook = XlsxLocaleWorkbookReader.Read(
                    workbookPath,
                    _localizer,
                    CancellationToken.None);
                foreach (string language in workbook.Languages.Keys)
                {
                    string fileName = EditorLocaleJsonExporter.GetFileName(language);
                    expectedNames.Add(fileName);
                    outputPaths.Add(catalog.OutputRelativeDirectory + "/" + fileName);
                }
            }
            string outputDirectory = catalog.GetOutputDirectory(projectPath);
            foreach (string path in EditorLocaleJsonExporter.FindObsoleteFiles(outputDirectory, expectedNames))
                outputPaths.Add(catalog.OutputRelativeDirectory + "/" + Path.GetFileName(path));
        }
        return new ProjectExportFiles(inputPaths.ToArray(), outputPaths.ToArray());
    }

    public async Task<PluginResult> ExecuteAsync(ProjectOperationContext context)
    {
        context.CancellationToken.ThrowIfCancellationRequested();
        try
        {
            foreach (EditorLocaleCatalog catalog in EditorLocaleCatalog.All)
            {
                context.CancellationToken.ThrowIfCancellationRequested();
                string workbookPath = catalog.GetWorkbookPath(context.ProjectPath);
                string outputDirectory = catalog.GetOutputDirectory(context.ProjectPath);
                if (!File.Exists(workbookPath))
                {
                    await Task.Run(
                        () => EditorLocaleJsonExporter.RemoveObsoleteFiles(
                            outputDirectory,
                            EmptyNames,
                            context.CancellationToken),
                        context.CancellationToken).ConfigureAwait(false);
                    context.Output.WriteLine(
                        _localizer.Format(
                            "EDITOR_LOCALE_EXPORT_SKIPPED",
                            catalog.WorkbookFileName,
                            workbookPath));
                    continue;
                }

                try
                {
                    LocaleExportResult result = await Task.Run(
                        () => EditorLocaleJsonExporter.Export(
                            XlsxLocaleWorkbookReader.Read(
                                workbookPath,
                                _localizer,
                                context.CancellationToken),
                            outputDirectory,
                            context.CancellationToken),
                        context.CancellationToken).ConfigureAwait(false);
                    foreach (DuplicateLocaleId duplicate in result.Duplicates)
                    {
                        context.Output.WriteLine(
                            _localizer.Format(
                                "LOCALE_DUPLICATE_ID",
                                duplicate.Id,
                                duplicate.DuplicateLocation,
                                duplicate.FirstLocation));
                    }
                    context.Output.WriteLine(
                        _localizer.Format(
                            "EDITOR_LOCALE_EXPORT_COMPLETE",
                            catalog.WorkbookFileName,
                            result.LanguageCount,
                            result.EntryCount));
                }
                catch (OperationCanceledException)
                {
                    throw;
                }
                catch (Exception exception)
                {
                    string error = _localizer.Format(
                        "EDITOR_LOCALE_EXPORT_FAILED",
                        catalog.WorkbookFileName,
                        exception.Message);
                    return PluginResult.Failed(error);
                }
            }
            return PluginResult.Completed();
        }
        finally
        {
            _displayNameProvider.Invalidate();
            context.TextHints.Invalidate();
        }
    }
}
