using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Runtime.CompilerServices;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

internal sealed class BlueprintMaterialPreviewService(ProjectDataStore gameData, PreviewRuntimeService runtime) : IDisposable
{
    private const int FrameLimit = 16;
    private readonly MaterialPreviewSettings settings = new();
    private readonly CancellationTokenSource lifetime = new();
    private readonly SemaphoreSlim requests = new(1, 1);
    private readonly Dictionary<(Source Source, double Time), Request> pending = [];
    private readonly Dictionary<Source, (MaterialPreviewFrame Frame, long Access)> frames = [];
    private readonly ConditionalWeakTable<MaterialPreviewFrame, MaterialPreviewFrame> thumbnails = new();
    private MaterialPreviewClient? client;
    private Source? activeSource;
    private long materialRevision;
    private long sequence;
    private bool disposed;

    public async Task<MaterialPreviewFrame> GetThumbnailAsync(string path, CancellationToken token)
    {
        MaterialPreviewFrame frame = await RenderAsync(path, 0, token);
        token.ThrowIfCancellationRequested();
        ObjectDisposedException.ThrowIf(disposed, this);
        return thumbnails.GetValue(frame, createThumbnail);
    }

    private static MaterialPreviewFrame createThumbnail(MaterialPreviewFrame frame)
    {
        const int scale = 3;
        int size = Math.Min(frame.Width, frame.Height) / scale;
        int left = (frame.Width - size * scale) / 2;
        int top = (frame.Height - size * scale) / 2;
        int stride = size * 4;
        byte[] pixels = new byte[size * stride];
        for (int y = 0; y < size; y++)
        {
            int row = (top + y * scale) * frame.Stride + left * 4;
            for (int x = 0; x < size; x++)
            {
                int offset = row + x * scale * 4;
                for (int channel = 0; channel < 4; channel++)
                {
                    int sum = 0;
                    for (int dy = 0; dy < scale; dy++)
                        for (int dx = 0; dx < scale; dx++)
                            sum += frame.Pixels[offset + dy * frame.Stride + dx * 4 + channel];
                    pixels[y * stride + x * 4 + channel] = (byte)((sum + scale * scale / 2) / (scale * scale));
                }
            }
        }
        return frame with { Width = size, Height = size, Stride = stride, Pixels = pixels };
    }

    public async Task<MaterialPreviewFrame> RenderAsync(string path, double time, CancellationToken token)
    {
        token.ThrowIfCancellationRequested();
        ObjectDisposedException.ThrowIf(disposed, this);
        if (!GameDataPath.TryGetMaterialKey(path, out string key)
            || gameData.GetDocument("Materials", key) is not { Exists: true } document)
            throw new InvalidDataException(string.Format(LocaleService.Get("MATERIAL_COMBINATION_MISSING"), path));

        Source source = new(path, document.Id, document.LastContentChangeRevision,
            runtime.ResourceRevision, runtime.Current?.BuildId);
        if (time == 0 && runtime.IsReady
            && frames.TryGetValue(source, out (MaterialPreviewFrame Frame, long Access) cached))
        {
            frames[source] = (cached.Frame, ++sequence);
            return cached.Frame;
        }

        if (pending.TryGetValue((source, time), out Request? request))
            request.Users++;
        else
        {
            request = new Request();
            pending.Add((source, time), request);
            request.Loading = renderAsync(source, time, document, request, lifetime.Token);
        }
        try
        {
            return await request.Loading.WaitAsync(token);
        }
        finally
        {
            request.Users--;
        }
    }

    private async Task<MaterialPreviewFrame> renderAsync(Source source, double time, EditorDocument document,
        Request request, CancellationToken token)
    {
        bool entered = false;
        try
        {
            await requests.WaitAsync(token);
            entered = true;
            checkSource();
            if (activeSource != source)
            {
                activeSource = source;
                materialRevision++;
            }
            client ??= new MaterialPreviewClient(runtime);
            MaterialPreviewFrame frame = await client.RenderAsync(settings.CreateRequest(time, ++sequence),
                materialRevision, source.Path, document.InternalData!, token);
            checkSource();
            if (frame.Diagnostics.Count != 0)
                throw new InvalidDataException(frame.Diagnostics[0]!["message"]!.GetValue<string>());
            if (time == 0)
            {
                frames[source with { BuildId = runtime.Current?.BuildId }] = (frame, ++sequence);
                if (frames.Count > FrameLimit)
                    frames.Remove(frames.MinBy(pair => pair.Value.Access).Key);
            }
            return frame;
        }
        finally
        {
            pending.Remove((source, time));
            if (entered)
                requests.Release();
            if (disposed && pending.Count == 0)
                requests.Dispose();
        }

        void checkSource()
        {
            token.ThrowIfCancellationRequested();
            if (request.Users == 0 || !document.Exists || document.LastContentChangeRevision != source.Revision
                || gameData.Documents.Find("Materials", document.Key) != document
                || runtime.ResourceRevision != source.Resources
                || source.BuildId is not null && source.BuildId != runtime.Current?.BuildId)
                throw new OperationCanceledException();
        }
    }

    public void Dispose()
    {
        if (disposed)
            return;
        disposed = true;
        lifetime.Cancel();
        if (client is not null)
            _ = client.DisposeAsync();
        frames.Clear();
        thumbnails.Clear();
        if (pending.Count == 0)
            requests.Dispose();
        lifetime.Dispose();
    }

    private readonly record struct Source(string Path, Guid DocumentId, long Revision, long Resources, string? BuildId);

    private sealed class Request
    {
        public Task<MaterialPreviewFrame> Loading { get; set; } = null!;
        public int Users { get; set; } = 1;
    }
}
