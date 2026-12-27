using Avalonia;
using Avalonia.Media.Imaging;
using Avalonia.Threading;
using Ludork.Plugin.Avalonia;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

public sealed partial class ActorPreviewService
{
    private async Task<ActorPreviewBatchFrame?> requestFrameAsync(
        IReadOnlyList<ActorPreviewLease> active,
        TimeSpan elapsed,
        CancellationToken cancellationToken)
    {
        long requestGeneration = Interlocked.Increment(ref generation);
        JsonArray items = [];
        Dictionary<string, ActorVisualDescriptor> descriptors = new(StringComparer.Ordinal);
        foreach (ActorPreviewLease lease in active)
        {
            ActorVisualDescriptor descriptor = lease.Descriptor;
            PixelRect textureRect = lease.getTextureRect(elapsed);
            string id = createRequestId(descriptor, textureRect);
            if (!descriptors.TryAdd(id, descriptor))
                continue;
            JsonObject item = new()
            {
                ["id"] = id,
                ["texturePath"] = descriptor.TexturePath,
                ["textureRect"] = new JsonObject
                {
                    ["x"] = textureRect.X,
                    ["y"] = textureRect.Y,
                    ["width"] = textureRect.Width,
                    ["height"] = textureRect.Height,
                },
                ["material"] = descriptor.Material,
                ["materialParameters"] = descriptor.MaterialParameters.DeepClone(),
                [SurfacePropertyFields.Name] = SurfacePropertyFields.ToJson(descriptor.SurfaceProperties),
            };
            if (descriptor.InstancedSprites is { } instances)
                item[InstancedSpriteFields.Name] = instances.ToJson();
            if (descriptor.CanAnimateInstances)
            {
                item["frameCount"] = descriptor.FrameCount;
                item["frameStartX"] = descriptor.BaseTextureRect.X;
            }
            items.Add(item);
        }
        JsonObject request = new()
        {
            ["type"] = RuntimeConstants.PreviewRenderActorBatch,
            ["generation"] = requestGeneration,
            ["time"] = elapsed.TotalSeconds,
            ["items"] = items,
            ["materials"] = MaterialSnapshots?.Invoke() ?? new JsonObject(),
        };
        JsonObject response = await connection.ExchangeAsync(request, cancellationToken);
        cancellationToken.ThrowIfCancellationRequested();
        if (JsonScalar.String(response["type"]) != RuntimeConstants.PreviewActorFrame)
            throw new InvalidDataException(JsonScalar.String(response, "message", "PreviewHost returned an invalid actor frame."));
        long responseGeneration = response["generation"]?.GetValue<long>() ?? 0;
        if (responseGeneration != requestGeneration)
            return null;
        if (JsonScalar.String(response["pixelFormat"]) != PreviewHostConnection.FramePixelFormat)
            throw new InvalidDataException("PreviewHost returned an unsupported actor pixel format.");
        List<PreviewFramePixels> pages = [];
        if (response["pages"] is JsonArray pageData)
        {
            foreach (JsonObject page in pageData.OfType<JsonObject>())
            {
                cancellationToken.ThrowIfCancellationRequested();
                pages.Add(connection.ReadFramePixels(page, requirePacked: false));
            }
        }
        List<ActorPreviewAtlasItem> resultItems = [];
        if (response["items"] is JsonArray itemData)
        {
            foreach (JsonObject item in itemData.OfType<JsonObject>())
            {
                resultItems.Add(new ActorPreviewAtlasItem(
                    JsonScalar.String(item, "id", ""),
                    item["page"]?.GetValue<int>() ?? -1,
                    new PixelRect(
                        item["x"]?.GetValue<int>() ?? 0,
                        item["y"]?.GetValue<int>() ?? 0,
                        item["width"]?.GetValue<int>() ?? 0,
                        item["height"]?.GetValue<int>() ?? 0),
                    new Vector(item["offsetX"]?.GetValue<double>() ?? 0, item["offsetY"]?.GetValue<double>() ?? 0),
                    item["materialError"]?.GetValue<bool>() == true,
                    JsonScalar.String(item, "error", "")));
            }
        }
        return new ActorPreviewBatchFrame(responseGeneration, pages, resultItems);
    }

