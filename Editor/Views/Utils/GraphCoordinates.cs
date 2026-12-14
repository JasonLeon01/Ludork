using Avalonia;
using NodifyM.Avalonia.Controls;

namespace Ludork.Views.Utils;

internal static class GraphCoordinates
{
    public static Point ToGraphPoint(Visual viewport, NodifyEditor editor, Point point)
    {
        Point local = viewport.TranslatePoint(point, editor) ?? new Rect(editor.Bounds.Size).Center;
        return local - new Vector(editor.OffsetX, editor.OffsetY);
    }
}
