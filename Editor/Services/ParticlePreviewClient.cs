using System;
using System.IO;
using System.Linq;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

public sealed class ParticlePreviewClient : IAsyncDisposable
{
    private readonly PreviewHostConnection connection;
    private readonly string sessionId = Guid.NewGuid().ToString("N");

    public ParticlePreviewClient(PreviewRuntimeService runtime)
    {
        connection = new PreviewHostConnection(runtime);
    }

    public async Task<ParticlePreviewFrame?> RenderAsync(
        string command, long generation, int width, int height, double zoom, double speed,
        string assetKey, JsonObject? asset, string? soloTrack, JsonObject? parameters, double time, double deltaTime,
        CancellationToken cancellationToken, bool distortionPreview = true, string backgroundTexture = "",
        ParticlePreviewOptions? options = null)
    {
        if (!await connection.StartAsync(cancellationToken))
            throw new InvalidOperationException(connection.StatusMessage);
        if (!connection.Capabilities.Contains("particle"))
            throw new InvalidOperationException(LocaleService.Get("PARTICLE_PREVIEW_UNAVAILABLE"));
        JsonObject request = new()
        {
            ["type"] = RuntimeConstants.PreviewRenderParticle, ["sessionId"] = sessionId, ["generation"] = generation,
            ["command"] = command, ["width"] = width, ["height"] = height,
            ["zoom"] = zoom, ["speed"] = speed, ["time"] = time, ["deltaTime"] = deltaTime,
            ["distortionPreview"] = distortionPreview, ["backgroundTexture"] = backgroundTexture,
        };
        if (options is not null)
        {
            request["trailMotion"] = options.TrailMotion;
            request["trailPosition"] = new JsonArray(options.TrailX, options.TrailY);
            request["trailBreak"] = options.TrailBreak;
            request["ribbonGuides"] = options.RibbonGuides;
            request["playSounds"] = options.PlaySounds;
        }
        if (asset is not null)
        {
            request["assetKey"] = assetKey;
            request["asset"] = asset.DeepClone();
            request["asset"]!["type"] = "particle";
            if (soloTrack is not null)
                request["soloTrack"] = soloTrack;
            else if (options?.SoloSoundTrack is string sound)
                request["soloSoundTrack"] = sound;
        }
        if (parameters is not null)
            request["parameters"] = parameters;
        JsonObject response = await connection.ExchangeAsync(request, CancellationToken.None);
        cancellationToken.ThrowIfCancellationRequested();
        if (response["type"]?.GetValue<string>() == RuntimeConstants.PreviewParticleStale)
            return null;
        if (response["type"]?.GetValue<string>() != RuntimeConstants.PreviewParticleFrame)
            throw new InvalidDataException(response["message"]?.GetValue<string>() ?? "Invalid particle preview response");
        if (response["generation"]?.GetValue<long>() != generation)
            return null;
        int frameWidth = response["width"]?.GetValue<int>() ?? 0;
        int frameHeight = response["height"]?.GetValue<int>() ?? 0;
        int stride = response["stride"]?.GetValue<int>() ?? 0;
        if (frameWidth <= 0 || frameHeight <= 0 || frameWidth > 4096 || frameHeight > 4096
            || stride != checked(frameWidth * 4))
            throw new InvalidDataException("Invalid particle preview frame size");
        byte[] pixels = connection.ReadPixels(response, checked(stride * frameHeight));
        JsonObject stats = response["stats"] as JsonObject ?? new JsonObject();
        return new ParticlePreviewFrame(frameWidth, frameHeight, stride, pixels,
            response["time"]?.GetValue<double>() ?? 0, response["seeking"]?.GetValue<bool>() == true,
            stats["capacity"]?.GetValue<int>() ?? 0, stats["aliveCount"]?.GetValue<int>(),
            stats["sampledTime"]?.GetValue<double>(),
            stats["gpuSimulationMs"]?.GetValue<double>(), stats["gpuDrawMs"]?.GetValue<double>(),
            response["previewReadbackMs"]?.GetValue<double>() ?? 0,
            response["previewTransferMs"]?.GetValue<double>() ?? 0,
            stats["ribbonPointCount"]?.GetValue<int>() ?? 0, stats["ribbonCapacity"]?.GetValue<int>() ?? 0,
            (response["soundEvents"] as JsonArray)?.OfType<JsonValue>().Select(item => item.GetValue<string>()).ToArray() ?? []);
    }

    public ValueTask DisposeAsync() => connection.DisposeAsync();
}
