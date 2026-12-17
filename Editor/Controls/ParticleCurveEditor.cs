using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Layout;
using Avalonia.Media;
using Ludork.Services;
using Ludork.Views.Utils;
using System;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Controls;

public sealed class ParticleCurveEditor : UserControl
{
    private readonly string[] channels;
    private readonly ProjectDataStore gameData;
    private readonly CurveCanvas canvas = new() { MinHeight = 128 };
    private readonly ComboBox channel = new() { Width = 208 };
    private readonly CheckBox dual = new() { Content = LocaleService.Get("PARTICLE_DUAL_CURVE") };
    private readonly ComboBox endpoint = new() { ItemsSource = new[] { LocaleService.Get("PARTICLE_MIN"), LocaleService.Get("PARTICLE_MAX") } };
    private readonly ParticleCurveSource source;
    private readonly NumericUpDown keyTime = EditorInputs.CreateNumericUpDown(0, 0, 1, 0.01m);
    private readonly NumericUpDown keyValue = EditorInputs.CreateNumericUpDown(1, -10000, 10000, 0.05m);
    private readonly ComboBox interpolation = new() { ItemsSource = new[] { "constant", "linear", "cubic" }, Width = 90 };
    private readonly TextBlock state = new()
    {
        Foreground = EditorTheme.Brush("TextMuted"), TextWrapping = TextWrapping.Wrap,
        Margin = new Thickness(6, 0, 0, 0), VerticalAlignment = VerticalAlignment.Center,
    };
    private bool refreshing;
    private long gesture;
    private bool pointerDown;

    public ParticleCurveEditor(ProjectDataStore gameData, JsonObject track, Action<string> commit, string? previousChannel = null)
    {
        this.gameData = gameData;
        string[] motion = ParticleAssetSchema.MotionChannels(track);
        channels = JsonScalar.String(track["colourMode"], "channels") == "channels"
            ? [.. motion, .. ParticleAssetSchema.ColourChannels] : motion;
        source = new ParticleCurveSource(gameData, track, commit);
        source.SourceChanged += load;
        channel.ItemsSource = channels.Select(name => LocaleService.Get("PARTICLE_CURVE_" + name.ToUpperInvariant())).ToArray();
        channel.SelectedIndex = Math.Max(0, Array.IndexOf(channels, previousChannel));
        void selectChannel()
        {
            endGesture();
            refreshing = true;
            dual.IsVisible = ParticleAssetSchema.ColourChannels.Contains(Channel);
            dual.IsChecked = dual.IsVisible && track["curves"]?[Channel + "Max"] is not null;
            endpoint.IsVisible = dual.IsChecked == true;
            endpoint.SelectedIndex = 0;
            refreshing = false;
            source.Load(Channel);
        }
        channel.SelectionChanged += (_, _) => selectChannel();
        dual.IsCheckedChanged += (_, _) =>
        {
            if (refreshing)
                return;
            track["curves"] ??= new JsonObject();
            JsonObject curves = (JsonObject)track["curves"]!;
            string maximum = Channel + "Max";
            if (dual.IsChecked == true)
                curves[maximum] = curves[Channel]?.DeepClone() ?? ParticleAssetSchema.CreateCurve(Channel);
            else
                curves.Remove(maximum);
            commit(maximum);
            endpoint.IsVisible = dual.IsChecked == true;
            endpoint.SelectedIndex = endpoint.IsVisible ? 1 : 0;
        };
        endpoint.SelectionChanged += (_, _) =>
        {
            if (!refreshing)
                source.Load(endpoint.SelectedIndex == 1 ? Channel + "Max" : Channel);
        };
        WrapPanel toolbar = new() { Orientation = Orientation.Horizontal, Margin = new Thickness(6) };
        toolbar.Children.Add(channel);
        toolbar.Children.Add(dual);
        toolbar.Children.Add(endpoint);
        toolbar.Children.Add(source);
        Button fit = new() { Content = LocaleService.Get("PARTICLE_FIT_CURVE") };
        fit.Click += (_, _) => canvas.FitView();
        toolbar.Children.Add(fit);
        foreach (Control child in toolbar.Children)
            child.Margin = new Thickness(0, 0, 5, 4);
        StackPanel inspector = new() { Orientation = Orientation.Horizontal, Spacing = 6 };
        keyTime.Width = 84;
        keyValue.Width = 94;
        inspector.Children.Add(new TextBlock { Text = "t", VerticalAlignment = VerticalAlignment.Center });
        inspector.Children.Add(keyTime);
        inspector.Children.Add(keyValue);
        inspector.Children.Add(interpolation);
        DockPanel details = new() { Margin = new Thickness(6) };
        DockPanel.SetDock(inspector, Dock.Left);
        details.Children.Add(inspector);
        details.Children.Add(state);
        HistoryMergeBehavior.Attach(keyTime, gameData);
        HistoryMergeBehavior.Attach(keyValue, gameData);
        keyTime.ValueChanged += (_, _) => updateKey();
        keyValue.ValueChanged += (_, _) => updateKey();
        interpolation.SelectionChanged += (_, _) => updateKey();
        canvas.DataChanged += onCanvasChanged;
        canvas.SelectionChanged += _ => selectKey();
        canvas.AddHandler(PointerPressedEvent, (_, _) =>
        {
            pointerDown = true;
            gesture = gameData.BeginHistoryGesture();
        }, RoutingStrategies.Tunnel);
        canvas.AddHandler(PointerReleasedEvent, (_, _) => endGesture(), RoutingStrategies.Bubble);
        canvas.PointerCaptureLost += (_, _) => endGesture();
        LostFocus += (_, _) =>
        {
            if (!IsKeyboardFocusWithin)
                endGesture();
        };
        Grid root = new() { RowDefinitions = new RowDefinitions("Auto,*,Auto") };
        root.Children.Add(toolbar);
        Grid.SetRow(canvas, 1);
        root.Children.Add(canvas);
        Grid.SetRow(details, 2);
        root.Children.Add(details);
        Content = root;
        selectChannel();
    }

