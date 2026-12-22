using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Encodings.Web;
using System.Text.Json;
using System.Threading;

namespace Ludork.Plugins.OfficialLocaleTools;

internal static class EditorLocaleJsonExporter
{
    private static readonly JsonSerializerOptions JsonOptions = new JsonSerializerOptions
    {
        WriteIndented = true,
        NewLine = "\n",
        Encoder = JavaScriptEncoder.UnsafeRelaxedJsonEscaping,
    };

    public static LocaleExportResult Export(LocaleWorkbookData workbook, string outputDirectory,
        CancellationToken cancellationToken)
        => new LocaleExportBatch(outputDirectory, cancellationToken)
            .Export(workbook, GetFileName, BuildJsonObject, FindObsoleteFiles);

    public static string GetFileName(string language)
        => LocaleExportBatch.GetFileName(language, ".json");

    internal static string[] FindObsoleteFiles(string outputDirectory, IReadOnlySet<string> outputNames,
        CancellationToken cancellationToken = default)
    {
        cancellationToken.ThrowIfCancellationRequested();
        if (!Directory.Exists(outputDirectory))
            return [];
        return Directory.EnumerateFiles(outputDirectory, "*.json")
            .Where(path => !outputNames.Contains(Path.GetFileName(path)))
            .ToArray();
    }

    internal static void RemoveObsoleteFiles(string outputDirectory, IReadOnlySet<string> outputNames,
        CancellationToken cancellationToken)
    {
        string[] obsolete = FindObsoleteFiles(outputDirectory, outputNames, cancellationToken);
        new LocaleExportBatch(outputDirectory, cancellationToken)
            .RemoveObsoleteFiles(obsolete, removeEmptyDirectory: outputNames.Count == 0);
    }

    private static string BuildJsonObject(IReadOnlyDictionary<string, string> mapping)
    {
        SortedDictionary<string, string> sorted = new SortedDictionary<string, string>(StringComparer.Ordinal);
        foreach (KeyValuePair<string, string> entry in mapping)
            sorted[entry.Key] = entry.Value;
        return JsonSerializer.Serialize(sorted, JsonOptions) + "\n";
    }
}
