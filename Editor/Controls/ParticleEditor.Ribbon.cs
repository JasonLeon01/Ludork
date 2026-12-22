using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Layout;
using Ludork.Services;
using System;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Controls;

public sealed partial class ParticleEditor
{
    private static readonly string[] TrailMotions = ["stationary", "demo", "mouse"];
    private readonly ComboBox trailMotion = new()
    {
        ItemsSource = TrailMotions.Select(motion => LocaleService.Get("PARTICLE_MOTION_" + motion.ToUpperInvariant())).ToArray(),
        SelectedIndex = 1, HorizontalAlignment = HorizontalAlignment.Stretch,
    };
    private readonly CheckBox ribbonGuides = new() { Content = LocaleService.Get("PARTICLE_GUIDES") };
    private readonly StackPanel motionPanel = new() { Spacing = 4 };
    private Point trailPosition;
    private bool trailBreak;

    private void addRendererType(StackPanel panel, JsonObject current)
    {
        ComboBox type = new()
        {
            ItemsSource = new[] { LocaleService.Get("PARTICLE_SPRITE"), LocaleService.Get("PARTICLE_ARC"), LocaleService.Get("PARTICLE_TRAIL") },
            SelectedIndex = current["ribbon"] is null ? 0 : ParticleAssetSchema.IsTrail(current) ? 2 : 1,
            IsEnabled = current["subEmitter"] is null && childTracks(current).Length == 0,
            HorizontalAlignment = HorizontalAlignment.Stretch,
        };
        if (!type.IsEnabled)
            ToolTip.SetTip(type, LocaleService.Get("PARTICLE_RIBBON_SUB_HINT"));
        type.SelectionChanged += (_, _) =>
        {
            if (type.SelectedIndex < 0 || !ReferenceEquals(current, track))
                return;
            if (type.SelectedIndex == 0)
                current.Remove("ribbon");
            else
            {
                current["ribbon"] ??= new JsonObject();
                current["ribbon"]!["type"] = ParticleAssetSchema.RibbonModes[type.SelectedIndex - 1];
                if (JsonScalar.String(current, "mode", string.Empty) == "resident")
                    current["mode"] = "emission";
                if (JsonScalar.Bool(current["prewarm"], false))
                    current["prewarm"] = false;
                if (type.SelectedIndex == 2)
                    current["space"] = "world";
            }
            commit(selectedTrack);
        };
        field(panel, "rendererType", type);
    }

    private void addRibbon(StackPanel fields, JsonObject ribbon, bool trail)
    {
        if (trail)
        {
            addNumber(fields, ribbon, "minDistance", 2, 0);
            addNumber(fields, ribbon, "maxInterval", 0.05, 0.001, 3600, 0.01);
            addNumber(fields, ribbon, "breakDistance", 128, 0);
            fields.Children.Add(hint("PARTICLE_TRAIL_HINT"));
        }
        else
        {
            addNumber(fields, ribbon, "radius", 32, 0.001, label: "arcRadius");
            addNumber(fields, ribbon, "startAngle", -65);
            addNumber(fields, ribbon, "endAngle", 65);
            fields.Children.Add(hint("PARTICLE_ARC_HINT"));
        }
        addNumber(fields, ribbon, "width", 12, 0.001);
        addNumber(fields, ribbon, "tailTime", 0.12, 0.001, 3600, 0.01);
        addNumber(fields, ribbon, "maxPoints", 64, 2, ParticleAssetSchema.MaximumRibbonPoints, 1);
        addNumber(fields, ribbon, "softness", 0.2, 0, 0.5, 0.01);
        addNumber(fields, ribbon, "distortionWidth", 1, 0.001);
        ComboBox mode = addChoice(fields, ribbon, "uvMode", ParticleAssetSchema.RibbonUvModes);
        StackPanel repeat = new() { IsVisible = mode.SelectedIndex == 1 };
        addNumber(repeat, ribbon, "repeatLength", 32, 0.001);
        mode.SelectionChanged += (_, _) => repeat.IsVisible = mode.SelectedIndex == 1;
        fields.Children.Add(repeat);
        addColour(fields, ribbon, "innerColour");
        addColour(fields, ribbon, "outerColour");
    }

    private string motion => motionPanel.IsVisible && trailMotion.SelectedIndex >= 0
        ? TrailMotions[trailMotion.SelectedIndex] : "stationary";

    private void addRibbonPreview(StackPanel options)
    {
        ToolTip.SetTip(ribbonGuides, LocaleService.Get("PARTICLE_GUIDES_HINT"));
        ribbonGuides.IsCheckedChanged += (_, _) => requestRender();
        options.Children.Add(ribbonGuides);
        field(motionPanel, "motion", trailMotion);
        trailMotion.SelectionChanged += (_, _) =>
        {
            trailBreak = true;
            requestRender();
        };
        options.Children.Add(motionPanel);
        previewSurface.PointerPressed += (_, args) =>
        {
            if (motion != "mouse" || !args.GetCurrentPoint(previewSurface).Properties.IsLeftButtonPressed)
                return;
            args.Pointer.Capture(previewSurface);
            trailBreak = true;
            dragTrail(args);
        };
        previewSurface.PointerMoved += (_, args) =>
        {
            if (motion == "mouse" && args.Pointer.Captured == previewSurface)
                dragTrail(args);
        };
        previewSurface.PointerReleased += (_, args) =>
        {
            if (args.Pointer.Captured == previewSurface)
                args.Pointer.Capture(null);
        };
    }

    private void dragTrail(PointerEventArgs args)
    {
        Rect area = previewSurface.Bounds;
        Point cursor = args.GetPosition(previewSurface);
        double scale = Math.Min(area.Width / frameWidth, area.Height / frameHeight) * (double)(previewZoom.Value ?? 1);
        if (scale <= 0)
            return;
        trailPosition = new Point((cursor.X - area.Width / 2) / scale, (cursor.Y - area.Height / 2) / scale);
        requestRender();
    }
}
