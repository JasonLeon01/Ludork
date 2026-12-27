using Avalonia;
using Avalonia.Media.Imaging;
using Avalonia.Platform;
using Ludork.Models;
using Ludork.Plugin.Avalonia;
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text.Json.Nodes;

namespace Ludork.Services;

public sealed partial class BlueprintPreviewService : IDisposable
{
    private readonly string projectPath;
    private readonly ProjectDataStore gameData;
    private readonly BlueprintClassResolver classResolver;
    private readonly Dictionary<string, SourceImageInfo> sourceImageInfoCache = new(StringComparer.OrdinalIgnoreCase);
    private readonly Dictionary<string, string> textureFilePaths = new(StringComparer.Ordinal);
    private readonly object texturePathSync = new();
    private long texturePathRevision = -1;
    private string[] previousAssetPaths = [];

    public BlueprintPreviewService(
        string projectPath,
        ProjectDataStore gameData,
        BlueprintClassResolver classResolver,
        PreviewRuntimeService runtime,
        ProjectConfigService projectConfig)
    {
        this.projectPath = Path.GetFullPath(projectPath);
        this.gameData = gameData;
        this.classResolver = classResolver;
        Runtime = runtime;
        ActorPreviews = new ActorPreviewService(runtime, gameData.Thumbnails, gameData.AssetPaths) { MaterialSnapshots = gameData.Assets.CaptureMaterials };
        MaterialPreviews = new BlueprintMaterialPreviewService(gameData, runtime);
        MapPreviews = new MapPreviewService(gameData, runtime, projectConfig);
        MapScenes = new MapPreviewSceneBuilder(gameData, this);
        gameData.BlueprintPreviews = this;
        gameData.DataReloaded += onVisualSourceDataChanged;
        gameData.DataRestored += onVisualSourceDataChanged;
        gameData.Documents.ContentChanged += onDocumentsChanged;
        gameData.AssetPaths.Changed += onAssetPathsChanged;
    }

    public PreviewRuntimeService Runtime { get; }
    public ActorPreviewService ActorPreviews { get; }
    internal BlueprintMaterialPreviewService MaterialPreviews { get; }
    public MapPreviewService MapPreviews { get; }
    public MapPreviewSceneBuilder MapScenes { get; }
    public long ResolutionRevision => classResolver.Revision;
    internal (long Resolver, long Metadata) ResolutionVersion => (classResolver.Revision, classResolver.MetadataRevision);
    public event EventHandler? VisualsInvalidated;
    public event EventHandler? LiveVisualsInvalidated;

    public string? GetBlueprintReferenceForPath(string path)
    {
        EditorDocument? document = gameData.Documents.FindByPath(path);
        return document is { Section: "Blueprints", Exists: true }
            ? BlueprintReference.ToReference(document.Key) : null;
    }

    public void InvalidateVisuals()
    {
        MapPreviews.InvalidateScene();
        VisualsInvalidated?.Invoke(this, EventArgs.Empty);
        LiveVisualsInvalidated?.Invoke(this, EventArgs.Empty);
    }

    public void InvalidateExternalAssets(IReadOnlyCollection<string> paths)
    {
        if (paths.Count == 0)
            return;
        foreach (string path in paths)
            sourceImageInfoCache.Remove(Path.GetFullPath(path));
        gameData.Thumbnails.InvalidateSources(paths);
        ActorPreviews.InvalidateSources(paths);
        Runtime.InvalidateResources();
        MapPreviews.InvalidateResources();
        VisualsInvalidated?.Invoke(this, EventArgs.Empty);
        LiveVisualsInvalidated?.Invoke(this, EventArgs.Empty);
    }

    public ActorVisualDescriptor? tryResolveActorVisual(
        string blueprintReference,
        JsonObject? overrides = null)
    {
        if (!BlueprintReference.IsReference(blueprintReference))
            return tryResolveActorVisual(resolveActorClass(blueprintReference, overrides), blueprintReference);
        string key = BlueprintReference.NormalizeKey(blueprintReference);
        return gameData.Blueprints.BlueprintsData.ContainsKey(key)
            ? tryResolveActorVisual(resolveActorClass(blueprintReference, overrides), blueprintReference)
            : null;
    }

