using System;
using System.IO;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

public sealed class SubtitlePreviewClient : IAsyncDisposable
{
    private readonly PreviewHostConnection connection;
    private readonly string sessionId = Guid.NewGuid().ToString("N");

    public SubtitlePreviewClient(PreviewRuntimeService runtime) => connection = new PreviewHostConnection(runtime);

    public async Task<SubtitlePreviewFrame?> RenderAsync(string command, long generation, int width, int height,
        JsonObject? asset, string language, string videoPath, bool mute, double time, CancellationToken cancellationToken)
    {
        if (!await connection.StartAsync(cancellationToken))
            throw new InvalidOperationException(connection.StatusMessage);
        if (!connection.Capabilities.Contains("subtitle"))
            throw new InvalidOperationException(LocaleService.Get("SUBTITLE_PREVIEW_UNAVAILABLE"));
        JsonObject request = new()
        {
            ["type"] = RuntimeConstants.PreviewRenderSubtitle, ["sessionId"] = sessionId, ["generation"] = generation,
            ["command"] = command, ["width"] = width, ["height"] = height,
            ["language"] = language, ["videoPath"] = videoPath, ["mute"] = mute, ["time"] = time,
        };
        if (asset is not null)
            request["asset"] = asset.DeepClone();
        JsonObject response = await connection.ExchangeAsync(request, CancellationToken.None);
        cancellationToken.ThrowIfCancellationRequested();
        if (response["type"]?.GetValue<string>() == RuntimeConstants.PreviewSubtitleStale)
            return null;
        if (response["type"]?.GetValue<string>() != RuntimeConstants.PreviewSubtitleFrame)
            throw new InvalidDataException(response["message"]?.GetValue<string>() ?? "Invalid subtitle preview response");
        if (response["generation"]?.GetValue<long>() != generation)
            return null;
        PreviewFramePixels frame = connection.ReadFramePixels(response, maxDimension: 4096);
        return new SubtitlePreviewFrame(frame.Width, frame.Height, frame.Stride, frame.Pixels,
            response["time"]?.GetValue<double>() ?? 0, response["duration"]?.GetValue<double>() ?? 0,
            response["videoDuration"]?.GetValue<double>() ?? 0, response["playing"]?.GetValue<bool>() == true);
    }

    public ValueTask DisposeAsync() => connection.DisposeAsync();
}
