using Ludork.Models;
using Ludork.Plugin.Abstractions;
using Microsoft.Win32.SafeHandles;
using System;
using System.Collections.Generic;
using System.IO;
using System.Numerics;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Threading.Tasks;

namespace Ludork.Services;

public sealed class ProjectConfigService
{
    private static readonly JsonSerializerOptions ViewportJsonOptions = new(JsonSerializerDefaults.Web);
    private readonly string configPath;
    private readonly (BigInteger Major, BigInteger Minor) projectVersion;
    private JsonObject saved;
    private JsonObject data;
    private Task writing = Task.CompletedTask;
    private string? saveError;

    public ProjectConfigService(string projectPath)
    {
        configPath = Path.Combine(Path.GetFullPath(projectPath), "Main.proj");
        saved = File.Exists(configPath) && JsonNode.Parse(File.ReadAllText(configPath)) is JsonObject loaded
            ? loaded
            : [];
        data = (JsonObject)saved.DeepClone();
        string? version = JsonScalar.String(data["version"]);
        if (!ProjectVersionService.TryParse(version, out projectVersion))
            throw new InvalidDataException("The project version must use the v<major>.<minor> format.");
        Version = version!;
        bool changed = false;
        if (data["editor"] is JsonObject editor)
        {
            bool editorChanged = editor.Remove("lockedMapLayers");
            if (editor.Count == 0)
            {
                data.Remove("editor");
                editorChanged = true;
            }
            changed |= editorChanged;
        }
        bool forcedIndividual = !OperatingSystem.IsWindows();
        if (!JsonScalar.TryGetBool(data["IndividualWindow"], out bool individualWindow)
            || (forcedIndividual && !individualWindow))
        {
            data["IndividualWindow"] = forcedIndividual;
            changed = true;
        }
        if (changed)
            save(data);
        else
            data = saved;
    }

    public string Version { get; }
    internal bool HasPendingSave => !ReferenceEquals(data, saved);
    internal bool HasSaveError => saveError is not null;
    internal event EventHandler<string?>? SaveErrorChanged;

    internal string? ProjectId
    {
        get
        {
            if (EditorPathSandbox.IsLink(configPath)
                || JsonNode.Parse(File.ReadAllText(configPath)) is not JsonObject config
                || !JsonScalar.TryGetString(config["projectId"], out string value)
                || !Guid.TryParseExact(value, "D", out Guid id) || id == Guid.Empty)
                return null;
            string canonical = id.ToString("D");
            return value.Equals(canonical, StringComparison.OrdinalIgnoreCase) ? canonical : null;
        }
    }

    public bool IsVersionInRange(string minimumVersion, string? maximumVersion = null)
    {
        if (!ProjectVersionService.TryParse(minimumVersion, out (BigInteger Major, BigInteger Minor) minimum))
            throw new ArgumentException("The minimum version must use the v<major>.<minor> format.", nameof(minimumVersion));
        if (string.IsNullOrWhiteSpace(maximumVersion))
            return projectVersion.CompareTo(minimum) >= 0;
        if (!ProjectVersionService.TryParse(maximumVersion, out (BigInteger Major, BigInteger Minor) maximum))
            throw new ArgumentException("The maximum version must use the v<major>.<minor> format.", nameof(maximumVersion));
        if (maximum.CompareTo(minimum) < 0)
            throw new ArgumentException("The maximum version must not be lower than the minimum version.", nameof(maximumVersion));
        return projectVersion.CompareTo(minimum) >= 0 && projectVersion.CompareTo(maximum) <= 0;
    }

    public bool IsStandalone => !JsonScalar.Bool(data, "Cpp");

    public bool IncludeServer => !IsStandalone && JsonScalar.Bool(data, "IncludeServer");

    public bool RunLocalServer
    {
        get => IncludeServer && JsonScalar.Bool(data, "RunLocalServer");
        set
        {
            if (!IncludeServer || RunLocalServer == value)
                return;
            JsonObject updated = (JsonObject)data.DeepClone();
            updated["RunLocalServer"] = value;
            save(updated);
        }
    }

    public bool FfmpegEnabled => JsonScalar.Bool(data, "ffmpeg");

    public string? CompilerPath => ReadCompilerPath(Path.GetDirectoryName(configPath)!);

    public static string? ReadCompilerPath(string projectPath)
    {
        JsonObject current = JsonNode.Parse(File.ReadAllText(Path.Combine(projectPath, "Main.proj"))) as JsonObject
            ?? throw new InvalidDataException("Main.proj must contain an object.");
        if (!current.ContainsKey("compiler"))
            return null;
        if (!JsonScalar.TryGetString(current["compiler"], out string compiler)
            || string.IsNullOrWhiteSpace(compiler) || !Path.IsPathFullyQualified(compiler))
            throw new InvalidDataException("Main.proj compiler must be an absolute compiler path.");
        return Path.GetFullPath(compiler);
    }

    public string PackagingVersion => JsonScalar.String(data["packaging"] as JsonObject, "version", "1.0.0");