    public ActorVisualDescriptor? tryResolveActorVisual(
        JsonObject blueprint,
        string? blueprintKey = null,
        JsonObject? overrides = null)
    {
        ResolvedBlueprintClass resolved = classResolver.ResolveBlueprint(blueprint, blueprintKey, overrides);
        string reference = string.IsNullOrWhiteSpace(blueprintKey)
            ? resolved.ClassReference
            : BlueprintReference.ToReference(blueprintKey);
        return tryResolveActorVisual(resolved, reference);
    }

    public ActorVisualDescriptor? tryResolveActorVisual(
        ResolvedBlueprintClass resolved,
        string blueprintReference)
    {
        if (resolutionBatchDepth == 0)
            return createActorVisual(resolved, blueprintReference);
        ensureResolutionBatchCurrent();
        (ResolvedBlueprintClass, string) key = (resolved, blueprintReference);
        if (!batchActorVisuals.TryGetValue(key, out ActorVisualDescriptor? visual))
        {
            visual = createActorVisual(resolved, blueprintReference);
            batchActorVisuals.Add(key, visual);
        }
        return visual;
    }

    public ActorVisualDescriptor? tryResolveMapActorVisual(JsonObject map, JsonObject actor)
    {
        string reference = actor["bp"]?.GetValue<string>() ?? string.Empty;
        string tag = actor["tag"]?.GetValue<string>() ?? string.Empty;
        JsonObject? overrides = tag.Length == 0 ? null : map["BPClassVarChanged"]?[tag] as JsonObject;
        return tryResolveActorVisual(reference, overrides);
    }

    internal ResolvedBlueprintClass? tryResolveMapActorClass(JsonObject map, JsonObject actor)
        => resolveMapActorClass(actor["bp"]?.GetValue<string>() ?? string.Empty,
            map["BPClassVarChanged"]?[actor["tag"]?.GetValue<string>() ?? string.Empty] as JsonObject);

    internal ResolvedBlueprintClass? tryResolveMapActorClass(MapDocumentSnapshot map, MapActorSnapshot actor)
        => resolveMapActorClass(actor.Blueprint, map.ReadActorOverrides(actor.Tag));

    private ResolvedBlueprintClass? resolveMapActorClass(string reference, JsonObject? overrides)
    {
        if (reference.Length == 0 || BlueprintReference.IsReference(reference)
            && !gameData.Blueprints.BlueprintsData.ContainsKey(BlueprintReference.NormalizeKey(reference)))
            return null;
        return resolveActorClass(reference, overrides);
    }

    public void Dispose()
    {
        gameData.DataReloaded -= onVisualSourceDataChanged;
        gameData.DataRestored -= onVisualSourceDataChanged;
        gameData.Documents.ContentChanged -= onDocumentsChanged;
        gameData.AssetPaths.Changed -= onAssetPathsChanged;
        ActorPreviews.Dispose();
        MaterialPreviews.Dispose();
        MapPreviews.Dispose();
        if (ReferenceEquals(gameData.BlueprintPreviews, this))
            gameData.BlueprintPreviews = null;
        sourceImageInfoCache.Clear();
        lock (texturePathSync)
            textureFilePaths.Clear();
    }

    private void onAssetPathsChanged(object? sender, EventArgs args)
    {
        string[] paths = gameData.Documents.All.Where(document => document.Section == "AssetPaths")
            .SelectMany(document => new[] { document.Path, document.SavedPath }).Distinct(StringComparer.Ordinal).ToArray();
        string[] changed = paths.Concat(previousAssetPaths).Distinct(StringComparer.Ordinal).ToArray();
        previousAssetPaths = paths;
        InvalidateExternalAssets(changed);
    }

    private void onVisualSourceDataChanged(object? sender, EventArgs args)
    {
        sourceImageInfoCache.Clear();
        VisualsInvalidated?.Invoke(this, EventArgs.Empty);
    }

