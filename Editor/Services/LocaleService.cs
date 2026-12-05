using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json;

namespace Ludork.Services;

public static class LocaleService
{
    private static readonly Dictionary<string, Dictionary<string, string>> localeData =
        new(StringComparer.Ordinal);

    public static string CurrentLanguage { get; private set; } = "en_GB";
    public static event EventHandler? LanguageChanged;

    public static void Initialize(string requestedLanguage)
    {
        string localeDirectory = resolveLocaleDirectory(false);
        string[] paths = Directory.GetFiles(localeDirectory, "*.json").Length > 0
            ? Directory.GetFiles(localeDirectory, "*.json")
            : Directory.GetFiles(localeDirectory).Where(path => !Path.HasExtension(path)).ToArray();
        Dictionary<string, string>[] languages = EditorValidationBatch.RunFiles(paths,
            path => Path.HasExtension(path) ? readJson(path) : LocaleBinarySerializer.Read(path));
        localeData.Clear();
        for (int index = 0; index < paths.Length; index++)
            localeData[Path.GetFileNameWithoutExtension(paths[index])] = languages[index];
        CurrentLanguage = localeData.ContainsKey(requestedLanguage) ? requestedLanguage : "en_GB";
    }

    public static void Compile()
    {
        string localeDirectory = resolveLocaleDirectory(true);
        EditorValidationBatch.ForEachFile(Directory.GetFiles(localeDirectory, "*.json"),
            path => LocaleBinarySerializer.Write(Path.ChangeExtension(path, null), readJson(path)));
    }

    public static string Get(string key)
    {
        if (localeData.TryGetValue(CurrentLanguage, out Dictionary<string, string>? current)
            && current.TryGetValue(key, out string? value))
            return value;
        if (localeData.TryGetValue("en_GB", out Dictionary<string, string>? fallback)
            && fallback.TryGetValue(key, out value))
            return value;
        return key;
    }

    public static IReadOnlyCollection<string> GetAvailableLanguages() => localeData.Keys;

    public static bool SetLanguage(string language)
    {
        if (!localeData.ContainsKey(language))
            return false;
        CurrentLanguage = language;
        LanguageChanged?.Invoke(null, EventArgs.Empty);
        return true;
    }

    private static string resolveLocaleDirectory(bool requireJson)
    {
        string developmentLocale = Path.GetFullPath(
            Path.Combine(AppContext.BaseDirectory, "..", "..", "..", "Locale"));
        string[] candidates = OperatingSystem.IsMacOS()
            ?
            [
                Path.Combine(EditorRuntimePaths.ContentRoot, "Locale"),
                Path.Combine(Environment.CurrentDirectory, "Locale"),
                developmentLocale,
                Path.Combine(AppContext.BaseDirectory, "Locale"),
            ]
            :
            [
                Path.Combine(EditorRuntimePaths.ContentRoot, "Locale"),
                developmentLocale,
                Path.Combine(Environment.CurrentDirectory, "Locale"),
            ];
        foreach (string candidate in candidates)
        {
            if (!Directory.Exists(candidate))
                continue;
            if (Directory.EnumerateFiles(candidate, "*.json").Any())
                return candidate;
            if (!requireJson && Directory.EnumerateFiles(candidate).Any(path => !Path.HasExtension(path)))
                return candidate;
        }
        throw new DirectoryNotFoundException(
            requireJson
                ? "Locale/<language>.json was not found."
                : "Compiled Locale data was not found.");
    }

    private static Dictionary<string, string> readJson(string jsonPath)
    {
        using JsonDocument document = JsonDocument.Parse(File.ReadAllText(jsonPath));
        Dictionary<string, string> values = new(StringComparer.Ordinal);
        foreach (JsonProperty entry in document.RootElement.EnumerateObject())
        {
            values[entry.Name] = entry.Value.ValueKind == JsonValueKind.String
                ? entry.Value.GetString() ?? string.Empty
                : entry.Value.ToString();
        }
        return values;
    }
}