    internal string Channel => channels[Math.Max(channel.SelectedIndex, 0)];

    protected override void OnAttachedToVisualTree(VisualTreeAttachmentEventArgs args)
    {
        base.OnAttachedToVisualTree(args);
        HistoryMergeBehavior.Attach(keyTime, gameData);
        HistoryMergeBehavior.Attach(keyValue, gameData);
    }

    protected override void OnDetachedFromVisualTree(VisualTreeAttachmentEventArgs args)
    {
        endGesture();
        HistoryMergeBehavior.Detach(keyTime);
        HistoryMergeBehavior.Detach(keyValue);
        base.OnDetachedFromVisualTree(args);
    }

    private void endGesture()
    {
        gameData.EndHistoryGesture(gesture);
        gesture = 0;
        pointerDown = false;
    }

    private void load()
    {
        refreshing = true;
        canvas.IsEnabled = !source.IsReference;
        setCanvas();
        canvas.FitView();
        state.Text = LocaleService.Get(source.IsReference ? "PARTICLE_CURVE_REFERENCE" :
            Channel == "progress" ? "PARTICLE_PROGRESS_HINT" : "PARTICLE_CURVE_HINT");
        refreshing = false;
        selectKey();
    }

    private void setCanvas() => canvas.SetCurveData(source.Curve["keys"] as JsonArray ?? [],
        [JsonScalar.Number(source.Curve["defaultValue"], ParticleAssetSchema.CurveDefault(Channel))],
        JsonScalar.String(source.Curve["preInfinity"], "constant"), JsonScalar.String(source.Curve["postInfinity"], "constant"), 1);

    private void selectKey()
    {
        refreshing = true;
        CurveKey? selected = canvas.SelectedKey;
        keyTime.IsEnabled = selected is not null && canvas.IsEnabled;
        keyValue.IsEnabled = keyTime.IsEnabled;
        interpolation.IsEnabled = keyTime.IsEnabled;
        if (selected is not null)
        {
            keyTime.Value = (decimal)Math.Clamp(selected.Time, 0, 1);
            keyValue.Value = (decimal)Math.Clamp(selected.Value[0], -10000, 10000);
            interpolation.SelectedItem = selected.Interpolation;
        }
        refreshing = false;
    }

    private void updateKey()
    {
        if (refreshing || canvas.SelectedKey is not CurveKey selected || keyTime.Value is not decimal time || keyValue.Value is not decimal value)
            return;
        canvas.UpdateSelectedKey((double)time, (double)value, interpolation.SelectedItem as string ?? "linear",
            selected.ArriveTangent[0], selected.LeaveTangent[0]);
    }

    private void onCanvasChanged()
    {
        if (pointerDown && !gameData.IsHistoryGestureActive(gesture))
            gesture = gameData.BeginHistoryGesture();
        JsonArray keys = new();
        bool normalized = false;
        foreach (JsonObject key in canvas.ExportKeys().OfType<JsonObject>())
        {
            double time = JsonScalar.Number(key["time"]);
            double clamped = Math.Clamp(time, 0, 1);
            normalized |= clamped != time;
            key["time"] = clamped;
            if (keys.OfType<JsonObject>().Any(existing => existing["time"]!.GetValue<double>() == key["time"]!.GetValue<double>()))
            {
                normalized = true;
                continue;
            }
            keys.Add(key.DeepClone());
        }
        source.Curve["keys"] = keys;
        if (normalized)
            setCanvas();
        source.Save();
        selectKey();
    }
}