    public bool PackagingDev => !IsStandalone && JsonScalar.Bool(data["packaging"] as JsonObject, "dev");

    public void SetPackaging(string version, bool dev)
    {
        JsonObject updated = (JsonObject)data.DeepClone();
        if (updated["packaging"] is not JsonObject packaging)
        {
            packaging = [];
            updated["packaging"] = packaging;
        }
        packaging["version"] = version;
        packaging["dev"] = !IsStandalone && dev;
        if (JsonNode.DeepEquals(data, updated))
            return;
        save(updated);
    }

    public FileExplorerWorkspaceState? FileExplorerWorkspace
    {
        get
        {
            if ((data["editor"] as JsonObject)?["fileExplorer"] is not JsonObject workspace
                || workspace["tabs"] is not JsonArray tabs)
                return null;
            List<FileExplorerTabState> states = [];
            foreach (JsonNode? node in tabs)
            {
                if (node is not JsonObject tab
                    || !JsonScalar.TryGetInt32(tab["number"], out int number)
                    || number < 1
                    || !JsonScalar.TryGetString(tab["path"], out string path)
                    || string.IsNullOrWhiteSpace(path))
                    continue;
                bool iconView = JsonScalar.Bool(tab, "iconView", true);
                double zoom = JsonScalar.Number(tab, "zoom", 100);
                bool sourcesExpanded = JsonScalar.Bool(tab, "sourcesExpanded");
                states.Add(new FileExplorerTabState(number, path, iconView, zoom, sourcesExpanded));
            }
            int active = JsonScalar.Int32(workspace, "activeTabNumber", 1);
            return new FileExplorerWorkspaceState(states, active);
        }
        set
        {
            JsonObject updated = (JsonObject)data.DeepClone();
            JsonObject editor = getOrCreateEditor(updated);
            if (value is null)
            {
                editor.Remove("fileExplorer");
            }
            else
            {
                JsonArray tabs = [];
                foreach (FileExplorerTabState tab in value.Tabs)
                {
                    tabs.Add(new JsonObject
                    {
                        ["number"] = tab.Number,
                        ["path"] = tab.Path.Replace('\\', '/'),
                        ["iconView"] = tab.IconView,
                        ["zoom"] = tab.Zoom,
                        ["sourcesExpanded"] = tab.SourcesExpanded,
                    });
                }
                editor["fileExplorer"] = new JsonObject
                {
                    ["tabs"] = tabs,
                    ["activeTabNumber"] = value.ActiveTabNumber,
                };
            }
            removeObsoleteEditorState(updated);
            if (!JsonNode.DeepEquals(data, updated))
                save(updated);
        }
    }

    public IReadOnlyList<string> MapListExpandedKeys
    {
        get
        {
            if ((data["editor"] as JsonObject)?["mapList"] is not JsonObject mapList || mapList["expanded"] is not JsonArray keys)
                return [];
            List<string> result = [];
            foreach (JsonNode? node in keys)
            {
                if (JsonScalar.TryGetString(node, out string key) && !string.IsNullOrWhiteSpace(key))
                    result.Add(key);
            }
            return result;
        }
        set
        {
            JsonObject updated = (JsonObject)data.DeepClone();
            JsonObject editor = getOrCreateEditor(updated);
            if (value.Count == 0)
            {
                editor.Remove("mapList");
            }
            else
            {
                JsonArray keys = [];
                foreach (string key in value)
                    keys.Add(key.Replace('\\', '/'));
                editor["mapList"] = new JsonObject { ["expanded"] = keys };
            }
            removeObsoleteEditorState(updated);
            if (!JsonNode.DeepEquals(data, updated))
                save(updated);
        }
    }

    public string? LastOpenedMapKey
    {
        get => JsonScalar.String(data["lastOpenedMapKey"]);
        set
        {
            string? key = string.IsNullOrWhiteSpace(value) ? null : value.Replace('\\', '/');
            if (LastOpenedMapKey == key)
                return;
            JsonObject updated = (JsonObject)data.DeepClone();
            if (key is null)
                updated.Remove("lastOpenedMapKey");
            else
                updated["lastOpenedMapKey"] = key;
            save(updated);
        }
    }

    public bool IndividualWindow
    {
        get => !OperatingSystem.IsWindows() || JsonScalar.Bool(data, "IndividualWindow");
        set
        {
            bool resolved = !OperatingSystem.IsWindows() || value;
            if (IndividualWindow == resolved)
                return;
            JsonObject updated = (JsonObject)data.DeepClone();
            updated["IndividualWindow"] = resolved;
            if (!resolved)
                updated["LiveDebug"] = false;
            save(updated);
        }
    }

    public bool CanConfigureIndividualWindow => OperatingSystem.IsWindows();

    public MapPreviewOptions ViewportOptions
    {
        get => (data["editor"] as JsonObject)?["mapViewport"]?.Deserialize<MapPreviewOptions>(ViewportJsonOptions) ?? new();
        set
        {
            if (ViewportOptions == value)
                return;
            JsonObject updated = (JsonObject)data.DeepClone();
            getOrCreateEditor(updated)["mapViewport"] = JsonSerializer.SerializeToNode(value, ViewportJsonOptions);
            save(updated);
        }
    }