    private void onDocumentsChanged(object? sender, EditorDocumentsChangedEventArgs args)
    {
        if (!args.Reset && (args.AffectsSection("Blueprints") || args.AffectsSection("Materials")))
            InvalidateVisuals();
    }

    public Bitmap? tryLoadPreview(JsonObject blueprint, int size = 80, string? blueprintKey = null)
    {
        ResolvedBlueprintClass resolved = classResolver.ResolveBlueprint(blueprint, blueprintKey);
        return tryLoadPreview(resolved, size);
    }

    public Bitmap? tryLoadPreview(ResolvedBlueprintClass resolved, int size = 80)
    {
        string? texturePath = getResolvedValue(resolved, "texturePath")?.ToString();
        if (string.IsNullOrWhiteSpace(texturePath))
            return null;

        string filePath = resolveTextureFilePath(texturePath);
        using Bitmap? source = tryLoadSourceBitmap(filePath);
        if (source is null)
            return null;

        (int sx, int sy, int w, int h)? rect = parseRect(getResolvedValue(resolved, "defaultRect"));
        (double x, double y) origin = parseVec2(getResolvedValue(resolved, "defaultOrigin"), 0, 0);
        (double x, double y) scale = parseVec2(getResolvedValue(resolved, "defaultScale"), 1, 1);
        if (rect is null)
        {
            bool isCharacter = classResolver.IsDerivedFrom(resolved, "Engine.Character");
            rect = defaultRect(isCharacter, source.PixelSize.Width, source.PixelSize.Height);
            if (rect is null)
                return null;
        }
        (int sx, int sy, int w, int h) rectValue = rect.Value;
        int dw = Math.Max(1, (int)(rectValue.w * scale.x));
        int dh = Math.Max(1, (int)(rectValue.h * scale.y));
        Bitmap? preview = renderCrop(source, rectValue.sx, rectValue.sy, rectValue.w, rectValue.h, origin.x, origin.y, scale.x, scale.y, dw, dh);
        if (preview is null)
            return null;
        Bitmap result = scaleToFit(preview, size);
        if (!ReferenceEquals(result, preview))
            preview.Dispose();
        return result;
    }

    public Bitmap? tryLoadPreview(string blueprintReference, int size = 80)
    {
        if (!BlueprintReference.IsReference(blueprintReference))
            return null;
        string key = BlueprintReference.NormalizeKey(blueprintReference);
        return gameData.Blueprints.BlueprintsData.ContainsKey(key)
            ? tryLoadPreview(classResolver.Resolve(blueprintReference), size)
            : null;
    }

    public JsonNode? getBlueprintAttr(string blueprintReference, string attrName)
    {
        if (!BlueprintReference.IsReference(blueprintReference))
            return null;
        string key = BlueprintReference.NormalizeKey(blueprintReference);
        return gameData.Blueprints.BlueprintsData.ContainsKey(key)
            ? classResolver.Resolve(blueprintReference).GetValue(attrName)
            : null;
    }

    public bool isCharacterBlueprint(string blueprintReference)
    {
        const string characterType = "Engine.Character";
        return classResolver.IsDerivedFrom(blueprintReference, characterType);
    }

    private ActorVisualDescriptor? createActorVisual(
        ResolvedBlueprintClass resolved,
        string blueprintReference)
    {
        string texturePath = getResolvedValue(resolved, "texturePath")?.ToString() ?? string.Empty;
        PixelSize? sourceSize = string.IsNullOrWhiteSpace(texturePath)
            ? null : getSourceImageSize(resolveTextureFilePath(texturePath));
        return createActorVisual(resolved, blueprintReference, texturePath, sourceSize);
    }

