using System.Text.Json.Nodes;

namespace Ludork.Services;

internal sealed class MaterialPreviewSettings
{
    public string TexturePath { get; set; } = string.Empty;
    public JsonArray FrameRect { get; } = new(0, 0, 32, 32);
    public JsonArray Ambient { get; set; } = new(90, 90, 90, 255);
    public bool LightEnabled { get; set; } = true;

    public JsonObject CreateRequest(double time, long generation) => new()
    {
        ["parameters"] = new JsonObject(),
        ["texturePath"] = TexturePath,
        ["width"] = 640,
        ["height"] = 300,
        ["time"] = time,
        ["generation"] = generation,
        ["frameRect"] = FrameRect.DeepClone(),
        ["ambient"] = Ambient.DeepClone(),
        ["light"] = LightEnabled,
        ["background"] = new JsonArray(24, 28, 36, 255),
    };
}
