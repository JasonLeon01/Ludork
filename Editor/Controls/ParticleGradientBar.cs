using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Media;
using Ludork.Services;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Controls;

internal sealed class ParticleGradientBar : Control
{
    private readonly ProjectDataStore gameData;
    private readonly ParticleCurveSource source;
    private readonly List<CurveKey> keys = [];
    private readonly MenuItem remove = new() { Header = LocaleService.Get("PARTICLE_REMOVE_STOP") };
    private double[] defaults = [];
    private string pre = "constant";
    private string post = "constant";
    private LinearGradientBrush? gradient;
    private long gesture;

    internal ParticleGradientBar(ProjectDataStore gameData, ParticleCurveSource source)
    {
        this.gameData = gameData;
        this.source = source;
        Height = 42;
        MinWidth = 232;
        Focusable = true;
        source.SourceChanged += load;
        remove.Click += (_, _) => deleteStop();
        ContextMenu = new ContextMenu { ItemsSource = new[] { remove } };
        PointerCaptureLost += (_, _) => endDrag();
        DetachedFromVisualTree += (_, _) => endDrag();
    }

    internal CurveKey? Selected { get; private set; }
    internal Color SelectedColour => Selected is null ? Colors.Transparent : colour(Selected.Value);
    internal event Action? SelectionChanged;

    private void load()
    {
        JsonObject curve = source.Curve;
        defaults = curve["defaultValue"] is JsonArray data ? CurveEditor.vector(data, 4) : [1, 1, 1, 1];
        pre = CurveEditor.infinity(JsonScalar.String(curve["preInfinity"]));
        post = CurveEditor.infinity(JsonScalar.String(curve["postInfinity"]));
        keys.Clear();
        foreach (JsonObject item in (curve["keys"] as JsonArray ?? []).OfType<JsonObject>())
            keys.Add(new CurveKey(item, 4));
        keys.Sort((a, b) => a.Time.CompareTo(b.Time));
        IsEnabled = !source.IsReference;
        gradient = null;
        select(keys.FirstOrDefault());
    }

    private void select(CurveKey? key)
    {
        Selected = key;
        remove.IsEnabled = key is not null && IsEnabled;
        SelectionChanged?.Invoke();
        InvalidateVisual();
    }

    private void save(CurveKey? selected)
    {
        source.Curve["keys"] = new JsonArray(keys.Select(key => key.ToJson()).ToArray());
        source.Save();
        gradient = null;
        select(selected);
    }

    private double sample(double time, int component)
        => Math.Clamp(CurveCanvas.Evaluate(keys, defaults, pre, post, time, component), 0, 1);

    private static byte component(double value) => (byte)Math.Round(Math.Clamp(value, 0, 1) * 255);
    private static Color colour(double[] rgba) => Color.FromArgb(component(rgba[3]), component(rgba[0]), component(rgba[1]), component(rgba[2]));

    private double span => Math.Max(1, Bounds.Width - 16);
    private double xAt(CurveKey key) => 8 + span * Math.Clamp(key.Time, 0, 1);
    private double timeAt(double x) => Math.Clamp((x - 8) / span, 0, 1);

    public override void Render(DrawingContext context)
    {
        context.FillRectangle(Brushes.Transparent, new Rect(Bounds.Size));
        if (gradient is null)
        {
            gradient = new LinearGradientBrush { StartPoint = RelativePoint.TopLeft, EndPoint = new RelativePoint(1, 0, RelativeUnit.Relative) };
            for (int i = 0; i < 256; i++)
            {
                double t = i / 255.0;
                Color value = Color.FromArgb(component(sample(t, 3)), component(sample(t, 0)), component(sample(t, 1)), component(sample(t, 2)));
                gradient.GradientStops.Add(new GradientStop(value, t));
            }
        }
        context.FillRectangle(gradient, new Rect(8, 0, span, 28));
        foreach (CurveKey key in keys)
        {
            Point centre = new(xAt(key), 33);
            context.DrawEllipse(Brushes.Black, null, centre, 7, 7);
            context.DrawEllipse(new SolidColorBrush(colour(key.Value)),
                new Pen(ReferenceEquals(key, Selected) ? Brushes.Gold : Brushes.White, 2), centre, 5, 5);
        }
    }

    protected override void OnPointerPressed(PointerPressedEventArgs e)
    {
        Focus();
        double x = e.GetPosition(this).X;
        CurveKey? hit = keys.MinBy(key => Math.Abs(xAt(key) - x));
        select(hit is not null && Math.Abs(xAt(hit) - x) <= 7 ? hit : null);
        if (!e.GetCurrentPoint(this).Properties.IsLeftButtonPressed)
            return;
        if (Selected is null && e.ClickCount == 2)
        {
            double t = timeAt(x);
            double[] value = [sample(t, 0), sample(t, 1), sample(t, 2), sample(t, 3)];
            CurveKey key = new(AssetDataService.createCurveKey(t, CurveEditor.valueJson(value)), 4);
            keys.Add(key);
            keys.Sort((a, b) => a.Time.CompareTo(b.Time));
            save(key);
        }
        else if (Selected is not null)
        {
            gesture = gameData.BeginHistoryGesture();
            e.Pointer.Capture(this);
        }
        e.Handled = true;
    }

    protected override void OnPointerMoved(PointerEventArgs e)
    {
        if (e.Pointer.Captured == this && e.GetCurrentPoint(this).Properties.IsLeftButtonPressed)
            MoveStop(timeAt(e.GetPosition(this).X));
    }

    protected override void OnPointerReleased(PointerReleasedEventArgs e)
    {
        if (e.Pointer.Captured == this)
            e.Pointer.Capture(null);
    }

    private void endDrag()
    {
        gameData.EndHistoryGesture(gesture);
        gesture = 0;
    }

    protected override void OnKeyDown(KeyEventArgs e)
    {
        if (e.Key == Key.Delete && Selected is not null)
        {
            deleteStop();
            e.Handled = true;
        }
    }

    private void deleteStop()
    {
        if (Selected is not null && keys.Remove(Selected))
            save(keys.FirstOrDefault());
    }

    internal void MoveStop(double time)
    {
        if (Selected is null || !IsEnabled)
            return;
        int index = keys.IndexOf(Selected);
        double low = index == 0 ? 0 : Math.Min(Selected.Time, keys[index - 1].Time + 0.0001);
        double high = index == keys.Count - 1 ? 1 : Math.Max(Selected.Time, keys[index + 1].Time - 0.0001);
        double next = Math.Clamp(time, low, high);
        if (next == Selected.Time)
            SelectionChanged?.Invoke();
        else
        {
            Selected.Time = next;
            save(Selected);
        }
    }

    internal void SetColour(Color value)
    {
        if (Selected is null || !IsEnabled)
            return;
        Selected.Value[0] = value.R / 255.0;
        Selected.Value[1] = value.G / 255.0;
        Selected.Value[2] = value.B / 255.0;
        Selected.Value[3] = value.A / 255.0;
        save(Selected);
    }
}