    public bool LiveDebug
    {
        get => IndividualWindow && JsonScalar.Bool(data, "LiveDebug");
        set
        {
            bool resolved = IndividualWindow && value;
            if (LiveDebug == resolved)
                return;
            JsonObject updated = (JsonObject)data.DeepClone();
            updated["LiveDebug"] = resolved;
            save(updated);
        }
    }

    private static JsonObject getOrCreateEditor(JsonObject updated)
    {
        if (updated["editor"] is JsonObject editor)
            return editor;
        editor = [];
        updated["editor"] = editor;
        return editor;
    }

    private async ValueTask<SafeFileHandle?> lockForSaveAsync()
    {
        if (IsStandalone)
            return null;
        string project = Path.GetDirectoryName(configPath)!;
        string path = Path.Combine(ProjectToolConstants.EditorCacheDirectory, "ProjectConfig.lock");
        if (!EditorPathSandbox.TryResolve(project, path, out string fullPath, allowMissing: true))
            throw new IOException("Invalid project configuration lock path.");
        Directory.CreateDirectory(Path.GetDirectoryName(fullPath)!);
        long deadline = Environment.TickCount64 + 10_000;
        while (true)
        {
            try
            {
                return File.OpenHandle(fullPath, FileMode.OpenOrCreate, FileAccess.ReadWrite, FileShare.None);
            }
            catch (IOException error) when (OperatingSystem.IsWindows()
                ? (error.HResult & 0xffff) is 32 or 33 : error.HResult is 11 or 35)
            {
                if (Environment.TickCount64 >= deadline)
                    throw new IOException(LocaleService.Get("PROJECT_CONFIG_LOCK_TIMEOUT"), error);
                await Task.Delay(50);
            }
        }
    }

    private void save(JsonObject updated)
    {
        removeObsoleteEditorState(updated);
        data = updated;
        if (writing.IsCompleted)
            writing = writeAsync();
    }

    internal async Task<string?> FlushSaveAsync()
    {
        if (HasPendingSave && writing.IsCompleted)
            writing = writeAsync();
        Task active;
        do
        {
            active = writing;
            await active;
        } while (writing != active);
        return saveError;
    }

    private async Task writeAsync()
    {
        while (HasPendingSave)
        {
            try
            {
                using SafeFileHandle? configLock = await lockForSaveAsync();
                JsonObject requested = data;
                JsonObject current;
                if (OperatingSystem.IsWindows())
                {
                    JsonObject before = (JsonObject)saved.DeepClone();
                    JsonObject after = (JsonObject)requested.DeepClone();
                    current = await Task.Run(() => writeSnapshot(before, after));
                }
                else
                    current = writeSnapshot(saved, requested);
                if (ReferenceEquals(requested, data))
                    saved = data = current;
                else
                    saved = requested;
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException or JsonException or ArgumentException)
            {
                setSaveError(string.Format(LocaleService.Get("PROJECT_CONFIG_SAVE_FAILED"), error.Message));
                return;
            }
            if (!HasPendingSave)
                setSaveError(null);
        }
    }

    private JsonObject writeSnapshot(JsonObject before, JsonObject after)
    {
        if (EditorPathSandbox.IsLink(configPath)
            || JsonNode.Parse(File.ReadAllText(configPath)) is not JsonObject current)
            throw new IOException("Main.proj must be a regular file containing an object.");
        mergeChanges(current, before, after);
        FilePersistence.WriteAllTextAtomic(configPath, current.ToJsonString(new() { WriteIndented = true, NewLine = "\n" }));
        return current;
    }

    private void setSaveError(string? message)
    {
        if (saveError == message)
            return;
        saveError = message;
        SaveErrorChanged?.Invoke(this, message);
    }

    private static void mergeChanges(JsonObject current, JsonObject before, JsonObject after)
    {
        foreach ((string key, JsonNode? value) in before)
        {
            if (after.ContainsKey(key))
                continue;
            if (value is JsonObject removed && current[key] is JsonObject existing)
            {
                mergeChanges(existing, removed, []);
                if (existing.Count != 0)
                    continue;
            }
            current.Remove(key);
        }
        foreach ((string key, JsonNode? value) in after)
        {
            if (before.TryGetPropertyValue(key, out JsonNode? previous) && JsonNode.DeepEquals(previous, value))
                continue;
            if (value is JsonObject updated && current[key] is JsonObject existing)
            {
                mergeChanges(existing, previous as JsonObject ?? [], updated);
                continue;
            }
            current[key] = value?.DeepClone();
        }
    }

    private static void removeObsoleteEditorState(JsonObject updated)
    {
        updated.Remove("lastFileExplorerPath");
        if (updated["editor"] is not JsonObject editor)
            return;
        editor.Remove("actorFavorites");
        if (editor.Count == 0)
            updated.Remove("editor");
    }
}
