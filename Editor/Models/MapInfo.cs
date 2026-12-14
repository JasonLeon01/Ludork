using System.Collections.Generic;
using System.Text.Json.Nodes;

namespace Ludork.Models;

public sealed class MapInfo
{
    public string FileName { get; set; } = string.Empty;
    public string MapName { get; set; } = string.Empty;
    public int Width { get; set; } = 13;
    public int Height { get; set; } = 13;
    internal IReadOnlyList<MapActorPositionEdit> ConfirmedActorRemovals { get; init; } = [];
    public JsonArray AmbientLight { get; set; } = new JsonArray(255, 255, 255, 255);
    public string Bgm { get; set; } = string.Empty;
    public JsonObject BgmFilter { get; set; } = new JsonObject();
    public string Bgs { get; set; } = string.Empty;
    public JsonObject BgsFilter { get; set; } = new JsonObject();
    public JsonObject Fog { get; set; } = MapFogSettings.CreateDefault();
    public string Panorama { get; set; } = string.Empty;
}
