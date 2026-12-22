using Avalonia.Controls;
using Ludork.Services;
using System.Text.Json.Nodes;

namespace Ludork.Controls;

public sealed partial class ParticleEditor
{
    private void addDistortion(StackPanel panel, JsonObject owner)
    {
        JsonObject settings = owner["distortion"] as JsonObject ?? new JsonObject();
        CheckBox enabled = new()
        {
            Content = LocaleService.Get("PARTICLE_DISTORTION_ENABLED"),
            IsChecked = ParticleAssetSchema.UsesDistortion(owner),
        };
        panel.Children.Add(enabled);
        StackPanel fields = new() { Spacing = 6, IsVisible = enabled.IsChecked == true };
        panel.Children.Add(fields);
        enabled.IsCheckedChanged += (_, _) =>
        {
            fields.IsVisible = enabled.IsChecked == true;
            settings["enabled"] = fields.IsVisible;
            if (settings.Parent is null)
                owner["distortion"] = settings;
            commitFields(owner, "distortion");
        };

        ComboBox type = addChoice(fields, settings, "type", ParticleAssetSchema.DistortionTypes, "distortionType");
        StackPanel options = new() { Spacing = 6 };
        fields.Children.Add(options);
        void updateOptions()
        {
            options.Children.Clear();
            switch (JsonScalar.String(settings, "type", string.Empty))
            {
                case "texture":
                    addTexture(options, settings, distortion: true);
                    options.Children.Add(hint("PARTICLE_DISTORTION_TEXTURE_HINT"));
                    break;
                case "noise":
                    addNumber(options, settings, "noiseScale", 2, 0.001, label: "distortionNoiseScale");
                    addNumber(options, settings, "noiseSpeed", 1);
                    break;
            }
        }
        type.SelectionChanged += (_, _) => updateOptions();
        updateOptions();
        addNumber(fields, settings, "strength", 4, label: "distortionStrength");
        addVector(fields, settings, "axisScale", [1, 1]);
        addBool(fields, settings, "followRotation", true);
        addBool(fields, settings, "distortionOnly", false);
        addText(fields, settings, "strengthParameter");
        fields.Children.Add(hint("PARTICLE_DISTORTION_HINT"));
    }
}
