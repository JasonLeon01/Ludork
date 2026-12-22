using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Media;
using Ludork.Services;
using Ludork.Views.Utils;
using System;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Controls;

public sealed partial class ParticleEditor
{
    private void buildProperties()
    {
        properties.Children.Clear();
        module("PARTICLE_SYSTEM", system =>
        {
            addText(system, data, "name");
            addNumber(system, data, "simulationRate", 60, 1, 240, 1);
            addNumber(system, data, "seed", 1, 0, 16777215, 1);
        }, true);
        if (soundTrack is JsonObject sound)
        {
            showSoundTrack(sound);
            return;
        }
        if (track is not JsonObject current)
        {
            properties.Children.Add(new TextBlock { Text = LocaleService.Get("PARTICLE_NO_TRACK"), TextWrapping = TextWrapping.Wrap });
            curveHost.Content = null;
            return;
        }
        bool child = current["subEmitter"] is JsonObject;
        JsonObject? ribbon = current["ribbon"] as JsonObject;
        bool trail = ParticleAssetSchema.IsTrail(current);
        module("PARTICLE_MAIN", main =>
        {
            addText(main, current, "name");
            addBool(main, current, "enabled", true);
            addRendererType(main, current);
            if (!child)
            {
                if (ribbon is null)
                    addChoice(main, current, "mode", ["emission", "resident"]);
                addNumber(main, current, "duration", 2, 0.001, 3600);
                addNumber(main, current, "delay", 0, 0, 3600);
                addBool(main, current, "loop", true);
                if (ribbon is not null)
                    return;
                addBool(main, current, "prewarm", false);
                int largestChild = childTracks(current).Select(item => (int)JsonScalar.Number(item["subEmitter"]?["count"], 1)).DefaultIfEmpty(1).Max();
                addNumber(main, current, "capacity", 1024, 1, ParticleAssetSchema.MaximumCapacity / Math.Max(1, largestChild), 1);
            }
            addVector(main, current, "lifetime", [1, 2], 0.001, 3600);
        }, true);
        if (ribbon is not null)
            module("PARTICLE_RIBBON", panel => addRibbon(panel, ribbon, trail), true);
        else
            module("PARTICLE_SUB_EMITTER", panel => addSubEmitter(panel, current), child);
        if (!child && ribbon is null)
            module("PARTICLE_EMISSION", emission =>
            {
                if (JsonScalar.String(current, "mode", "emission") == "resident")
                    addNumber(emission, current, "count", 32, 0, JsonScalar.Number(current, "capacity", 1024), 1);
                else
                {
                    addNumber(emission, current, "rate", 30, 0, 100000);
                    addNumber(emission, current, "distanceRate", 0, 0, 100000);
                    addBursts(emission, current);
                }
            }, true);
        module("PARTICLE_PARAMETERS", parameters =>
        {
            addText(parameters, current, "colourParameter");
            addText(parameters, current, "sizeParameter");
            if (ParticleAssetSchema.UsesEmission(current))
                addText(parameters, current, "emissionParameter");
            parameters.Children.Add(hint("PARTICLE_PARAMETERS_HINT"));
        });
        if (ribbon is null)
            addSpriteMotion(current);
        module("PARTICLE_COLOUR", colour => addColourFields(colour, current), true);
        if (ribbon is null)
            addSpriteForces(current);
        module("PARTICLE_RENDERER", renderer =>
        {
            addTexture(renderer, current);
            addChoice(renderer, current, "blend", ParticleAssetSchema.Blends);
            addNumber(renderer, current, "sortOrder", 0, int.MinValue, int.MaxValue, 1);
            renderer.Children.Add(hint("PARTICLE_SORT_HINT"));
            if (ribbon is null)
                addStretch(renderer, current);
        }, true);
        module("PARTICLE_DISTORTION", fields => addDistortion(fields, current));
        if (ribbon is null)
            addSpriteSheet(current);
        module("PARTICLE_TRANSFORM", transform =>
        {
            if (!trail)
                addChoice(transform, current, "space", ["local", "world"]);
            addChoice(transform, current, "scaleMode", ["hierarchy", "local", "shape"]);
            addVector(transform, current, "offset", [0, 0]);
            if (!trail)
                addNumber(transform, current, "rotationOffset", 0);
            addVector(transform, current, "scale", [1, 1]);
        });
        showCurves(current);
    }

