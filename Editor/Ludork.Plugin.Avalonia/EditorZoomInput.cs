using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.VisualTree;
using System;
using System.Diagnostics;
using System.Linq;
using System.Runtime.CompilerServices;

namespace Ludork.Plugin.Avalonia;

public sealed class EditorZoomInput
{
    private const double ScrollDipPerDelta = 50.0;
    private static readonly TimeSpan WheelSuppressionDuration = TimeSpan.FromMilliseconds(200);
    private static readonly ConditionalWeakTable<Control, Action> resets = new();
    private long lastMagnifyTimestamp;

    static EditorZoomInput()
    {
        InputElement.KeyDownEvent.AddClassHandler<TopLevel>(onKeyDown, RoutingStrategies.Tunnel);
    }

    public static void BindReset(Control viewport, Action reset)
    {
        resets.AddOrUpdate(viewport, reset);
    }

    public static void BindReset(Control viewport, Action<Point, Point> reset)
    {
        BindReset(viewport, () =>
        {
            ScrollViewer? viewer = viewport as ScrollViewer ?? viewport.FindAncestorOfType<ScrollViewer>();
            Point center = new Rect(viewer?.Viewport ?? viewport.Bounds.Size).Center;
            Point content = viewer is null ? center
                : new Rect(viewer.Viewport.Constrain(viewer.Extent)).Center + viewer.Offset;
            reset(content, center);
        });
    }

    private static void onKeyDown(TopLevel root, KeyEventArgs args)
    {
        if (args.Key is not (Key.D0 or Key.NumPad0) || args.KeyModifiers != PrimaryModifier
            || args.Source is not Visual source
            || source.GetSelfAndVisualAncestors().Any(visual => visual is TextBox or NumericUpDown or ComboBox))
            return;
        Visual hovered = root;
        while (hovered.GetVisualChildren().OfType<InputElement>().FirstOrDefault(child => child.IsPointerOver) is { } child)
            hovered = child;
        Action? reset = findReset(hovered) ?? findReset(source);
        if (reset is null)
            return;
        args.Handled = true;
        reset();
    }

    private static Action? findReset(Visual source)
    {
        foreach (Visual visual in source.GetSelfAndVisualAncestors())
        {
            if (visual is Control { IsEffectivelyVisible: true, IsEffectivelyEnabled: true } control
                && resets.TryGetValue(control, out Action? reset))
                return reset;
        }
        return null;
    }

    public static bool IsMacOS => OperatingSystem.IsMacOS();

    public static KeyModifiers PrimaryModifier => IsMacOS
        ? KeyModifiers.Meta
        : KeyModifiers.Control;

    public static bool HasPrimaryModifier(KeyModifiers modifiers)
    {
        return modifiers.HasFlag(PrimaryModifier);
    }

    public static bool ShouldZoomWheel(
        KeyModifiers modifiers,
        bool primaryModifierRequired)
    {
        if (IsMacOS)
            return HasPrimaryModifier(modifiers);
        return !primaryModifierRequired || HasPrimaryModifier(modifiers);
    }

    public static double GetMagnifyFactor(double delta)
    {
        return Math.Max(0.01, 1.0 + delta);
    }

    public static double ScaleByFactor(
        double value,
        double factor,
        double minimum,
        double maximum)
    {
        return Math.Clamp(value * factor, minimum, maximum);
    }

    public static Vector GetAnchoredOffset(
        Point contentAnchor,
        Point viewportPoint,
        Size extent,
        Size viewport)
    {
        double maximumX = Math.Max(0, extent.Width - viewport.Width);
        double maximumY = Math.Max(0, extent.Height - viewport.Height);
        return new Vector(
            Math.Clamp(contentAnchor.X - viewportPoint.X, 0, maximumX),
            Math.Clamp(contentAnchor.Y - viewportPoint.Y, 0, maximumY));
    }

    public static Vector GetPannedOffset(
        Vector currentOffset,
        Vector wheelDelta,
        Size extent,
        Size viewport)
    {
        Point contentAnchor = new(
            currentOffset.X - wheelDelta.X * ScrollDipPerDelta,
            currentOffset.Y - wheelDelta.Y * ScrollDipPerDelta);
        return GetAnchoredOffset(contentAnchor, default, extent, viewport);
    }

    public static Vector GetPannedTranslation(
        Vector currentTranslation,
        Vector wheelDelta)
    {
        return currentTranslation + GetPanTranslation(wheelDelta);
    }

    public static Vector GetPanTranslation(Vector wheelDelta)
    {
        return wheelDelta * ScrollDipPerDelta;
    }

    public void MarkMagnify()
    {
        lastMagnifyTimestamp = Stopwatch.GetTimestamp();
    }

    public bool ShouldSuppressWheel()
    {
        return IsMacOS
            && lastMagnifyTimestamp != 0
            && Stopwatch.GetElapsedTime(lastMagnifyTimestamp) < WheelSuppressionDuration;
    }
}
