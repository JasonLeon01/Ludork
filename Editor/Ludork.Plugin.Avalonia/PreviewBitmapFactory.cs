using Avalonia;
using Avalonia.Media.Imaging;
using Avalonia.Platform;
using System;
using System.Runtime.InteropServices;

namespace Ludork.Plugin.Avalonia;

internal static class PreviewBitmapFactory
{
    public static WriteableBitmap CreateBgra8888(int width, int height, int stride, byte[] pixels)
    {
        ArgumentOutOfRangeException.ThrowIfNegativeOrZero(width);
        ArgumentOutOfRangeException.ThrowIfNegativeOrZero(height);
        int rowBytes = checked(width * 4);
        ArgumentOutOfRangeException.ThrowIfLessThan(stride, rowBytes);
        if (pixels.Length < checked((height - 1) * stride + rowBytes))
            throw new ArgumentException("The preview frame is truncated.", nameof(pixels));

        WriteableBitmap bitmap = new(new PixelSize(width, height), new Vector(96, 96), PixelFormat.Bgra8888, AlphaFormat.Premul);
        try
        {
            using ILockedFramebuffer target = bitmap.Lock();
            copyPixels(target, pixels, stride, rowBytes, height);
            return bitmap;
        }
        catch
        {
            bitmap.Dispose();
            throw;
        }
    }

    private static void copyPixels(ILockedFramebuffer target, byte[] pixels, int stride, int rowBytes, int height)
    {
        bool swapRedBlue = target.Format == PixelFormat.Rgba8888;
        if (!swapRedBlue && target.Format != PixelFormat.Bgra8888 || target.RowBytes < rowBytes)
            throw new NotSupportedException($"Unsupported preview framebuffer: {target.Format}, stride {target.RowBytes}.");
        if (!swapRedBlue && target.RowBytes == rowBytes && stride == rowBytes)
        {
            Marshal.Copy(pixels, 0, target.Address, checked(height * rowBytes));
            return;
        }
        byte[] row = new byte[target.RowBytes];
        for (int y = 0; y < height; y++)
        {
            Buffer.BlockCopy(pixels, y * stride, row, 0, rowBytes);
            if (swapRedBlue)
            {
                for (int i = 0; i < rowBytes; i += 4)
                    (row[i], row[i + 2]) = (row[i + 2], row[i]);
            }
            Marshal.Copy(row, 0, target.Address + checked(y * target.RowBytes), target.RowBytes);
        }
    }
}
