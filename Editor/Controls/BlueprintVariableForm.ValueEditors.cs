using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Media;
using Ludork.Models;
using Ludork.Services;
using Ludork.Views.Utils;
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text.Json;
using System.Text.Json.Nodes;

namespace Ludork.Controls;

public sealed partial class BlueprintVariableForm
{
    private Control createBoolEditor(JsonNode? value, Action<JsonNode?, bool> changed)
    {
        CheckBox box = new()
        {
            IsChecked = JsonScalar.Bool(value),
            HorizontalAlignment = HorizontalAlignment.Left,
            VerticalAlignment = VerticalAlignment.Center,
        };
        box.IsCheckedChanged += (_, _) => changed(JsonValue.Create(box.IsChecked == true), false);
        return box;
    }

    private Control createInstanceVariableEditor(
        BlueprintVariableField field,
        JsonNode? value,
        Action<JsonNode?, bool> changed,
        IReadOnlySet<string>? excludedNames)
    {
        HashSet<string> allowedTypes = getInstanceVariableTypeFilter(field);
        IEnumerable<GameVariableDefinition> definitions = gameVariables?.Variables
            ?? Array.Empty<GameVariableDefinition>();
        IEnumerable<string> names = definitions
            .Where(definition => allowedTypes.Count == 0
                || allowedTypes.Contains(getGameVariableMetadataType(definition.Type)))
            .Select(definition => definition.Name)
            .Where(name => excludedNames is null || !excludedNames.Contains(name))
            .OrderBy(name => name, StringComparer.Ordinal);
        SearchableListPicker picker = new()
        {
            ItemsSource = names,
            PlaceholderText = LocaleService.Get("SELECT_GAME_VARIABLE"),
            SelectedValue = JsonScalar.TryGetString(value, out string current) ? current : string.Empty,
        };
        picker.SelectionChanged += (_, _) =>
        {
            string selected = picker.SelectedValue;
            if (JsonScalar.TryGetString(value, out string previous)
                && string.Equals(previous, selected, StringComparison.Ordinal))
            {
                return;
            }
            value = JsonValue.Create(selected);
            changed((value)?.DeepClone(), true);
        };
        return picker;
    }

    private Control createIntegerEditor(JsonNode? value, Action<JsonNode?, bool> changed)
    {
        NumericUpDown box = EditorInputs.CreateNumericUpDown(
            getDecimal(value),
            long.MinValue,
            long.MaxValue,
            1);
        box.FormatString = "0";
        attachHistory(box);
        decimal? displayed = box.Value;
        box.ValueChanged += (_, _) =>
        {
            if (displayed == box.Value)
                return;
            displayed = box.Value;
            if (applyingFieldValues)
                return;
            changed(JsonValue.Create(decimal.ToInt64(box.Value ?? 0)), false);
        };
        registerNumberValueUpdater(box, true, long.MaxValue);
        return box;
    }

    private Control createFloatEditor(JsonNode? value, Action<JsonNode?, bool> changed)
    {
        return createFloatingPointEditor(value, double.MaxValue, changed);
    }

    private Control createFloatingPointEditor(JsonNode? value, double limit, Action<JsonNode?, bool> changed)
    {
        double number = JsonScalar.NumberFromText(value);
        decimal displayedNumber = getDecimal(value);
        if (double.IsFinite(number) && decimal.ToDouble(displayedNumber) == number)
        {
            NumericUpDown box = EditorInputs.CreateNumericUpDown(displayedNumber, decimal.MinValue, decimal.MaxValue, 0.1m);
            box.FormatString = "G";
            attachHistory(box);
            decimal? displayed = box.Value;
            box.ValueChanged += (_, _) =>
            {
                if (displayed == box.Value)
                    return;
                displayed = box.Value;
                if (applyingFieldValues)
                    return;
                double next = decimal.ToDouble(box.Value ?? 0);
                if (Math.Abs(next) <= limit)
                    changed(JsonValue.Create(next), false);
            };
            registerNumberValueUpdater(box, false, limit, true);
            return box;
        }
        TextBox input = EditorInputs.CreateEditableTextBox(getText(value));
        input.HorizontalAlignment = HorizontalAlignment.Stretch;
        IBrush? normalBorder = input.BorderBrush;
        attachHistory(input);
        input.PropertyChanged += (_, args) =>
        {
            if (args.Property != TextBox.TextProperty)
                return;
            if (!double.TryParse(input.Text, NumberStyles.Float, CultureInfo.InvariantCulture, out double next)
                || !double.IsFinite(next) || Math.Abs(next) > limit)
            {
                input.BorderBrush = EditorTheme.Brush("Error");
                setTransientInput(input, true);
                return;
            }
            input.BorderBrush = normalBorder;
            setTransientInput(input, false);
            changed(JsonValue.Create(next), false);
        };
        return input;
    }

