using Avalonia;
using Avalonia.Media.Imaging;
using Ludork.Plugin.Abstractions;
using System;

namespace Ludork.Plugin.Avalonia;

internal sealed class ActorMaterialPreview : IDisposable
{
    private readonly IPluginActorPreview preview;
    private readonly Action changed;

    public ActorMaterialPreview(IPluginActorPreview preview, Action changed)
    {
        this.preview = preview;
        this.changed = changed;
        preview.Changed += onChanged;
        refresh();
    }

    public WriteableBitmap? Bitmap { get; private set; }
    public Vector Offset { get; private set; }
    public bool IsActive { get => preview.IsActive; set => preview.IsActive = value; }

    private void onChanged(object? sender, EventArgs args)
    {
        refresh();
        changed();
    }

    private void refresh()
    {
        if (preview.Frame is not PluginActorPreviewFrame frame)
            return;
        WriteableBitmap next = PreviewBitmapFactory.CreateBgra8888(frame.Width, frame.Height, checked(frame.Width * 4), frame.Pixels);
        Bitmap?.Dispose();
        Bitmap = next;
        Offset = new Vector(frame.OffsetX, frame.OffsetY);
    }

    public void Dispose()
    {
        preview.Changed -= onChanged;
        preview.Dispose();
        Bitmap?.Dispose();
        Bitmap = null;
    }
}
