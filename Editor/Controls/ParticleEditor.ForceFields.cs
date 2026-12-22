using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Ludork.Services;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Controls;

public sealed partial class ParticleEditor
{
    private void addForceFields(StackPanel parent, JsonObject owner)
    {
        JsonArray fields = owner["forceFields"] as JsonArray ?? new JsonArray();
        StackPanel entries = new() { Spacing = 5 };
        parent.Children.Add(hint("PARTICLE_FORCE_HINT"));
        parent.Children.Add(entries);

        void changed(JsonObject? selected)
        {
            if (fields.Parent is null)
                owner["forceFields"] = fields;
            commitFields(owner, "forceFields");
            refresh(selected);
        }

        void refresh(JsonObject? selected)
        {
            entries.Children.Clear();
            int noiseCount = fields.OfType<JsonObject>().Count(item => ParticleAssetSchema.IsNoise(JsonScalar.String(item, "type", string.Empty)));
            bool available(string type) => !ParticleAssetSchema.IsNoise(type) || noiseCount < ParticleAssetSchema.MaximumNoiseFields;
            bool full = fields.Count >= ParticleAssetSchema.MaximumForceFields;
            MenuFlyout addMenu = new();
            foreach (string type in ParticleAssetSchema.ForceTypes)
            {
                MenuItem add = new() { Header = LocaleService.Get("PARTICLE_OPTION_" + type.ToUpperInvariant()), IsEnabled = available(type) };
                add.Click += (_, _) =>
                {
                    JsonObject created = new() { ["type"] = type, ["enabled"] = true };
                    fields.Add(created);
                    changed(created);
                };
                addMenu.Items.Add(add);
            }
            entries.Children.Add(new Button
            {
                Content = LocaleService.Get("PARTICLE_ADD_FORCE"), Flyout = addMenu,
                HorizontalAlignment = HorizontalAlignment.Stretch, IsEnabled = !full,
            });
            foreach (JsonObject item in fields.OfType<JsonObject>())
            {
                string type = JsonScalar.String(item, "type", "attraction");
                CheckBox enabled = new()
                {
                    IsChecked = JsonScalar.Bool(item["enabled"], true),
                    Content = $"{fields.IndexOf(item) + 1}. " + LocaleService.Get("PARTICLE_OPTION_" + type.ToUpperInvariant()),
                };
                enabled.IsCheckedChanged += (_, _) =>
                {
                    item["enabled"] = enabled.IsChecked == true;
                    commitFields(item, "enabled");
                };
                MenuItem duplicate = new() { Header = LocaleService.Get("PARTICLE_DUPLICATE_FORCE"), IsEnabled = !full && available(type) };
                duplicate.Click += (_, _) =>
                {
                    JsonObject copy = (JsonObject)item.DeepClone();
                    fields.Insert(fields.IndexOf(item) + 1, copy);
                    changed(copy);
                };
                MenuItem remove = new() { Header = LocaleService.Get("PARTICLE_REMOVE_FORCE") };
                remove.Click += (_, _) => { fields.Remove(item); changed(null); };
                StackPanel settings = new() { Spacing = 6, Margin = new Thickness(6) };
                string[] choices = ParticleAssetSchema.IsNoise(type) ? ParticleAssetSchema.ForceTypes
                    : ParticleAssetSchema.ForceTypes.Where(available).ToArray();
                ComboBox kind = addChoice(settings, item, "type", choices);
                kind.SelectionChanged += (_, _) => refresh(item);
                addForceSettings(settings, item, type);
                entries.Children.Add(new Expander
                {
                    Header = enabled, Content = settings, IsExpanded = ReferenceEquals(selected, item),
                    HorizontalAlignment = HorizontalAlignment.Stretch, HorizontalContentAlignment = HorizontalAlignment.Stretch,
                    ContextMenu = new ContextMenu { ItemsSource = new[] { duplicate, remove } },
                });
            }
        }

        refresh(null);
    }

    private void addForceSettings(StackPanel settings, JsonObject item, string type)
    {
        if (type == "sine")
        {
            addNumber(settings, item, "direction", 0);
            addNumber(settings, item, "amplitude", 0, 0);
            addNumber(settings, item, "frequency", 1, 0);
            addNumber(settings, item, "phase", 0);
            addBool(settings, item, "randomPhase", false);
            return;
        }
        addNumber(settings, item, "strength", 0);
        if (ParticleAssetSchema.IsNoise(type))
        {
            addNumber(settings, item, "noiseScale", 64, 0.001);
            addNumber(settings, item, "noiseSpeed", 1);
            return;
        }
        addChoice(settings, item, "targetSpace", ParticleAssetSchema.TargetSpaces);
        addVector(settings, item, "centre", [0, 0]);
        addText(settings, item, "targetParameter");
        addNumber(settings, item, "radius", 0, 0);
        addNumber(settings, item, "falloff", 1, 0);
        settings.Children.Add(hint("PARTICLE_TARGET_HINT"));
    }
}