    private void addSpriteMotion(JsonObject current)
    {
        module("PARTICLE_SHAPE", shape =>
        {
            addChoice(shape, current, "shape", ["point", "line", "rectangle", "disk", "ring"]);
            addVector(shape, current, "extent", [32, 32], 0);
            addNumber(shape, current, "radius", 16, 0);
            addNumber(shape, current, "innerRadius", 8, 0);
            addNumber(shape, current, "direction", -90, -360, 360);
            addNumber(shape, current, "spread", 30, 0, 360);
        }, true);
        module("PARTICLE_INITIAL", initial =>
        {
            addVector(initial, current, "speed", [20, 40]);
            addVector(initial, current, "sizeMin", [8, 8], 0);
            addVector(initial, current, "sizeMax", [16, 16], 0);
            addVector(initial, current, "rotation", [0, 360]);
            addVector(initial, current, "angularVelocity", [0, 0]);
        }, true);
    }

    private void addSpriteForces(JsonObject current)
    {
        module("PARTICLE_FORCES", forces =>
        {
            addVector(forces, current, "gravity", [0, 0]);
            addNumber(forces, current, "radialAcceleration", 0);
            addNumber(forces, current, "tangentialAcceleration", 0);
            addNumber(forces, current, "damping", 0, 0);
            addForceFields(forces, current);
        });
    }

    private void addStretch(StackPanel renderer, JsonObject current)
    {
        ComboBox alignment = addChoice(renderer, current, "alignment", ParticleAssetSchema.Alignments);
        StackPanel stretch = new() { Spacing = 6 };
        NumericUpDown factor = addNumber(stretch, current, "stretchFactor", 0, 0, increment: 0.01);
        NumericUpDown limit = addNumber(stretch, current, "maxStretch", 0, 0);
        TextBlock warning = hint("PARTICLE_STRETCH_WARNING");
        stretch.Children.Add(warning);
        renderer.Children.Add(stretch);
        void updateStretch()
        {
            stretch.IsEnabled = alignment.SelectedIndex > 0;
            warning.IsVisible = factor.Value > 0 && limit.Value == 0;
        }
        alignment.SelectionChanged += (_, _) => updateStretch();
        factor.ValueChanged += (_, _) => updateStretch();
        limit.ValueChanged += (_, _) => updateStretch();
        updateStretch();
    }

    private void addSpriteSheet(JsonObject current)
    {
        module("PARTICLE_SHEET", sheet =>
        {
            addNumber(sheet, current, "columns", 1, 1, 4096, 1);
            addNumber(sheet, current, "rows", 1, 1, 4096, 1);
            addNumber(sheet, current, "frameCount", 1, 1, 16777216, 1);
            ComboBox frameMode = addChoice(sheet, current, "frameMode", ParticleAssetSchema.FrameModes);
            NumericUpDown frameRate = addNumber(sheet, current, "frameRate", 0, 0, 1000);
            frameRate.IsEnabled = frameMode.SelectedIndex == 0;
            frameMode.SelectionChanged += (_, _) => frameRate.IsEnabled = frameMode.SelectedIndex == 0;
            addBool(sheet, current, "frameBlend", false);
            addBool(sheet, current, "randomStartFrame", false);
            addBool(sheet, current, "frameLoop", true);
        });
    }

    private void showCurves(JsonObject current)
    {
        string? previous = (curveHost.Content as ParticleCurveEditor)?.Channel;
        curveHost.Content = new ParticleCurveEditor(gameData, current, commitCurve, previous);
    }

