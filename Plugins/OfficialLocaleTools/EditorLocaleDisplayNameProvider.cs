using System;
using System.Collections.Generic;
using System.IO;
using System.Text.Json;
using Ludork.Plugin.Abstractions;

namespace Ludork.Plugins.OfficialLocaleTools;

internal sealed class EditorLocaleDisplayNameProvider : IDisplayNameProvider
{
    private sealed record CachedCatalog(
        DateTime WriteTimeUtc,
        long Length,
        IReadOnlyDictionary<string, string> Values);

    private readonly object _sync = new object();
    private readonly Dictionary<string, CachedCatalog> _cache =
        new Dictionary<string, CachedCatalog>(
            OperatingSystem.IsWindows() ? StringComparer.OrdinalIgnoreCase : StringComparer.Ordinal);

    public string? Resolve(DisplayNameContext context)
    {
        if (string.IsNullOrWhiteSpace(context.Key) || string.IsNullOrWhiteSpace(context.ProjectPath))
            return null;
        EditorLocaleCatalog? catalog = EditorLocaleCatalog.TryGet(context.Kind);
        if (catalog is null || !File.Exists(catalog.GetWorkbookPath(context.ProjectPath)))
            return null;

        string outputDirectory = catalog.GetOutputDirectory(context.ProjectPath);
        string language = SafeLanguageName(context.EditorLanguage)
            ? context.EditorLanguage
            : "en_GB";
        if (TryResolveFromFile(Path.Combine(outputDirectory, language + ".json"), context.Key, out string? localized))
            return localized;
        if (!string.Equals(language, "en_GB", StringComparison.Ordinal) &&
            TryResolveFromFile(Path.Combine(outputDirectory, "en_GB.json"), context.Key, out localized))
        {
            return localized;
        }
        return !string.IsNullOrWhiteSpace(context.ExplicitName)
            ? context.ExplicitName
            : context.Key;
    }

    public void Invalidate()
    {
        lock (_sync)
            _cache.Clear();
    }

    private bool TryResolveFromFile(string path, string key, out string? value)
    {
        value = null;
        if (!File.Exists(path))
            return false;
        IReadOnlyDictionary<string, string>? values = LoadJsonCatalog(path);
        if (values is not null &&
            values.TryGetValue(key, out string? candidate) &&
            !string.IsNullOrWhiteSpace(candidate))
        {
            value = candidate;
            return true;
        }
        return false;
    }

    private IReadOnlyDictionary<string, string>? LoadJsonCatalog(string path)
    {
        try
        {
            FileInfo fileInfo = new FileInfo(path);
            DateTime writeTimeUtc = fileInfo.LastWriteTimeUtc;
            long length = fileInfo.Length;
            lock (_sync)
            {
                if (_cache.TryGetValue(path, out CachedCatalog? cached) &&
                    cached.WriteTimeUtc == writeTimeUtc &&
                    cached.Length == length)
                {
                    return cached.Values;
                }
            }

            IReadOnlyDictionary<string, string> parsed = ReadJsonObject(path);
            lock (_sync)
            {
                _cache[path] = new CachedCatalog(writeTimeUtc, length, parsed);
            }
            return parsed;
        }
        catch (IOException)
        {
            return null;
        }
        catch (UnauthorizedAccessException)
        {
            return null;
        }
        catch (JsonException)
        {
            return null;
        }
    }

    private static IReadOnlyDictionary<string, string> ReadJsonObject(string path)
    {
        using FileStream stream = new FileStream(
            path,
            FileMode.Open,
            FileAccess.Read,
            FileShare.ReadWrite | FileShare.Delete);
        using JsonDocument document = JsonDocument.Parse(stream);
        if (document.RootElement.ValueKind != JsonValueKind.Object)
            return new Dictionary<string, string>(StringComparer.Ordinal);
        Dictionary<string, string> result = new Dictionary<string, string>(StringComparer.Ordinal);
        foreach (JsonProperty property in document.RootElement.EnumerateObject())
        {
            if (property.Value.ValueKind == JsonValueKind.String)
                result[property.Name] = property.Value.GetString() ?? string.Empty;
        }
        return result;
    }

    private static bool SafeLanguageName(string language)
    {
        if (string.IsNullOrWhiteSpace(language) ||
            language is "." or ".." ||
            language.IndexOf('/') >= 0 ||
            language.IndexOf('\\') >= 0)
        {
            return false;
        }
        return language.IndexOfAny(Path.GetInvalidFileNameChars()) < 0;
    }
}
