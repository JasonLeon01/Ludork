using Ludork.Models;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Encodings.Web;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Text.Unicode;
using System.Threading;

namespace Ludork.Services;

public sealed partial class ProjectDataStore : IDisposable
{
    internal BlueprintPreviewService? BlueprintPreviews { get; set; }
    public MapDataService Maps { get; }
    public WorldDataService Worlds { get; }
    public MapOrderService MapOrder { get; }
    public BlueprintDataService Blueprints { get; }
    public GeneralDataService General { get; }
    public ConfigDataService Configs { get; }
    public AssetDataService Assets { get; }
    public UiAssetDataService UiAssets { get; }
    public SubtitleDataService Subtitles { get; }
    internal static readonly JsonSerializerOptions WriteOptions = new()
    {
        WriteIndented = true,
        NewLine = "\n",
        Encoder = JavaScriptEncoder.Create(UnicodeRanges.All),
    };

    private readonly Dictionary<string, EditorDocumentCollection> sections = CreateDocumentSections();

    internal static Dictionary<string, EditorDocumentCollection> CreateDocumentSections() => new(StringComparer.Ordinal)
    {
        ["Configs"] = new("system", true),
        ["Tilesets"] = new("tileset", true),
        ["AutoTiles"] = new("autoTile", true),
        ["Maps"] = new("map", true),
        ["WorldMaps"] = new(["worldMap"]),
        ["MapCatalog"] = new(null, false, false),
        ["CommonFunctions"] = new("commonFunction", true),
        ["Blueprints"] = new("blueprint", true),
        ["Animations"] = new("animation", true),
        ["Particles"] = new("particle", true) { RequireType = true },
        ["Materials"] = new("material", true) { RequireType = true },
        ["Subtitles"] = new([SubtitleAssetSchema.AssetType]),
        ["Curves"] = new(["curve", "vector2Curve", "vector3Curve", "vector4Curve"]),
        ["TextConfigs"] = new(["plainTextConfig", "richTextConfig"]),
        ["UI"] = new([UiAssetSchema.UiAssetType]),
        ["General"] = new(null, false),
    };

    private Dictionary<string, Dictionary<string, JsonObject>> originData = new(StringComparer.Ordinal);

    private readonly List<string> invalidLoadPaths = [];

    private readonly bool cacheMapCatalog;
    internal bool CacheMapCatalog => cacheMapCatalog;

    private readonly CancellationToken loadCancellationToken;

    private readonly Action<string>? loadProgress;

    private bool isModified;

    private bool disposed;
    internal bool IsDisposed => disposed;

    internal ProjectDiskSnapshot InitialDiskSnapshot { get; }
    internal StringComparer FileSystemComparer { get; }
    internal StringComparison PathComparison => FileSystemPathIdentity.GetComparison(FileSystemComparer);

    internal bool IsSameOrChildPath(string root, string path) =>
        EditorPathSandbox.IsSameOrChildPath(root, path, PathComparison);

    internal bool TryResolveProjectPath(string path, out string fullPath, bool allowMissing = false) =>
        EditorPathSandbox.TryResolve(ProjectPath, path, out fullPath, allowMissing, PathComparison);

    public ProjectDataStore(string projectPath, bool cacheMapCatalog = true,
        CancellationToken loadCancellationToken = default, Action<string>? loadProgress = null)
        : this(projectPath, cacheMapCatalog, loadCancellationToken, loadProgress, true)
    {
    }

    private ProjectDataStore(string projectPath, bool cacheMapCatalog,
        CancellationToken loadCancellationToken, Action<string>? loadProgress, bool load)
    {
        this.cacheMapCatalog = cacheMapCatalog;
        this.loadCancellationToken = loadCancellationToken;
        this.loadProgress = loadProgress;
        ProjectPath = Path.GetFullPath(projectPath);
        if (load)
            Directory.CreateDirectory(Path.Combine(ProjectPath, "Data", "Subtitles"));
        FileSystemComparer = FileSystemPathIdentity.GetProjectComparer(ProjectPath);
        Documents = new EditorDocumentRegistry(FileSystemComparer);
        Documents.CompletePendingChanges = CompleteDocumentChanges;
        Documents.HistoryGestureCompleted = refreshDocumentStatus;
        deletedDocumentPaths = new(FileSystemComparer);
        FingerprintCache = new(FileSystemComparer);
        InitialDiskSnapshot = new(FileSystemComparer);
        Enums = new LuaEnumService(ProjectPath, GetProjectEnumCatalog);

        foreach ((string sectionName, EditorDocumentCollection collection) in sections)
            collection.BindHistory((key, description, marker) => RecordDocumentSnapshot(sectionName, key, description, marker));
        Maps = new MapDataService(this, sections["Maps"], sections["MapCatalog"]);
        Worlds = new WorldDataService(this, sections["WorldMaps"]);
        MapOrder = new MapOrderService(this);
        Blueprints = new BlueprintDataService(this, sections["Blueprints"], sections["CommonFunctions"]);
        General = new GeneralDataService(this, sections["General"]);
        Configs = new ConfigDataService(this, sections["Configs"]);
        Assets = new AssetDataService(this, sections["Tilesets"], sections["AutoTiles"], sections["Animations"], sections["Particles"], sections["Curves"], sections["TextConfigs"], sections["Materials"]);
        UiAssets = new UiAssetDataService(this, sections["UI"]);
        Subtitles = new SubtitleDataService(this, sections["Subtitles"]);
        if (load)
        {
            List<string>? paths = cacheMapCatalog ? ProjectDiskSnapshot.EnumeratePaths(ProjectPath, loadCancellationToken) : null;
            loadSnapshotPaths = paths?.ToHashSet(FileSystemComparer);
            loadAll();
            if (paths is not null)
                InitialDiskSnapshot.CaptureRemaining(this, paths, loadCancellationToken);
            loadSnapshotPaths = null;
        }
        this.loadCancellationToken = default;
        this.loadProgress = null;
    }

    public LuaEnumService Enums { get; }

    public EditorEditOperationService EditOperations { get; } = new();

    public ProjectEnumCatalog GetProjectEnumCatalog() => new(sections["General"], sections["Animations"].Keys, sections["Particles"].Keys);

    internal void reportDataRead(string path)
    {
        loadCancellationToken.ThrowIfCancellationRequested();
        if (loadProgress is not null)
            lock (loadProgress)
                loadProgress(path);
    }

    public event EventHandler? ModifiedChanged;

    public event EventHandler? DataReloaded;

    public event EventHandler? DataRestored;

    public event EventHandler? DataSaved;

    public event EventHandler? UndoRedoStateChanged;

    public string ProjectPath { get; }

    public bool IsModified => isModified;

    public IReadOnlyList<string> InvalidLoadPaths
    {
        get
        {
            lock (invalidLoadLock)
                return invalidLoadPaths.ToArray();
        }
    }

}