    private TextBox createTextEditor(
        JsonNode? value,
        bool emptyAsNull,
        Action<JsonNode?, bool> changed)
    {
        TextBox box = EditorInputs.CreateEditableTextBox(getText(value));
        if (emptyAsNull)
            box.PlaceholderText = "null";
        box.HorizontalAlignment = HorizontalAlignment.Stretch;
        attachHistory(box);
        box.PropertyChanged += (_, args) =>
        {
            if (args.Property != TextBox.TextProperty)
                return;
            string text = box.Text ?? string.Empty;
            changed(emptyAsNull && string.IsNullOrWhiteSpace(text) ? null : JsonValue.Create(text), false);
        };
        return box;
    }

    private Control createAnyEditor(JsonNode? value, Action<JsonNode?, bool> changed)
    {
        TextBox box = EditorInputs.CreateEditableTextBox(value is null ? "null" : getText(value));
        box.HorizontalAlignment = HorizontalAlignment.Stretch;
        box.LostFocus += (_, _) => changed(parseAnyValue(box.Text ?? string.Empty), false);
        attachHistory(box);
        box.PropertyChanged += (_, args) =>
        {
            if (args.Property != TextBox.TextProperty)
                return;
            changed(JsonValue.Create(box.Text ?? string.Empty), false);
        };
        return box;
    }

    private static JsonNode? parseAnyValue(string text)
    {
        try
        {
            JsonNode? parsed = JsonNode.Parse(text);
            if (parsed is JsonValue scalar
                && scalar.TryGetValue(out string? _))
            {
                return JsonValue.Create(text);
            }
            return parsed;
        }
        catch (JsonException)
        {
            return JsonValue.Create(text);
        }
    }

    private Control createJsonTableEditor(JsonNode? value, Action<JsonNode?, bool> changed)
    {
        string text = value is null
            ? "null"
            : value is JsonArray array
                ? array.ToJsonString()
                : "[]";
        TextBox box = EditorInputs.CreateEditableTextBox(text);
        box.HorizontalAlignment = HorizontalAlignment.Stretch;
        box.MinWidth = 220;
        IBrush? normalBorder = box.BorderBrush;
        attachHistory(box);
        box.PropertyChanged += (_, args) =>
        {
            if (args.Property != TextBox.TextProperty)
                return;
            string current = box.Text ?? string.Empty;
            try
            {
                JsonNode? parsed = JsonNode.Parse(current);
                if (parsed is not null and not JsonArray)
                {
                    box.BorderBrush = EditorTheme.Brush("Error");
                    setTransientInput(box, true);
                    return;
                }
                box.BorderBrush = normalBorder;
                setTransientInput(box, false);
                changed(parsed, false);
            }
            catch (JsonException)
            {
                box.BorderBrush = EditorTheme.Brush("Error");
                setTransientInput(box, true);
            }
        };
        return box;
    }

    private Control createOptionEditor(
        IReadOnlyList<BlueprintVariableOption> sourceOptions,
        JsonNode? value,
        Action<JsonNode?, bool> changed)
    {
        List<BlueprintVariableOption> options = sourceOptions.Select(option => option.Clone()).ToList();
        BlueprintVariableOption? selected = options.FirstOrDefault(option => valuesSemanticallyEqual(option.Value, value));
        if (selected is null && value is not null)
        {
            selected = new BlueprintVariableOption(getText(value), value);
            options.Insert(0, selected);
        }
        ComboBox box = new()
        {
            ItemsSource = options,
            SelectedItem = selected,
            HorizontalAlignment = HorizontalAlignment.Stretch,
            MinWidth = 180,
        };
        box.SelectionChanged += (_, _) =>
        {
            if (box.SelectedItem is BlueprintVariableOption option && !JsonNode.DeepEquals(value, option.Value))
            {
                value = (option.Value)?.DeepClone();
                changed((value)?.DeepClone(), false);
            }
        };
        return box;
    }

