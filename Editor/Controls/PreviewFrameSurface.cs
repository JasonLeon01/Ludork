using Avalonia;
using Avalonia.Controls;
using Avalonia.Media;
using Avalonia.Media.Imaging;
using Ludork.Plugin.Avalonia;
using Ludork.Services;

namespace Ludork.Controls;

public class PreviewFrameSurface : Border
{
    private readonly Image image = new() { Stretch = Stretch.Uniform };
    private WriteableBitmap? bitmap;

    public PreviewFrameSurface()
    {
        Child = image;
        Background = EditorTheme.Brush("Canvas");
        ClipToBounds = true;
        MinWidth = 360;
        MinHeight = 240;
    }

    public void SetFrame(int width, int height, int stride, byte[] pixels)
    {
        WriteableBitmap? previous = bitmap;
        bitmap = PreviewBitmapFactory.CreateBgra8888(width, height, stride, pixels);
        image.Source = bitmap;
        previous?.Dispose();
    }

    public void Clear()
    {
        image.Source = null;
        bitmap?.Dispose();
        bitmap = null;
    }

    protected override void OnDetachedFromVisualTree(VisualTreeAttachmentEventArgs args)
    {
        Clear();
        base.OnDetachedFromVisualTree(args);
    }
}
