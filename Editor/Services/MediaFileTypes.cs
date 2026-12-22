using System;
using System.IO;
using System.Linq;

namespace Ludork.Services;

internal static class MediaFileTypes
{
    private static readonly string[] ParticleTextureExtensions = [".png", ".jpg", ".jpeg", ".bmp", ".gif"];
    private static readonly string[] ImageExtensions = [.. ParticleTextureExtensions, ".webp"];

    internal static string[] ParticleTexturePatterns => ParticleTextureExtensions.Select(extension => "*" + extension).ToArray();

    public static bool IsParticleTexture(string path) =>
        ParticleTextureExtensions.Contains(Path.GetExtension(path), StringComparer.OrdinalIgnoreCase);

    public static bool IsImage(string? path) =>
        ImageExtensions.Contains(Path.GetExtension(path), StringComparer.OrdinalIgnoreCase);

    public static string? GetContentType(string path) => Path.GetExtension(path).ToLowerInvariant() switch
    {
        ".ogg" or ".oga" => "audio/ogg",
        ".wav" => "audio/wav",
        ".flac" => "audio/flac",
        ".mp3" => "audio/mpeg",
        ".m4a" => "audio/mp4",
        ".aac" => "audio/aac",
        ".opus" => "audio/ogg",
        ".mp4" or ".m4v" => "video/mp4",
        ".mov" => "video/quicktime",
        ".webm" => "video/webm",
        ".ogv" => "video/ogg",
        ".mkv" => "video/x-matroska",
        ".avi" => "video/x-msvideo",
        ".wmv" => "video/x-ms-wmv",
        _ => null,
    };

    public static bool IsAudio(string path) => GetContentType(path)?.StartsWith("audio/", StringComparison.Ordinal) == true;

    public static bool IsVideo(string path) => GetContentType(path)?.StartsWith("video/", StringComparison.Ordinal) == true;
}
