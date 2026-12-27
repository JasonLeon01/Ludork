using Avalonia;
using Ludork.Models;
using System;
using System.Text.Json.Nodes;

namespace Ludork.Services;

public sealed partial class BlueprintPreviewService
{
    internal PixelSize GetAtlasSize(string texture) => getSourceImageSize(resolveTextureFilePath(texture)) ?? default;

    private Size getActorBounds(ResolvedBlueprintClass resolved)
    {
        bool isCharacter = classResolver.IsDerivedFrom(resolved, "Engine.Character");
        if (!isCharacter && getResolvedValue(resolved, "defaultRect") is JsonArray rect
            && rect.Count > 0 && rect[0] is JsonArray arguments && arguments.Count >= 4)
            return new Size(Math.Abs(JsonScalar.NumberFromText(arguments[2], 0)), Math.Abs(JsonScalar.NumberFromText(arguments[3], 0)));
        string texturePath = getResolvedValue(resolved, "texturePath")?.ToString() ?? string.Empty;
        PixelSize? size = getSourceImageSize(resolveTextureFilePath(texturePath));
        if (size is null)
            return default;
        return isCharacter
            ? new Size(size.Value.Width / 4, size.Value.Height / 4)
            : new Size(size.Value.Width, size.Value.Height);
    }
}