    private static TextBlock hint(string key) => new()
    {
        Text = LocaleService.Get(key), MaxWidth = 272, TextWrapping = TextWrapping.Wrap,
        HorizontalAlignment = HorizontalAlignment.Left, Foreground = EditorTheme.Brush("TextMuted"),
    };

    private void module(string label, Action<StackPanel> populate, bool expanded = false)
    {
        properties.Children.Add(createExpander(label, () =>
        {
            StackPanel fields = new() { Spacing = 6, Margin = new Thickness(6) };
            populate(fields);
            return fields;
        }, expanded));
    }

    private static Expander createExpander(string label, Func<Control> createContent, bool expanded = false)
    {
        Expander expander = new()
        {
            Header = LocaleService.Get(label), IsExpanded = expanded,
            HorizontalAlignment = HorizontalAlignment.Stretch, HorizontalContentAlignment = HorizontalAlignment.Stretch,
        };
        Control? content = null;
        bool attached = false;
        bool pending = false;
        void prepareContent()
        {
            if (!attached || !expander.IsExpanded || pending || content is not null)
                return;
            pending = true;
            Avalonia.Threading.Dispatcher.UIThread.Post(() =>
            {
                pending = false;
                if (!attached || !expander.IsExpanded)
                    return;
                content ??= createContent();
                expander.Content = content;
            }, Avalonia.Threading.DispatcherPriority.Background);
        }
        expander.AttachedToVisualTree += (_, _) =>
        {
            attached = true;
            prepareContent();
        };
        expander.DetachedFromVisualTree += (_, _) => attached = false;
        expander.PropertyChanged += (_, args) =>
        {
            if (args.Property != Expander.IsExpandedProperty)
                return;
            if (expander.IsExpanded)
            {
                expander.Content = content;
                prepareContent();
            }
            else
                expander.Content = null;
        };
        EditorLayoutService.BindExpander(expander, "ParticleEditor." + label);
        return expander;
    }

    private static void field(StackPanel parent, string key, Control input)
    {
        StackPanel row = new() { Spacing = 3 };
        row.Children.Add(new TextBlock { Text = LocaleService.Get("PARTICLE_FIELD_" + key.ToUpperInvariant()), Foreground = EditorTheme.Brush("TextMuted") });
        row.Children.Add(input);
        parent.Children.Add(row);
    }

    private void addText(StackPanel parent, JsonObject owner, string property)
    {
        JsonObject[] children = property == "name" && ReferenceEquals(owner, track) ? childTracks(owner) : [];
        TextBox box = EditorInputs.CreateEditableTextBox(JsonScalar.String(owner, property, string.Empty));
        HistoryMergeBehavior.Attach(box, gameData);
        box.TextChanged += (_, _) =>
        {
            string value = box.Text ?? string.Empty;
            if (value == JsonScalar.String(owner, property, string.Empty) || !ReferenceEquals(owner.Root, data))
                return;
            owner[property] = value;
            if (children.Length > 0)
                renameParent(owner, children, value);
            else
                commitFields(owner, property);
        };
        box.LostFocus += (_, _) =>
        {
            if (property == "name" && ReferenceEquals(owner, track ?? soundTrack))
                refreshLabels();
        };
        field(parent, property, box);
    }

    private NumericUpDown addNumber(StackPanel parent, JsonObject owner, string property, double fallback,
        double minimum = -1000000, double maximum = 1000000, double increment = 0.1, string? label = null)
    {
        NumericUpDown box = numeric(JsonScalar.Number(owner, property, fallback), minimum, maximum, increment);
        HistoryMergeBehavior.Attach(box, gameData);
        box.ValueChanged += (_, _) =>
        {
            if (box.Value is not decimal value)
                return;
            owner[property] = increment == 1 ? JsonValue.Create((int)value) : JsonValue.Create((double)value);
            if (property == "capacity" && JsonScalar.Number(owner, "count", 32) > (double)value)
                owner["count"] = (int)value;
            if (property is "columns" or "rows")
            {
                int frames = (int)(JsonScalar.Number(owner, "columns", 1) * JsonScalar.Number(owner, "rows", 1));
                if (JsonScalar.Number(owner, "frameCount", 1) > frames)
                    owner["frameCount"] = frames;
            }
            if (property is "capacity" or "columns" or "rows")
                commitFields(owner, property, "count", "frameCount");
            else
                commitFields(owner, property);
        };
        field(parent, label ?? property, box);
        return box;
    }