    private ActorVisualDescriptor? createActorVisual(ResolvedBlueprintClass resolved, string blueprintReference,
        string texturePath, PixelSize? sourceSize)
    {
        InstancedSpriteVisual? instances = InstancedSpriteVisual.FromPreset(resolved.ComponentsOfType(InstancedSpriteFields.ComponentType).FirstOrDefault()?.Value);
        if (sourceSize is null && instances is null)
            return null;
        PixelSize textureSize = sourceSize.GetValueOrDefault();
        bool isCharacter = sourceSize.HasValue && blueprintReference.Length != 0
            && classResolver.IsDerivedFrom(resolved, "Engine.Character");
        PixelRect rect = default;
        bool animated = sourceSize.HasValue && JsonScalar.Bool(getResolvedValue(resolved, "animatable"), false);
        if (isCharacter && textureSize.Width >= 4 && textureSize.Height >= 4)
        {
            int width = Math.Max(1, textureSize.Width / 4);
            int height = Math.Max(1, textureSize.Height / 4);
            int direction = Math.Clamp((int)JsonScalar.NumberFromText(getResolvedValue(resolved, "direction"), 0), 0, 3);
            rect = new PixelRect(0, direction * height, width, height);
            animated = animated && JsonScalar.Bool(getResolvedValue(resolved, "animateWithoutMoving"), false);
        }
        else if (sourceSize.HasValue)
        {
            (int sx, int sy, int w, int h)? fallback = parseRect(getResolvedValue(resolved, "defaultRect"))
                ?? defaultRect(false, textureSize.Width, textureSize.Height);
            if (fallback is null)
                return null;
            (int sx, int sy, int w, int h) value = fallback.Value;
            rect = new PixelRect(value.sx, value.sy, value.w, value.h);
        }
        if (sourceSize.HasValue && (rect.X < 0 || rect.Y < 0 || rect.Width <= 0 || rect.Height <= 0
            || rect.Right > textureSize.Width || rect.Bottom > textureSize.Height))
        {
            if (instances is null)
                return null;
            sourceSize = null;
            textureSize = default;
            rect = default;
            isCharacter = false;
            animated = false;
        }
        (double x, double y) translation = parseVec2(getResolvedValue(resolved, "defaultTranslation"), 0, 0);
        (double x, double y) scale = parseVec2(getResolvedValue(resolved, "defaultScale"), 1, 1);
        (double x, double y) origin = parseVec2(getResolvedValue(resolved, "defaultOrigin"), 0, 0);
        double interval = Math.Max(0.001, JsonScalar.NumberFromText(getResolvedValue(resolved, "switchInterval"), 0.2));
        int frameCount = rect.Width == 0 ? 1 : Math.Max(1, textureSize.Width / rect.Width);
        return new ActorVisualDescriptor(
            blueprintReference,
            sourceSize.HasValue ? texturePath : string.Empty,
            textureSize,
            rect,
            getResolvedValue(resolved, "material")?.ToString() ?? string.Empty,
            getResolvedValue(resolved, "materialParameters")?.DeepClone() as JsonObject ?? new JsonObject(),
            new Vector(translation.x, translation.y),
            new Vector(scale.x, scale.y),
            new Vector(origin.x, origin.y),
            JsonScalar.NumberFromText(getResolvedValue(resolved, "defaultRotation"), 0),
            JsonScalar.Bool(getResolvedValue(resolved, "visible"), true),
            isCharacter,
            animated,
            interval,
            frameCount)
        {
            SurfaceProperties = SurfacePropertyFields.Read(getResolvedValue(resolved, SurfacePropertyFields.Name)),
            InstancedSprites = instances,
        };
    }

    private static JsonNode? getResolvedValue(ResolvedBlueprintClass resolved, string attrName)
    {
        return resolved.GetField(attrName)?.Value;
    }

    private static (int sx, int sy, int w, int h)? parseRect(JsonNode? value)
    {
        if (value is not JsonArray values || values.Count == 0
            || values[0] is not JsonArray arguments || arguments.Count < 4)
            return null;
        if (int.TryParse(arguments[0]?.ToString(), out int sx)
            && int.TryParse(arguments[1]?.ToString(), out int sy)
            && int.TryParse(arguments[2]?.ToString(), out int w)
            && int.TryParse(arguments[3]?.ToString(), out int h))
            return (sx, sy, Math.Max(1, w), Math.Max(1, h));
        return null;
    }