    private Control createVectorEditor(
        JsonNode? value,
        VectorSpec spec,
        Action<JsonNode?, bool> changed)
    {
        JsonArray source = flattenArray(value);
        Grid grid = new()
        {
            ColumnSpacing = 4,
            HorizontalAlignment = HorizontalAlignment.Stretch,
        };
        for (int index = 0; index < spec.Count; index++)
        {
            int componentIndex = index;
            grid.ColumnDefinitions.Add(new ColumnDefinition(GridLength.Star));
            JsonNode? component = index < source.Count ? source[index] : null;
            void setComponent(JsonNode? next, bool refresh)
            {
                if (applyingFieldValues)
                    return;
                if (componentIndex < source.Count && JsonNode.DeepEquals(source[componentIndex], next))
                    return;
                while (source.Count < spec.Count)
                    source.Add(0);
                source[componentIndex] = (next)?.DeepClone();
                changed(source.DeepClone(), refresh);
            }
            Control editor;
            if (spec.IsInteger)
            {
                NumericUpDown box = EditorInputs.CreateNumericUpDown(getDecimal(component), spec.Minimum, spec.Maximum, 1);
                box.FormatString = "0";
                attachHistory(box);
                decimal? displayed = box.Value;
                box.ValueChanged += (_, _) =>
                {
                    if (displayed == box.Value)
                        return;
                    displayed = box.Value;
                    if (applyingFieldValues)
                        return;
                    setComponent(JsonValue.Create(decimal.ToInt64(box.Value ?? 0)), false);
                };
                registerNumberValueUpdater(box, true, double.MaxValue);
                editor = box;
            }
            else
            {
                editor = createFloatingPointEditor(component, float.MaxValue, setComponent);
            }
            Grid.SetColumn(editor, index);
            grid.Children.Add(editor);
        }
        bool canUpdate(JsonNode? next, bool mixed)
        {
            if (mixed || next is not JsonArray array || array.Count != spec.Count)
                return false;
            for (int index = 0; index < spec.Count; index++)
                if (!valueEditorUpdaters.TryGetValue(grid.Children[index], out ValueEditorUpdater? updater)
                    || !updater.CanUpdate(array[index], false))
                    return false;
            return true;
        }
        void update(JsonNode? next, bool mixed)
        {
            source = (JsonArray)next!.DeepClone();
            for (int index = 0; index < spec.Count; index++)
                valueEditorUpdaters[grid.Children[index]].Update(source[index], false);
        }
        valueEditorUpdaters[grid] = new(canUpdate, update);
        return grid;
    }

    private Control createIntRectEditor(JsonNode? value, Action<JsonNode?, bool> changed)
    {
        RectRangeSelection initial = parseRect(value, new RectRangeSelection(0, 0, CellSize, CellSize));
        Grid grid = new()
        {
            ColumnDefinitions = new ColumnDefinitions("Auto,Auto,Auto,Auto"),
            ColumnSpacing = 4,
            HorizontalAlignment = HorizontalAlignment.Left,
        };
        int[] numbers = [initial.X, initial.Y, initial.Width, initial.Height];
        List<NumericUpDown> boxes = [];
        for (int index = 0; index < numbers.Length; index++)
        {
            NumericUpDown box = EditorInputs.CreateNumericUpDown(
                numbers[index],
                int.MinValue,
                int.MaxValue,
                1,
                stretch: false);
            box.FormatString = "0";
            attachHistory(box);
            boxes.Add(box);
            Grid.SetColumn(box, index);
            grid.Children.Add(box);
        }
        foreach (NumericUpDown box in boxes)
        {
            decimal? displayed = box.Value;
            box.ValueChanged += (_, _) =>
            {
                if (displayed == box.Value)
                    return;
                displayed = box.Value;
                RectRangeSelection result = new(
                    decimal.ToInt32(boxes[0].Value ?? 0),
                    decimal.ToInt32(boxes[1].Value ?? 0),
                    decimal.ToInt32(boxes[2].Value ?? 0),
                    decimal.ToInt32(boxes[3].Value ?? 0));
                changed(rectToJson(result), false);
            };
        }
        return grid;
    }