    private void addVector(StackPanel parent, JsonObject owner, string property, double[] fallback,
        double minimum = -1000000, double maximum = 1000000, double increment = 0.1,
        ResourcePreview? region = null)
    {
        Grid row = new()
        {
            ColumnDefinitions = new ColumnDefinitions(region is null ? "*,*" : "Auto,Auto,*,*"),
            RowDefinitions = new RowDefinitions(string.Join(',', Enumerable.Repeat("Auto", (fallback.Length + 1) / 2))),
            ColumnSpacing = 4,
            RowSpacing = 4,
        };
        if (region is not null)
        {
            Grid.SetRowSpan(region, 2);
            row.Children.Add(region);
            string[] rowLabels = [LocaleService.Get("PARTICLE_RECT_POSITION"), LocaleService.Get("PARTICLE_RECT_SIZE")];
            for (int index = 0; index < rowLabels.Length; index++)
            {
                TextBlock label = new() { Text = rowLabels[index], VerticalAlignment = VerticalAlignment.Center };
                Grid.SetColumn(label, 1);
                Grid.SetRow(label, index);
                row.Children.Add(label);
            }
        }
        JsonArray source = owner[property] as JsonArray ?? ParticleAssetSchema.Array(fallback);
        for (int index = 0; index < fallback.Length; index++)
        {
            int component = index;
            NumericUpDown box = numeric(index < source.Count ? JsonScalar.Number(source[index], fallback[index]) : fallback[index], minimum, maximum, increment);
            HistoryMergeBehavior.Attach(box, gameData);
            box.ValueChanged += (_, _) =>
            {
                if (box.Value is not decimal value)
                    return;
                JsonArray values = owner[property] as JsonArray ?? ParticleAssetSchema.Array(fallback);
                values[component] = increment == 1 ? JsonValue.Create((int)value) : JsonValue.Create((double)value);
                if (owner[property] is null)
                    owner[property] = values;
                region?.SetRegion(JsonScalar.String(owner, "texture", string.Empty), values, zeroIsFull: true);
                commitFields(owner, property);
            };
            Grid.SetColumn(box, index % 2 + (region is null ? 0 : 2));
            Grid.SetRow(box, index / 2);
            row.Children.Add(box);
        }
        field(parent, property, row);
    }

    private static NumericUpDown numeric(double value, double minimum, double maximum, double increment)
    {
        return EditorInputs.CreateNumericUpDown((decimal)Math.Clamp(double.IsFinite(value) ? value : 0, minimum, maximum),
            (decimal)minimum, (decimal)maximum, (decimal)increment);
    }

    private void addBool(StackPanel parent, JsonObject owner, string property, bool fallback)
    {
        CheckBox box = new() { Content = LocaleService.Get("PARTICLE_FIELD_" + property.ToUpperInvariant()), IsChecked = owner[property]?.GetValue<bool>() ?? fallback };
        box.IsCheckedChanged += (_, _) =>
        {
            owner[property] = box.IsChecked == true;
            commitFields(owner, property);
            if (property == "enabled")
                refreshLabels();
        };
        parent.Children.Add(box);
    }

    private ComboBox addChoice(StackPanel parent, JsonObject owner, string property, string[] choices, string? label = null)
    {
        ComboBox box = new() { ItemsSource = choices.Select(choice => LocaleService.Get("PARTICLE_OPTION_" + choice.ToUpperInvariant())).ToArray(),
            SelectedIndex = Math.Max(0, Array.IndexOf(choices, JsonScalar.String(owner, property, choices[0]))), HorizontalAlignment = HorizontalAlignment.Stretch };
        box.SelectionChanged += (_, _) =>
        {
            if (box.SelectedIndex < 0)
                return;
            owner[property] = choices[box.SelectedIndex];
            commitFields(owner, property);
            if (property == "mode")
                buildProperties();
        };
        field(parent, label ?? property, box);
        return box;
    }