    private static (double x, double y) parseVec2(JsonNode? value, double defaultX, double defaultY)
    {
        if (value is JsonArray array && array.Count >= 2
            && double.TryParse(array[0]?.ToString(), NumberStyles.Float, CultureInfo.InvariantCulture, out double x)
            && double.TryParse(array[1]?.ToString(), NumberStyles.Float, CultureInfo.InvariantCulture, out double y))
            return (x, y);
        return (defaultX, defaultY);
    }


    private static (int sx, int sy, int w, int h)? defaultRect(
        bool isCharacter,
        int imageWidth,
        int imageHeight)
    {
        if (imageWidth <= 0 || imageHeight <= 0)
            return null;
        if (isCharacter)
            return (0, 0, Math.Max(1, imageWidth / 4), Math.Max(1, imageHeight / 4));
        int tile = EngineConstants.CellSize;
        return (0, 0, Math.Min(tile, imageWidth), Math.Min(tile, imageHeight));
    }

    private Bitmap? tryLoadSourceBitmap(string filePath)
    {
        if (filePath.Length == 0)
            return null;
        try
        {
            return new Bitmap(filePath);
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException
            or ArgumentException or NotSupportedException or ExternalException)
        {
            sourceImageInfoCache.Remove(filePath);
            return null;
        }
    }

    private PixelSize? getSourceImageSize(string filePath)
    {
        if (filePath.Length == 0)
            return null;
        FileInfo file = new(filePath);
        if (!file.Exists || file.Length == 0)
        {
            sourceImageInfoCache.Remove(filePath);
            return null;
        }
        if (sourceImageInfoCache.TryGetValue(filePath, out SourceImageInfo cached)
            && cached.ModifiedAt == file.LastWriteTimeUtc
            && cached.Length == file.Length)
        {
            return cached.Size;
        }
        using Bitmap? source = tryLoadSourceBitmap(filePath);
        if (source is null)
            return null;
        PixelSize size = source.PixelSize;
        sourceImageInfoCache[filePath] = new SourceImageInfo(file.LastWriteTimeUtc, file.Length, size);
        return size;
    }

    private static Bitmap? renderCrop(
        Bitmap source,
        int sx,
        int sy,
        int w,
        int h,
        double originX,
        double originY,
        double scaleX,
        double scaleY,
        int dw,
        int dh
    )
    {
        (byte[] pixels, int width, int height, int stride, PixelChannels channels) sourceBuffer =
            readPixelBuffer(source);
        WriteableBitmap result = createBitmap(dw, dh);
        using ILockedFramebuffer frame = result.Lock();
        PixelChannels targetChannels = getPixelChannels(frame.Format);
        byte[] target = new byte[frame.RowBytes * dh];
        for (int py = 0; py < dh; py++)
        {
            for (int px = 0; px < dw; px++)
            {
                int srcX = (int)Math.Floor(sx + (px + originX * scaleX) / scaleX);
                int srcY = (int)Math.Floor(sy + (py + originY * scaleY) / scaleY);
                if (srcX < 0 || srcY < 0 || srcX >= sourceBuffer.width || srcY >= sourceBuffer.height)
                    continue;
                copyPixel(
                    sourceBuffer.pixels,
                    sourceBuffer.stride,
                    sourceBuffer.channels,
                    srcX,
                    srcY,
                    target,
                    frame.RowBytes,
                    targetChannels,
                    px,
                    py);
            }
        }
        Marshal.Copy(target, 0, frame.Address, target.Length);
        return result;
    }

