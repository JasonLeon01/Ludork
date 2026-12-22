using Ludork.Models;
using Ludork.Plugin.Abstractions;
using System;
using System.Collections.Generic;
using System.IO;
using System.Numerics;
using System.Text.Json;
using System.Text.Json.Nodes;

namespace Ludork.Services;

public sealed class ProjectConfigService
{
    private static readonly JsonSerializerOptions ViewportJsonOptions = new(JsonSerializerDefaults.Web);
    private readonly string configPath;
    private readonly (BigInteger Major, BigInteger Minor) projectVersion;
    private JsonObject data;

    public ProjectConfigService(string projectPath)
    {
        configPath = Path.Combine(Path.GetFullPath(projectPath), "Main.proj");
        data = File.Exists(configPath) && JsonNode.Parse(File.ReadAllText(configPath)) is JsonObject loaded
            ? loaded
            : [];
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
    }

    public string Version { get; }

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

    private void save(JsonObject updated)
    {
        if (File.Exists(configPath) && JsonNode.Parse(File.ReadAllText(configPath)) is JsonObject current)
        {
            if (current.TryGetPropertyValue("compiler", out JsonNode? compiler))
                updated["compiler"] = compiler?.DeepClone();
            else
                updated.Remove("compiler");
        }
        removeObsoleteEditorState(updated);
        FilePersistence.WriteAllTextAtomic(configPath, updated.ToJsonString(new() { WriteIndented = true, NewLine = "\n" }));
        data = updated;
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