    private void addColour(StackPanel parent, JsonObject owner, string property)
    {
        parent.Children.Add(createExpander("PARTICLE_FIELD_" + property.ToUpperInvariant(), () =>
        {
            JsonArray colour = owner[property] as JsonArray ?? ParticleAssetSchema.Array(255, 255, 255, 255);
            LudorkColourPicker picker = new(Color.FromArgb((byte)JsonScalar.Number(colour[3], 255),
                (byte)JsonScalar.Number(colour[0], 255), (byte)JsonScalar.Number(colour[1], 255), (byte)JsonScalar.Number(colour[2], 255)));
            picker.ColourChanged += (_, _) =>
            {
                Color value = picker.Color;
                owner[property] = ParticleAssetSchema.Array(value.R, value.G, value.B, value.A);
                commitFields(owner, property);
            };
            return picker;
        }));
    }

    private AssetFileEditor imagePicker(string current, Func<string, bool> set, string title, bool preview = true) =>
        new(null, gameData, current, null, FileSelectorDialog.FilesFilter(MediaFileTypes.ParticleTexturePatterns), set,
            title: LocaleService.Get(title), browseLabel: LocaleService.Get("PARTICLE_BROWSE"), showPreview: preview);

    private void addTexture(StackPanel parent, JsonObject owner, bool distortion = false)
    {
        ResourcePreview? region = distortion ? null : new(gameData, ResourcePreview.Kind.Region, thumbnailOnly: true);
        string current = JsonScalar.String(owner, "texture", string.Empty);
        region?.SetRegion(current, owner["textureRect"], zeroIsFull: true);
        AssetFileEditor texture = imagePicker(current, path =>
        {
            if (!ReferenceEquals(owner, distortion ? track?["distortion"] : track))
                return false;
            owner["texture"] = path;
            region?.SetRegion(path, owner["textureRect"], zeroIsFull: true);
            commitFields(owner, "texture");
            return true;
        }, distortion ? "PARTICLE_SELECT_DISTORTION_TEXTURE" : "PARTICLE_SELECT_TEXTURE");
        field(parent, distortion ? "distortionTexture" : "texture", texture);
        if (region is not null)
            addVector(parent, owner, "textureRect", [0, 0, 0, 0], 0, 16384, 1, region);
    }

    private void addBursts(StackPanel parent, JsonObject owner)
    {
        parent.Children.Add(createExpander("PARTICLE_BURSTS", () =>
        {
            StackPanel entries = new() { Spacing = 8 };
            if (owner["bursts"] is JsonArray bursts)
            {
                foreach (JsonObject burst in bursts.OfType<JsonObject>().ToArray())
                {
                    StackPanel fields = new() { Spacing = 4 };
                    addNumber(fields, burst, "time", 0, 0, 3600);
                    addNumber(fields, burst, "count", 16, 0, 1000000, 1);
                    addNumber(fields, burst, "cycles", 1, 1, 10000, 1);
                    addNumber(fields, burst, "interval", 0, 0, 3600);
                    fields.Children.Add(button("PARTICLE_REMOVE_BURST", () => { bursts.Remove(burst); commit(); buildProperties(); }));
                    entries.Children.Add(new Border { Child = fields, Padding = new Thickness(6), BorderThickness = new Thickness(1), BorderBrush = Brushes.DimGray });
                }
            }
            entries.Children.Add(button("PARTICLE_ADD_BURST", () =>
            {
                if (owner["bursts"] is not JsonArray)
                    owner["bursts"] = new JsonArray();
                ((JsonArray)owner["bursts"]!).Add(new JsonObject { ["time"] = 0, ["count"] = 16, ["cycles"] = 1, ["interval"] = 0 });
                commit();
                buildProperties();
            }));
            return entries;
        }));
    }
}
