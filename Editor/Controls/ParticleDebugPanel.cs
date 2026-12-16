using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Media;
using Ludork.Services;
using Ludork.Views.Utils;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;
using Parameter = Ludork.Services.ParticleAssetSchema.Parameter;
using ParameterKind = Ludork.Services.ParticleAssetSchema.ParameterKind;

namespace Ludork.Controls;

internal sealed class ParticleDebugPanel : UserControl
{
    private readonly Expander panel = new()
    {
        Header = LocaleService.Get("PARTICLE_DEBUG_PARAMETERS"),
        HorizontalContentAlignment = HorizontalAlignment.Stretch,
    };
    private readonly StackPanel entries = new() { Margin = new Thickness(8), Spacing = 8 };
    private readonly Button resetAll = new() { Content = LocaleService.Get("PARTICLE_RESET_ALL") };
    private readonly JsonObject overrides = new();
    private Dictionary<string, Parameter> bindings = new(StringComparer.Ordinal);

    internal ParticleDebugPanel()
    {
        HorizontalAlignment = HorizontalAlignment.Right;
        VerticalAlignment = VerticalAlignment.Top;
        Background = EditorTheme.Brush("Surface");
        Margin = new Thickness(6);
        panel.Content = new ScrollViewer { Content = entries, Width = 250 };
        panel.PropertyChanged += (_, args) =>
        {
            if (args.Property != Expander.IsExpandedProperty)
                return;
            refresh();
            ExpandedChanged?.Invoke(panel.IsExpanded);
        };
        resetAll.Click += (_, _) =>
        {
            overrides.Clear();
            refresh();
            changed();
        };
        DetachedFromVisualTree += (_, _) =>
        {
            overrides.Clear();
            bindings.Clear();
            entries.Children.Clear();
        };
        Content = panel;
    }

    internal long Revision { get; private set; }
    internal event Action? Changed;
    internal event Action<bool>? ExpandedChanged;

    internal JsonObject Snapshot() => (JsonObject)overrides.DeepClone();

    internal void Reload(JsonArray tracks)
    {
        Dictionary<string, Parameter> next = ParticleAssetSchema.CollectParameters(tracks);
        if (bindings.Count == next.Count && next.Values.All(candidate =>
            bindings.TryGetValue(candidate.Name, out Parameter? previous) && candidate.Kind == previous.Kind &&
            candidate.Tracks.SequenceEqual(previous.Tracks) && JsonNode.DeepEquals(candidate.Default, previous.Default)))
            return;
        foreach (string name in overrides.Select(pair => pair.Key).ToArray())
            if (!next.TryGetValue(name, out Parameter? candidate) || candidate.Kind != bindings[name].Kind)
                overrides.Remove(name);
        bindings = next;
        refresh();
    }

    private void changed()
    {
        Revision++;
        resetAll.IsEnabled = overrides.Count > 0;
        Changed?.Invoke();
    }

    private void refresh()
    {
        entries.Children.Clear();
        if (!panel.IsExpanded)
            return;
        entries.Children.Add(new TextBlock
        {
            Text = LocaleService.Get(bindings.Count == 0 ? "PARTICLE_DEBUG_EMPTY" : "PARTICLE_DEBUG_HINT"),
            TextWrapping = TextWrapping.Wrap,
            Foreground = EditorTheme.Brush("TextMuted"),
        });
        if (bindings.Count == 0)
            return;
        resetAll.IsEnabled = overrides.Count > 0;
        entries.Children.Add(resetAll);
        foreach (Parameter parameter in bindings.Values)
            addEntry(parameter);
    }

    private void addEntry(Parameter parameter)
    {
        string name = parameter.Name;
        string type = LocaleService.Get("PARTICLE_PARAMETER_" + parameter.Kind.ToString().ToUpperInvariant());
        entries.Children.Add(new TextBlock { Text = $"{name} ({type})", TextWrapping = TextWrapping.Wrap });
        entries.Children.Add(new TextBlock
        {
            Text = string.Join(", ", parameter.Tracks), TextWrapping = TextWrapping.Wrap,
            Foreground = EditorTheme.Brush("TextMuted"),
        });
        CheckBox active = new() { Content = LocaleService.Get("PARTICLE_OVERRIDE"), IsChecked = overrides.ContainsKey(name) };
        Button reset = new()
        {
            Content = LocaleService.Get("PARTICLE_RESET_PARAMETER"), IsEnabled = active.IsChecked == true,
            Margin = new Thickness(6, 0, 0, 0),
        };
        WrapPanel row = new() { Orientation = Orientation.Horizontal, Children = { active, reset } };
        entries.Children.Add(row);
        JsonNode value = overrides[name] ?? parameter.Default;
        void apply(JsonNode next)
        {
            overrides[name] = next;
            active.IsChecked = true;
            reset.IsEnabled = true;
            changed();
        }
        active.IsCheckedChanged += (_, _) =>
        {
            if (active.IsChecked == true)
            {
                if (!overrides.ContainsKey(name))
                    apply(value.DeepClone());
            }
            else
            {
                overrides.Remove(name);
                refresh();
                changed();
            }
        };
        reset.Click += (_, _) => active.IsChecked = false;
        if (parameter.Kind == ParameterKind.Colour)
        {
            Color initial = Color.FromArgb((byte)JsonScalar.Number(value[3]), (byte)JsonScalar.Number(value[0]),
                (byte)JsonScalar.Number(value[1]), (byte)JsonScalar.Number(value[2]));
            BlueprintColourSwatch colour = new(initial);
            colour.Click += async (_, _) =>
            {
                if (TopLevel.GetTopLevel(colour) is Window window &&
                    await ColourPickerWindow.ShowAsync(window, colour.Colour) is Color picked &&
                    TopLevel.GetTopLevel(colour) == window)
                {
                    colour.Colour = picked;
                    apply(new JsonArray(picked.R, picked.G, picked.B, picked.A));
                }
            };
            entries.Children.Add(colour);
        }
        else if (parameter.Kind == ParameterKind.Float)
        {
            NumericUpDown number = EditorInputs.CreateNumericUpDown(JsonScalar.Decimal(value), 0, decimal.MaxValue, 0.1m);
            number.ValueChanged += (_, _) =>
            {
                if (number.Value is decimal v)
                    apply(JsonValue.Create((double)v));
            };
            entries.Children.Add(number);
        }
        else
        {
            NumericUpDown x = EditorInputs.CreateNumericUpDown(JsonScalar.Decimal(value[0]), decimal.MinValue, decimal.MaxValue, 1);
            NumericUpDown y = EditorInputs.CreateNumericUpDown(JsonScalar.Decimal(value[1]), decimal.MinValue, decimal.MaxValue, 1);
            void update()
            {
                if (x.Value is decimal vx && y.Value is decimal vy)
                    apply(ParticleAssetSchema.Array((double)vx, (double)vy));
            }
            x.ValueChanged += (_, _) => update();
            y.ValueChanged += (_, _) => update();
            Grid.SetColumn(y, 1);
            entries.Children.Add(new Grid
            {
                ColumnDefinitions = new ColumnDefinitions("*,*"), ColumnSpacing = 5, Children = { x, y },
            });
            entries.Children.Add(new TextBlock
            {
                Text = LocaleService.Get("PARTICLE_DEBUG_TARGET_HINT"), TextWrapping = TextWrapping.Wrap,
                Foreground = EditorTheme.Brush("TextMuted"),
            });
        }
    }
}