    private static Bitmap scaleToFit(Bitmap source, int size)
    {
        int width = source.PixelSize.Width;
        int height = source.PixelSize.Height;
        int maxDim = Math.Max(width, height);
        if (maxDim <= size)
            return source;

        double scale = size / (double)maxDim;
        int targetWidth = Math.Max(1, (int)Math.Round(width * scale));
        int targetHeight = Math.Max(1, (int)Math.Round(height * scale));
        (byte[] pixels, int width, int height, int stride, PixelChannels channels) sourceBuffer =
            readPixelBuffer(source);
        WriteableBitmap result = createBitmap(targetWidth, targetHeight);
        using ILockedFramebuffer frame = result.Lock();
        PixelChannels targetChannels = getPixelChannels(frame.Format);
        byte[] target = new byte[frame.RowBytes * targetHeight];
        for (int py = 0; py < targetHeight; py++)
        {
            for (int px = 0; px < targetWidth; px++)
            {
                int srcX = Math.Clamp((int)Math.Floor(px / scale), 0, sourceBuffer.width - 1);
                int srcY = Math.Clamp((int)Math.Floor(py / scale), 0, sourceBuffer.height - 1);
                copyPixel(
                    sourceBuffer.pixels,
                    sourceBuffer.stride,
                    sourceBuffer.channels,
                    srcX,
                    srcY,
                    target,
                    frame.RowBytes,
                    targetChannels,
                    px,
                    py);
            }
        }
        Marshal.Copy(target, 0, frame.Address, target.Length);
        return result;
    }

    private static WriteableBitmap createBitmap(int width, int height)
    {
        return new WriteableBitmap(
            new PixelSize(width, height),
            new Vector(96, 96),
            PixelFormat.Bgra8888,
            AlphaFormat.Unpremul
        );
    }

    private static (byte[] pixels, int width, int height, int stride, PixelChannels channels) readPixelBuffer(
        Bitmap bitmap)
    {
        int width = bitmap.PixelSize.Width;
        int height = bitmap.PixelSize.Height;
        using WriteableBitmap buffer = createBitmap(width, height);
        using ILockedFramebuffer frame = buffer.Lock();
        int bufferSize = frame.RowBytes * height;
        bitmap.CopyPixels(frame);
        byte[] pixels = new byte[bufferSize];
        Marshal.Copy(frame.Address, pixels, 0, bufferSize);
        return (pixels, width, height, frame.RowBytes, getPixelChannels(frame.Format));
    }

    private static void copyPixel(
        byte[] source,
        int sourceStride,
        PixelChannels sourceChannels,
        int sourceX,
        int sourceY,
        byte[] target,
        int targetStride,
        PixelChannels targetChannels,
        int targetX,
        int targetY
    )
    {
        int sourceIndex = sourceY * sourceStride + sourceX * 4;
        int targetIndex = targetY * targetStride + targetX * 4;
        target[targetIndex + targetChannels.Red] = source[sourceIndex + sourceChannels.Red];
        target[targetIndex + targetChannels.Green] = source[sourceIndex + sourceChannels.Green];
        target[targetIndex + targetChannels.Blue] = source[sourceIndex + sourceChannels.Blue];
        target[targetIndex + targetChannels.Alpha] = source[sourceIndex + sourceChannels.Alpha];
    }

    private static PixelChannels getPixelChannels(PixelFormat format)
    {
        if (format == PixelFormat.Bgra8888)
            return new PixelChannels(2, 1, 0, 3);
        if (format == PixelFormat.Rgba8888)
            return new PixelChannels(0, 1, 2, 3);
        throw new NotSupportedException($"Unsupported blueprint preview pixel format: {format}");
    }

    private string resolveTextureFilePath(string texturePath)
    {
        return TryResolveTextureFile(texturePath, out string path) ? path : string.Empty;
    }

    internal bool TryResolveTextureFile(string texturePath, out string path)
    {
        lock (texturePathSync)
        {
            long revision = MapPreviews.ResourceRevision;
            if (texturePathRevision != revision)
            {
                textureFilePaths.Clear();
                texturePathRevision = revision;
            }
            if (!textureFilePaths.TryGetValue(texturePath, out path!))
            {
                gameData.AssetPaths.TryResolveAsset(texturePath, out path);
                textureFilePaths.Add(texturePath, path);
            }
            return path.Length != 0;
        }
    }

    private readonly record struct PixelChannels(int Red, int Green, int Blue, int Alpha);
    private readonly record struct SourceImageInfo(DateTime ModifiedAt, long Length, PixelSize Size);
}