    private Control createProgressEditor(
        BlueprintVariableField field,
        JsonNode? value,
        Action<JsonNode?, bool> changed)
    {
        BlueprintVariableRange range = getProgressRange(field);
        bool returnInteger = isIntegerType(getTypeName(field), value)
            && isWhole(range.Minimum)
            && isWhole(range.Maximum)
            && isWhole(range.Step);
        BlueprintProgressEditor editor = new(value, range, returnInteger);
        attachHistory(editor.NumberInput);
        editor.ValueChanged += (_, args) => changed(args.Value, false);
        return editor;
    }

    private Control createColourEditor(JsonNode? value, Action<JsonNode?, bool> changed)
    {
        Color initial = parseColour(value);
        BlueprintColourSwatch swatch = new(initial);
        swatch.Click += async (_, _) =>
        {
            Window? owner = TopLevel.GetTopLevel(this) as Window;
            if (owner is null)
                return;
            using IDisposable interaction = BeginInteraction();
            Color? result = await ColourPickerWindow.ShowAsync(owner, swatch.Colour);
            if (result is not Color colour)
                return;
            swatch.Colour = colour;
            changed(new JsonArray(colour.R, colour.G, colour.B, colour.A), false);
        };
        return swatch;
    }

    private Control createPathEditor(
        BlueprintVariableField field,
        JsonNode? value,
        string assetSubdirectory,
        Action<JsonNode?, bool> changed)
    {
        string currentPath = getText(value);
        string? root = getMetadataString(field, "PathRoot");
        bool projectRoot = string.Equals(root, "Project", StringComparison.OrdinalIgnoreCase);
        bool dataRoot = string.Equals(root, "Data", StringComparison.OrdinalIgnoreCase);
        bool material = dataRoot && (assetSubdirectory == GameDataPath.Materials
            || assetSubdirectory.StartsWith(GameDataPath.Materials + "/", StringComparison.Ordinal));
        TextBox box = EditorInputs.CreateReadOnlyTextBox();
        ResourcePreview? preview = ResourcePreviews is not null && !projectRoot && (!dataRoot || material)
            ? new ResourcePreview(ResourcePreviews, box, material
                ? ResourcePreview.Kind.Material : ResourcePreview.Kind.Asset)
            : null;
        void displayPath(string path)
        {
            currentPath = path;
            if (preview is null)
                box.Text = currentPath;
            else
                preview.SetReference(currentPath);
        }
        displayPath(currentPath);
        if (field.IsMixedValue)
            box.PlaceholderText = LocaleService.Get("MULTIPLE_CHOICES");
        CheckBox? fromTileset = null;
        bool updatingTileset = false;
        bool tilesetBrowse = false;
        bool actorTexture = isActorCharacterTexture(field, assetSubdirectory);
        Button browse = new()
        {
            Content = "...",
            Width = 24,
            MinWidth = 24,
            Padding = new Thickness(0),
        };
        browse.Click += async (_, _) =>
        {
            Window? owner = TopLevel.GetTopLevel(this) as Window;
            if (owner is null)
                return;
            string directory = assetSubdirectory;
            if (actorTexture && browseActorTileset(currentPath, tilesetBrowse))
                directory = ActorTilesetTextureRoot;
            string baseDirectory;
            if (projectRoot)
            {
                baseDirectory = getSafeDirectory(ProjectDirectory, directory);
            }
            else if (dataRoot)
            {
                if (!GameDataPath.TryResolveSelectionDirectory(getProjectDirectory(), directory, out baseDirectory))
                    return;
            }
            else if (!tryResolveAssetDirectory(directory,
                         out baseDirectory))
            {
                return;
            }
            if (material && ResourcePreviews is not null)
            {
                using IDisposable selection = BeginInteraction();
                string? chosen = await FileSelectorDialog.SelectMaterialAsync(
                    owner, ResourcePreviews.Data, currentPath, baseDirectory);
                if (chosen is not null && !disposed && TopLevel.GetTopLevel(box) == owner)
                {
                    displayPath(chosen);
                    changed(JsonValue.Create(chosen), false);
                }
                return;
            }
            if (!(currentAssetPaths?.DirectoryExists(baseDirectory) ?? Directory.Exists(baseDirectory)))
            {
                if (dataRoot)
                    return;
                string fallback = projectRoot ? ProjectDirectory : AssetsDirectory;
                baseDirectory = Directory.Exists(fallback) ? fallback : Environment.CurrentDirectory;
            }
            string? pathFilter = getMetadataString(field, "PathFilter");
            string current = currentPath;
            string? initialFilePath;
            if (projectRoot)
            {
                initialFilePath = string.IsNullOrWhiteSpace(current)
                    ? null
                    : Path.Combine(baseDirectory, current);
            }
            else if (dataRoot)
            {
                initialFilePath = GameDataPath.IsCanonical(current, directory)
                    && GameDataPath.TryResolveExistingFile(getProjectDirectory(), current, out string resolvedData)
                    ? resolvedData
                    : null;
            }
            else
            {
                initialFilePath = GameAssetPath.TryToProjectFile(getProjectDirectory(), current,
                    out string resolvedCurrent)
                    ? resolvedCurrent
                    : null;
            }
            using IDisposable interaction = BeginInteraction();
            string? selected = await FileSelectorDialog.ShowAsync(
                owner,
                baseDirectory,
                string.IsNullOrWhiteSpace(pathFilter)
                    ? FileSelectorDialog.AllFilesFilter(star: true)
                    : FileSelectorDialog.FilesFilter(pathFilter),
                initialFilePath: initialFilePath,
                allowEmpty: true);
            if (selected is null || disposed || TopLevel.GetTopLevel(box) != owner)
                return;
            string storedPath;
            if (selected.Length == 0)
                storedPath = string.Empty;
            else if (projectRoot)
            {
                try
                {
                    storedPath = Path.GetRelativePath(baseDirectory, selected).Replace('\\', '/');
                }
                catch (ArgumentException)
                {
                    return;
                }
            }
            else if (dataRoot)
            {
                if (!GameDataPath.TryFromProjectFile(getProjectDirectory(), selected, out storedPath)
                    || !GameDataPath.IsCanonical(storedPath, directory))
                    return;
            }
            else if (!tryGetAssetReference(selected,
                         out storedPath))
            {
                return;
            }
            box.PlaceholderText = null;
            displayPath(storedPath);
            tilesetBrowse = false;
            syncTilesetCheck(storedPath);
            changed(JsonValue.Create(storedPath), false);
        };
        void syncTilesetCheck(string path)
        {
            if (fromTileset is null)
                return;
            updatingTileset = true;
            fromTileset.IsChecked = isTilesetTexturePath(path);
            updatingTileset = false;
        }
        if (actorTexture)
        {
            fromTileset = new CheckBox
            {
                Content = LocaleService.Get("ACTOR_TEXTURE_FROM_TILESET"),
                IsChecked = isTilesetTexturePath(currentPath),
                VerticalAlignment = VerticalAlignment.Center,
            };
            fromTileset.IsCheckedChanged += (_, _) =>
            {
                if (updatingTileset)
                    return;
                string current = currentPath;
                bool check = fromTileset.IsChecked == true;
                string? next = check
                    ? replaceTextureRoot(current, ActorCharacterTextureRoot, ActorTilesetTextureRoot)
                    : replaceTextureRoot(current, ActorTilesetTextureRoot, ActorCharacterTextureRoot);
                if (next is null)
                {
                    if (field.IsMixedValue && string.IsNullOrEmpty(current))
                    {
                        tilesetBrowse = check;
                        return;
                    }
                    syncTilesetCheck(current);
                    tilesetBrowse = false;
                    return;
                }
                tilesetBrowse = false;
                box.PlaceholderText = null;
                displayPath(next);
                changed(JsonValue.Create(next), false);
            };
        }
        Control? action = ComponentName is not null && field.Name == "material" && !material
            ? null : PathActionFactory?.Invoke(new BlueprintVariableEditorRequest(field, value, changed));
        StackPanel buttons = new()
        {
            Orientation = Orientation.Horizontal,
            Spacing = 4,
        };
        if (action is not null)
        {
            void updateActionVisibility()
            {
                action.IsVisible = browse.IsEffectivelyEnabled && string.IsNullOrWhiteSpace(currentPath);
            }
            browse.PropertyChanged += (_, args) =>
            {
                if (args.Property == IsEffectivelyEnabledProperty)
                    updateActionVisibility();
            };
            box.TextChanged += (_, _) => updateActionVisibility();
            updateActionVisibility();
            buttons.Children.Add(action);
        }
        buttons.Children.Add(browse);
        if (fromTileset is not null)
            buttons.Children.Add(fromTileset);
        Grid grid = new()
        {
            ColumnDefinitions = new ColumnDefinitions("*,Auto"),
            ColumnSpacing = 4,
        };
        grid.Children.Add((Control?)preview ?? box);
        Grid.SetColumn(buttons, 1);
        grid.Children.Add(buttons);
        return grid;
    }