    private void publishFrame(
        ActorPreviewBatchFrame frame,
        IReadOnlyList<ActorPreviewLease> active,
        TimeSpan elapsed)
    {
        if (disposed || frame.Generation != Interlocked.Read(ref generation))
            return;
        Dictionary<string, ActorPreviewAtlasItem> items = frame.Items.ToDictionary(item => item.Id, StringComparer.Ordinal);
        List<(ActorPreviewLease Lease, ActorPreviewAtlasItem Item, PixelRect TextureRect, PreviewFramePixels Page)>
            publications = [];
        foreach (ActorPreviewLease lease in active)
        {
            if (lease.IsDisposed || !lease.IsActive)
                continue;
            ActorVisualDescriptor descriptor = lease.Descriptor;
            PixelRect textureRect = lease.getTextureRect(elapsed);
            string id = createRequestId(descriptor, textureRect);
            if (!items.TryGetValue(id, out ActorPreviewAtlasItem? item)
                || item.Page < 0 || item.Page >= frame.Pages.Count
                || item.Rect.Width <= 0 || item.Rect.Height <= 0)
            {
                if (lease.IsStatic && descriptor.RequiresNativePreview)
                {
                    string message = "PreviewHost did not return the actor material preview.";
                    if (lease.Frame is not null)
                        lease.publishRenderError(textureRect, message);
                    else if (!updateFallback(lease, textureRect, message))
                        lease.clearFrame(textureRect, message);
                }
                else
                    updateFallback(lease, textureRect);
                continue;
            }
            PreviewFramePixels page = frame.Pages[item.Page];
            if (item.Rect.X < 0 || item.Rect.Y < 0
                || item.Rect.Right > page.Width || item.Rect.Bottom > page.Height)
                throw new InvalidDataException("PreviewHost returned an actor atlas item outside its page.");
            publications.Add((lease, item, textureRect, page));
        }
        bool needsAtlas = active.Any(lease => lease.UsesAtlas);
        List<WriteableBitmap> nextAtlasPages = needsAtlas
            ? frame.Pages.Select(page => PreviewBitmapFactory.CreateBgra8888(page.Width, page.Height, page.Stride, page.Pixels)).ToList()
            : [];
        List<WriteableBitmap> previousAtlasPages = [];
        if (needsAtlas)
        {
            previousAtlasPages = atlasPages;
            atlasPages = nextAtlasPages;
        }
        foreach ((ActorPreviewLease lease, ActorPreviewAtlasItem item, PixelRect textureRect, PreviewFramePixels page)
            in publications)
        {
            string? materialError = item.MaterialError ? item.Error : null;
            if (lease.UsesAtlas)
            {
                lease.publishAtlas(
                    nextAtlasPages[item.Page],
                    item.Rect,
                    textureRect,
                    materialError, item.Offset);
            }
            else
            {
                lease.publish(
                    textureRect,
                    item.Rect.Width,
                    item.Rect.Height,
                    page.Stride,
                    page.Pixels,
                    item.Rect.X,
                    item.Rect.Y,
                    true,
                    materialError, item.Offset);
            }
        }
        retireAtlasPages(previousAtlasPages);
    }

    private void retireAtlasPages(IReadOnlyList<WriteableBitmap> pages)
    {
        if (pages.Count == 0)
            return;
        foreach (WriteableBitmap page in pages)
            retiredAtlasPages.Add(page);
        Dispatcher.UIThread.Post(
            () =>
            {
                foreach (WriteableBitmap page in pages)
                {
                    if (retiredAtlasPages.Remove(page))
                        page.Dispose();
                }
            },
            DispatcherPriority.Background);
    }
}
