using Avalonia.Controls;
using Avalonia.Layout;
using Ludork.Controls;
using Ludork.Services;
using System;
using System.IO;

namespace Ludork.Views.Utils;

internal sealed class AssetFileEditor : Grid
{
    public string Reference { get; private set; }

    public AssetFileEditor(
        Window? owner,
        ProjectDataStore gameData,
        string initial,
        string? baseHint,
        string filter,
        Func<string, bool>? commit = null,
        Button? extra = null,
        string? title = null,
        string? browseLabel = null,
        bool showPreview = true)
    {
        ColumnDefinitions = new ColumnDefinitions(extra is null ? "*,Auto" : "*,Auto,Auto");
        ColumnSpacing = 6;
        Reference = initial;
        TextBox summary = EditorInputs.CreateReadOnlyTextBox(initial);
        ResourcePreview? preview = showPreview
            ? new ResourcePreview(new ResourcePreviewContext(gameData), summary, ResourcePreview.Kind.Asset)
            : null;
        preview?.SetReference(initial);
        Children.Add((Control?)preview ?? summary);

        Button browse = new() { Content = browseLabel ?? "...", MinWidth = 36, VerticalAlignment = VerticalAlignment.Center };
        ToolTip.SetTip(browse, LocaleService.Get("BROWSE"));
        browse.Click += async (_, _) =>
        {
            Window? window = owner ?? TopLevel.GetTopLevel(this) as Window;
            if (window is null)
                return;
            if (!gameData.AssetPaths.TryResolveBaseHint(baseHint, out string root))
            {
                if (!GameAssetPath.TryResolveBaseHint(gameData.ProjectPath, baseHint, out string saved))
                    return;
                root = gameData.AssetPaths.ResolveLogicalPath(saved);
            }
            if (!gameData.AssetPaths.DirectoryExists(root))
                Directory.CreateDirectory(root);
            string? initialFile = GameAssetPath.TryToProjectFile(gameData.ProjectPath, Reference, out string current)
                ? current : null;
            string? selected = await FileSelectorDialog.ShowAsync(window, root, filter, title,
                initialDirectory: Path.GetDirectoryName(initialFile), initialFilePath: initialFile,
                allowEmpty: true, assetPaths: gameData.AssetPaths);
            if (selected is null || TopLevel.GetTopLevel(this) != window)
                return;
            string path = string.Empty;
            if (selected.Length != 0 && !gameData.AssetPaths.TryFromProjectFile(selected, out path))
                return;
            if (path == Reference || commit?.Invoke(path) == false)
                return;
            Reference = path;
            if (preview is null)
                summary.Text = path;
            else
                preview.SetReference(path);
        };
        SetColumn(browse, 1);
        Children.Add(browse);
        if (extra is not null)
        {
            SetColumn(extra, 2);
            Children.Add(extra);
        }
    }
}