    private ProjectAssetPaths? currentAssetPaths => ResourcePreviews?.Data.AssetPaths ?? HistoryGameData?.AssetPaths
        ?? ProjectWindowContext.Find(this)?.GameData.AssetPaths;

    private bool tryResolveAssetDirectory(string? reference, out string directory)
    {
        return currentAssetPaths is ProjectAssetPaths paths
            ? paths.TryResolveSelectionDirectory(reference, out directory)
            : GameAssetPath.TryResolveSelectionDirectory(getProjectDirectory(), reference, out directory);
    }

    private bool tryResolveAsset(string value, out string path)
    {
        return currentAssetPaths is ProjectAssetPaths paths
            ? paths.TryResolveAsset(value, out path)
            : GameAssetPath.TryResolveExistingFile(getProjectDirectory(), value, out path);
    }

    private bool tryGetAssetReference(string path, out string value)
    {
        return currentAssetPaths is ProjectAssetPaths paths
            ? paths.TryFromProjectFile(path, out value)
            : GameAssetPath.TryFromProjectFile(getProjectDirectory(), path, out value);
    }

    private Control createRectRangeEditor(
        BlueprintVariableField field,
        JsonNode? value,
        Action<JsonNode?, bool> changed)
    {
        RectRangeSelection initial = parseRect(value, new RectRangeSelection(0, 0, CellSize, CellSize));
        string source = getRectSourceField(field)!;
        bool optional = UseWholeTextureDefault || ResourcePreviews?.CanClearRegion == true;
        RectRangeSelection? selection = (optional && value is null) || (UseWholeTextureDefault && initial == default)
            ? null : initial;
        TextBox box = EditorInputs.CreateReadOnlyTextBox();
        ResourcePreview? preview = ResourcePreviews is null ? null
            : new ResourcePreview(ResourcePreviews, box, ResourcePreview.Kind.Region);
        Button browse = new()
        {
            Content = "...",
            Width = 24,
            MinWidth = 24,
            Padding = new Thickness(0),
        };
        Button? clear = optional ? new Button { Content = "×", Width = 24, Padding = new Thickness(0) } : null;
        RectRangeSelection? displayRect()
        {
            if (!UseWholeTextureDefault || selection is not { } region || region.Width >= 0 && region.Height >= 0)
                return selection;
            return new RectRangeSelection(region.X + Math.Min(0, region.Width), region.Y + Math.Min(0, region.Height),
                Math.Abs(region.Width), Math.Abs(region.Height));
        }
        void updateRegion(string name)
        {
            if (name != source)
                return;
            string texture = getText(values.GetValueOrDefault(source));
            box.Text = selection is { } selected ? formatRect(selected)
                : LocaleService.Get(UseWholeTextureDefault ? "SPRITE_INSTANCE_WHOLE_TEXTURE" : "REFERENCE_NONE");
            bool mixed = field.IsMixedValue || fields.Any(item => item.Name == source && item.IsMixedValue);
            preview?.SetReference(mixed ? string.Empty : texture, displayRect());
            if (clear is not null)
                clear.IsEnabled = selection.HasValue;
            if (preview is not null)
                browse.IsEnabled = texture.Length != 0;
        }
        updateRegion(source);
        if (preview is not null)
        {
            preview.AttachedToVisualTree += (_, _) =>
            {
                sourceChanged += updateRegion;
                updateRegion(source);
            };
            preview.DetachedFromVisualTree += (_, _) => sourceChanged -= updateRegion;
        }
        browse.Click += async (_, _) =>
        {
            string relativePath = getText(values.GetValueOrDefault(source));
            if (relativePath.Length == 0 || !tryResolveAsset(relativePath, out string imagePath))
            {
                return;
            }
            Window? owner = TopLevel.GetTopLevel(this) as Window;
            if (owner is null)
                return;
            using IDisposable interaction = BeginInteraction();
            RectRangeSelection? result = await RectRangeWindow.ShowAsync(
                owner,
                imagePath,
                displayRect() ?? (UseWholeTextureDefault ? new RectRangeSelection(0, 0, CellSize, CellSize) : initial),
                UseWholeTextureDefault || ResourcePreviews?.IsNode == true ? 1 : Math.Max(1, CellSize / 2));
            if (result is not RectRangeSelection rect || disposed || TopLevel.GetTopLevel(box) != owner
                || getText(values.GetValueOrDefault(source)) != relativePath)
                return;
            if (UseWholeTextureDefault && (rect.Width <= 0 || rect.Height <= 0))
                return;
            selection = rect;
            field.IsMixedValue = false;
            updateRegion(source);
            changed(rectToJson(rect), true);
        };
        Grid grid = new()
        {
            ColumnDefinitions = new ColumnDefinitions(clear is null ? "*,Auto" : "*,Auto,Auto"),
            ColumnSpacing = 4,
        };
        grid.Children.Add((Control?)preview ?? box);
        Grid.SetColumn(browse, 1);
        grid.Children.Add(browse);
        if (clear is not null)
        {
            Grid.SetColumn(clear, 2);
            ToolTip.SetTip(clear, LocaleService.Get("CLEAR"));
            clear.Click += (_, _) =>
            {
                selection = null;
                updateRegion(source);
                changed(UseWholeTextureDefault ? rectToJson(default) : null, true);
            };
            grid.Children.Add(clear);
        }
        return grid;
    }

