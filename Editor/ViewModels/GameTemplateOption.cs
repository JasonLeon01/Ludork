using Avalonia.Media.Imaging;
using Avalonia.Platform;
using Ludork.Services;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

namespace Ludork.ViewModels;

public sealed class GameTemplateOption
{
    private static readonly Uri assetDirectory = new("avares://Ludork/Editor/Assets/GameTemplates/");

    public static IReadOnlyList<GameTemplateOption> All { get; } = AssetLoader.GetAssets(assetDirectory, null)
        .Where(uri => uri.Segments.Length == assetDirectory.Segments.Length + 1
            && string.Equals(Path.GetExtension(uri.AbsolutePath), ".png", StringComparison.OrdinalIgnoreCase))
        .Select(uri => new GameTemplateOption(uri))
        .OrderBy(option => option.Key, StringComparer.Ordinal)
        .ToArray();

    public static string? ConflictingKeys { get; } = All.GroupBy(option => option.Key, StringComparer.OrdinalIgnoreCase)
        .Where(group => group.Count() > 1)
        .Select(group => string.Join(", ", group.Select(option => option.Key)))
        .FirstOrDefault();

    public string Key { get; }
    public Bitmap Preview { get; }
    public string Name => LocaleService.Get(Key);

    private GameTemplateOption(Uri uri)
    {
        Key = Path.GetFileNameWithoutExtension(uri.LocalPath);
        using Stream stream = AssetLoader.Open(uri);
        Preview = new Bitmap(stream);
    }
}
