using Avalonia;
using Avalonia.Controls;
using Avalonia.Media;
using Ludork.Services;

namespace Ludork.Controls;

internal static class BlueprintFieldGroup
{
    internal static TextBlock Title(string text) => new()
    {
        Text = text,
        FontSize = 12,
        Foreground = EditorTheme.Brush("TextMuted"),
        TextTrimming = TextTrimming.CharacterEllipsis,
    };

    internal static Grid Create(Control header, Control body)
    {
        Grid.SetRow(body, 1);
        Grid content = new()
        {
            RowDefinitions = new RowDefinitions("Auto,Auto"),
            RowSpacing = 6,
            Margin = new Thickness(8),
            Children = { header, body },
        };
        return new Grid
        {
            Children =
            {
                new Avalonia.Controls.Shapes.Rectangle
                {
                    Stroke = EditorTheme.Brush("Border"),
                    StrokeThickness = 1,
                    StrokeDashArray = [4, 3],
                    IsHitTestVisible = false,
                },
                content,
            },
        };
    }
}