    private string getProjectDirectory()
    {
        return string.IsNullOrWhiteSpace(ProjectDirectory)
            ? Path.GetDirectoryName(AssetsDirectory) ?? string.Empty
            : ProjectDirectory;
    }

    private static string getSafeDirectory(string rootDirectory, string subdirectory)
    {
        string root = string.IsNullOrWhiteSpace(rootDirectory)
            ? Environment.CurrentDirectory
            : Path.GetFullPath(rootDirectory);
        string normalized = subdirectory.Replace('\\', '/').Trim('/');
        if (string.IsNullOrWhiteSpace(normalized) || normalized == ".")
            return root;
        string candidate = Path.GetFullPath(Path.Combine(root, normalized));
        return EditorPathSandbox.IsSameOrChildPath(root, candidate) ? candidate : root;
    }

    private const string ActorCharacterTextureRoot = "/Game/Assets/Characters";
    private const string ActorTilesetTextureRoot = "/Game/Assets/Tilesets";

    private static bool isActorCharacterTexture(BlueprintVariableField field, string assetSubdirectory)
    {
        return string.Equals(field.Name, "texturePath", StringComparison.Ordinal)
            && string.Equals(assetSubdirectory, ActorCharacterTextureRoot, StringComparison.Ordinal);
    }

    private static bool isTilesetTexturePath(string path)
    {
        return hasTextureRoot(path, ActorTilesetTextureRoot);
    }

    private static bool browseActorTileset(string? path, bool tilesetBrowse)
    {
        string current = path ?? string.Empty;
        return isTilesetTexturePath(current)
            || tilesetBrowse && string.IsNullOrEmpty(current);
    }

    private static bool hasTextureRoot(string path, string root)
    {
        return string.Equals(path, root, StringComparison.Ordinal)
            || path.StartsWith(root + "/", StringComparison.Ordinal);
    }

    private static string? replaceTextureRoot(string path, string from, string to)
    {
        if (string.Equals(path, from, StringComparison.Ordinal))
            return to;
        if (!path.StartsWith(from + "/", StringComparison.Ordinal))
            return null;
        return to + path[from.Length..];
    }
}
