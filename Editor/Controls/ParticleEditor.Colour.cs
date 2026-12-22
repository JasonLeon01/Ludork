using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Media;
using Ludork.Services;
using Ludork.Views.Utils;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Controls;

public sealed partial class ParticleEditor
{
    private void addColourFields(StackPanel parent, JsonObject owner)
    {
        ComboBox mode = addChoice(parent, owner, "colourMode", ParticleAssetSchema.ColourModes);
        StackPanel editors = new() { Spacing = 6 };
        parent.Children.Add(editors);
        void refresh()
        {
            editors.Children.Clear();
            string selected = JsonScalar.String(owner, "colourMode", "channels");
            if (selected == "channels")
                editors.Children.Add(hint("PARTICLE_CHANNELS_HINT"));
            else
            {
                foreach (string key in ParticleAssetSchema.GradientChannels.Where(key => ParticleAssetSchema.IsColourCurve(key, selected)))
                    addGradient(editors, owner, key);
                editors.Children.Add(hint("PARTICLE_GRADIENT_HINT"));
            }
        }
        mode.SelectionChanged += (_, _) =>
        {
            refresh();
            showCurves(owner);
        };
        refresh();
        addColour(parent, owner, "colourMin");
        addColour(parent, owner, "colourMax");
    }

    private void addGradient(StackPanel panel, JsonObject owner, string channel)
    {
        ParticleCurveSource source = new(gameData, owner, commitCurve);
        field(panel, channel, source);
        ParticleGradientBar bar = new(gameData, source);
        Grid strip = new();
        strip.Children.Add(new BlueprintCheckerboard { Margin = new Thickness(8, 0, 8, 14), ClipToBounds = true });
        strip.Children.Add(bar);
        panel.Children.Add(strip);
        NumericUpDown time = numeric(0, 0, 1, 0.01);
        time.FormatString = "0.####";
        time.Width = 108;
        HistoryMergeBehavior.Attach(time, gameData);
        BlueprintColourSwatch colour = new(Colors.White);
        StackPanel inspector = new() { Orientation = Orientation.Horizontal, Spacing = 6 };
        inspector.Children.Add(new TextBlock { Text = "t", VerticalAlignment = VerticalAlignment.Center });
        inspector.Children.Add(time);
        inspector.Children.Add(colour);
        panel.Children.Add(inspector);
        bool syncing = false;
        bar.SelectionChanged += () =>
        {
            syncing = true;
            inspector.IsEnabled = bar.Selected is not null && !source.IsReference;
            time.Value = JsonScalar.ToDecimal(bar.Selected?.Time ?? 0);
            colour.Colour = bar.SelectedColour;
            syncing = false;
        };
        time.ValueChanged += (_, _) =>
        {
            if (!syncing && time.Value is decimal value)
                bar.MoveStop((double)value);
        };
        colour.Click += async (_, _) =>
        {
            if (TopLevel.GetTopLevel(bar) is Window window &&
                await ColourPickerWindow.ShowAsync(window, colour.Colour) is Color picked &&
                ReferenceEquals(track, owner) && TopLevel.GetTopLevel(bar) == window)
                bar.SetColour(picked);
        };
        source.Load(channel);
    }
}
