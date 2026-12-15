using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Threading;
using Ludork.Models;
using Ludork.Plugin.Abstractions;
using Ludork.Services;
using Ludork.Views.Utils;
using MoonSharp.Interpreter;
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text.Json.Nodes;
using System.Threading.Tasks;

namespace Ludork.Controls;

public sealed class ConfigDictPanel : Border
{
    private readonly Window owner;
    private readonly ProjectDataStore gameData;
    private readonly string fileName;
    private JsonObject data;
    private readonly EditorDocument? resourceDocument;
    private bool attached;
    private bool refreshPending;
    private readonly Dictionary<JsonObject, string> fieldNames = [];
    private readonly StackPanel content = new() { Spacing = 8 };

    public ConfigDictPanel(Window owner, ProjectDataStore gameData, string fileName, JsonObject data)
    {
        this.owner = owner;
        this.gameData = gameData;
        this.fileName = fileName;
        this.data = data;
        resourceDocument = gameData.GetDocument("Configs", fileName);
        Background = EditorTheme.Brush("Surface");
        BorderBrush = EditorTheme.Brush("BorderSubtle");
        BorderThickness = new Thickness(1);
        CornerRadius = new CornerRadius(6);
        Padding = new Thickness(8);
        Child = content;
        HistoryMergeBehavior.AttachBoundary(owner, gameData);
        rebuild();
    }

    protected override void OnAttachedToVisualTree(VisualTreeAttachmentEventArgs args)
    {
        base.OnAttachedToVisualTree(args);
        attached = true;
        if (resourceDocument is not null)
            resourceDocument.Changed += onDocumentChanged;
        onDocumentChanged(this, EventArgs.Empty);
    }

    protected override void OnDetachedFromVisualTree(VisualTreeAttachmentEventArgs args)
    {
        attached = false;
        if (resourceDocument is not null)
            resourceDocument.Changed -= onDocumentChanged;
        base.OnDetachedFromVisualTree(args);
    }

    private void onDocumentChanged(object? sender, EventArgs args)
    {
        if (refreshPending)
            return;
        refreshPending = true;
        Dispatcher.UIThread.Post(() =>
        {
            refreshPending = false;
            if (!attached || resourceDocument?.Data is not JsonObject current || JsonNode.DeepEquals(current, data))
                return;
            data = current;
            rebuild();
        });
    }

    private string fieldLabel(string name) =>
        DisplayNameService.Resolve(DisplayNameKind.Label, $"Configs/{fileName}.{name}", gameData.ProjectPath, name);

    private void rebuild()
    {
        content.Children.Clear();
        fieldNames.Clear();
        content.Children.Add(new DocumentStatusPresenter(gameData, "Configs", fileName));

        Grid form = new()
        {
            ColumnDefinitions = new ColumnDefinitions("Auto,8,*"),
            RowDefinitions = new RowDefinitions(),
            RowSpacing = 8,
        };
        int row = 0;
        foreach (KeyValuePair<string, JsonNode?> entry in data)
        {
            if (!ConfigDataService.CanEditConfigField(fileName, entry.Key)
                || entry.Value is not JsonObject value)
                continue;
            fieldNames[value] = entry.Key;
            (string type, int? length) = parseType(value["type"]?.GetValue<string>() ?? string.Empty);
            string baseType = type;
            if (length is null && baseType.EndsWith("[]", StringComparison.Ordinal))
                baseType = baseType[..^2];
            bool isArray = length is not null || type.EndsWith("[]", StringComparison.Ordinal);
            form.RowDefinitions.Add(new RowDefinition(GridLength.Auto));
            TextBlock label = new()
            {
                Text = fieldLabel(entry.Key),
                VerticalAlignment = isArray ? VerticalAlignment.Top : VerticalAlignment.Center,
                Margin = isArray ? new Thickness(0, 4, 0, 0) : default,
            };
            Grid.SetColumn(label, 0);
            Grid.SetRow(label, row);
            form.Children.Add(label);
            Control editor = value["nullable"]?.GetValue<bool>() == true
                ? createNullableEditor(baseType, length, isArray, value)
                : isArray ? createArrayEditor(baseType, length, value) : createSingleEditor(baseType, value);
            Grid.SetColumn(editor, 2);
            Grid.SetRow(editor, row);
            form.Children.Add(editor);
            row += 1;
        }
        content.Children.Add(form);
    }

    private Control createNullableEditor(string type, int? length, bool isArray, JsonObject value)
    {
        ContentControl input = new() { HorizontalContentAlignment = HorizontalAlignment.Stretch };
        CheckBox useDefault = new()
        {
            Content = LocaleService.Get("CONFIG_USE_DEFAULT"),
            VerticalAlignment = VerticalAlignment.Top,
        };
        TextBlock diagnostic = new()
        {
            Foreground = EditorTheme.Brush("Error"),
            TextWrapping = TextWrapping.Wrap,
            IsVisible = false,
        };
        Grid row = new() { ColumnDefinitions = new ColumnDefinitions("*,Auto"), ColumnSpacing = 12 };
        row.Children.Add(input);
        Grid.SetColumn(useDefault, 1);
        row.Children.Add(useDefault);
        bool refreshing = false;
        void refresh()
        {
            refreshing = true;
            bool isDefault = value["value"] is null;
            useDefault.IsChecked = isDefault;
            input.IsVisible = !isDefault;
            input.Content = isDefault ? null
                : isArray ? createArrayEditor(type, length, value)
                : createSingleEditor(type, value, () =>
                {
                    if (value["value"] is null)
                        refresh();
                });
            refreshing = false;
        }
        useDefault.IsCheckedChanged += (_, _) =>
        {
            if (refreshing)
                return;
            diagnostic.IsVisible = false;
            JsonNode? next = null;
            if (useDefault.IsChecked != true)
            {
                try
                {
                    next = ConfigScriptDefaultService.Read(gameData.ProjectPath, gameData.Enums, value);
                }
                catch (Exception exception) when (exception is IOException or InvalidDataException or UnauthorizedAccessException
                    or InterpreterException or InvalidOperationException or ArgumentException)
                {
                    diagnostic.Text = fieldLabel(fieldNames[value]) + ": " + exception.Message;
                    diagnostic.IsVisible = true;
                    refresh();
                    return;
                }
            }
            gameData.BreakHistoryGesture();
            updateValue(value, next);
            refresh();
        };
        refresh();
        return new StackPanel { Spacing = 3, Children = { row, diagnostic } };
    }

    private Control createSingleEditor(string type, JsonObject value, Action? changed = null)
    {
        if (value["enum"]?.GetValue<string>() is { Length: > 0 } enumModule)
            return new EnumValueEditor(() => gameData.Enums.Read(enumModule), value["value"], next => updateValue(value, next));
        if (type == "bool")
        {
            CheckBox edit = new() { IsChecked = value["value"]?.GetValue<bool>() ?? false };
            edit.IsCheckedChanged += (_, _) => updateValue(value, JsonValue.Create(edit.IsChecked == true));
            return edit;
        }
        if (type == "file")
            return createFileEditor(value, value["value"]?.GetValue<string>() ?? string.Empty, null, null, false, null);
        if (isNumericType(type))
        {
            NumericUpDown edit = createNumericUpDown(type, value["value"]);
            if (type == "float" && value["nullable"]?.GetValue<bool>() == true)
                edit.FormatString = "0.############################";
            HistoryMergeBehavior.Attach(edit, gameData);
            edit.ValueChanged += (_, _) =>
            {
                updateScalar(type, edit.Value, value);
                changed?.Invoke();
            };
            return edit;
        }
        TextBox text = createTextBox(value["value"]);
        HistoryMergeBehavior.Attach(text, gameData);
        text.TextChanged += (_, _) => updateScalar(text.Text, value);
        return text;
    }

    private Control createArrayEditor(string type, int? length, JsonObject value)
    {
        JsonArray values = getValues(value);
        if (length is int fixedLength)
        {
            while (values.Count < fixedLength)
                values.Add(defaultValue(type));
            while (values.Count > fixedLength)
                values.RemoveAt(values.Count - 1);
            value["value"] = values;
            if (isNumericType(type))
                return createFixedNumericRow(type, value, values);
        }

        StackPanel rows = new() { Spacing = 6 };
        void refreshRows()
        {
            rows.Children.Clear();
            for (int index = 0; index < values.Count; index++)
                rows.Children.Add(createArrayRow(type, value, values, index, length is null, refreshRows));
            if (length is null)
            {
                Button add = new()
                {
                    Content = "+",
                    HorizontalAlignment = HorizontalAlignment.Stretch,
                };
                add.Click += (_, _) =>
                {
                    JsonNode next = defaultValue(type);
                    if (!gameData.Configs.InsertConfigArrayValue(fileName, fieldNames[value], values.Count, next))
                        return;
                    values.Add(next);
                    value["value"] = values;
                    refreshRows();
                };
                rows.Children.Add(add);
            }
        }
        refreshRows();
        return rows;
    }

    private Control createFixedNumericRow(string type, JsonObject value, JsonArray values)
    {
        Grid row = new()
        {
            ColumnDefinitions = new ColumnDefinitions(string.Join(",", Enumerable.Repeat("*", values.Count))),
            ColumnSpacing = 6,
        };
        for (int index = 0; index < values.Count; index++)
        {
            int captured = index;
            NumericUpDown edit = createNumericUpDown(type, values[index]);
            HistoryMergeBehavior.Attach(edit, gameData);
            edit.ValueChanged += (_, _) =>
            {
                JsonNode? next = toJsonNumber(type, edit.Value);
                if (next is null || JsonNode.DeepEquals(values[captured], next))
                    return;
                updateArrayValue(value, values, captured, next);
            };
            Grid.SetColumn(edit, index);
            row.Children.Add(edit);
        }
        return row;
    }

    private Control createArrayRow(
        string type,
        JsonObject value,
        JsonArray values,
        int index,
        bool variableLength,
        Action refreshRows)
    {
        void removeAt()
        {
            if (!gameData.Configs.RemoveConfigArrayValue(fileName, fieldNames[value], index))
                return;
            values.RemoveAt(index);
            value["value"] = values;
            refreshRows();
        }

        if (type == "file")
            return createFileEditor(
                value,
                values[index]?.GetValue<string>() ?? string.Empty,
                values,
                index,
                variableLength,
                variableLength ? removeAt : null);

        Grid row = new() { ColumnDefinitions = new ColumnDefinitions("*,Auto"), ColumnSpacing = 6 };
        Control editor = createArrayValueEditor(type, value, values, index);
        Grid.SetColumn(editor, 0);
        row.Children.Add(editor);
        if (variableLength)
        {
            Button remove = createMinusButton();
            remove.Click += (_, _) => removeAt();
            Grid.SetColumn(remove, 1);
            row.Children.Add(remove);
        }
        return row;
    }

    private Control createArrayValueEditor(string type, JsonObject value, JsonArray values, int index)
    {
        if (isNumericType(type))
        {
            NumericUpDown edit = createNumericUpDown(type, values[index]);
            HistoryMergeBehavior.Attach(edit, gameData);
            edit.ValueChanged += (_, _) =>
            {
                JsonNode? next = toJsonNumber(type, edit.Value);
                if (next is null || JsonNode.DeepEquals(values[index], next))
                    return;
                updateArrayValue(value, values, index, next);
            };
            return edit;
        }

        TextBox editText = createTextBox(values[index]);
        HistoryMergeBehavior.Attach(editText, gameData);
        editText.TextChanged += (_, _) =>
        {
            JsonNode next = JsonValue.Create(editText.Text ?? string.Empty)!;
            if (JsonNode.DeepEquals(values[index], next))
                return;
            updateArrayValue(value, values, index, next);
        };
        return editText;
    }

    private Control createFileEditor(
        JsonObject value,
        string initialValue,
        JsonArray? values,
        int? index,
        bool showRemove,
        Action? onRemove)
    {
        Grid row = new()
        {
            ColumnDefinitions = new ColumnDefinitions(showRemove ? "*,Auto,Auto" : "*,Auto"),
            ColumnSpacing = 6,
        };
        bool player = fileName == "System" && fieldNames[value] == "startPlayerBlueprint" && values is null;
        IReadOnlyList<string> extensions = getExtensions(value["ext"]);
        bool asset = isGameAssetFile(value)
            && (extensions.Count == 0 || extensions.Any(ext => FileSelectorDialog.IsImage(ext) || MediaFileThumbnail.CanLoad(ext)));
        string currentPath = initialValue;
        TextBox edit = EditorInputs.CreateReadOnlyTextBox(initialValue);
        ResourcePreview? preview = player || asset
            ? new ResourcePreview(new ResourcePreviewContext(gameData), edit,
                player ? ResourcePreview.Kind.Actor : ResourcePreview.Kind.Asset)
            : null;
        void displayPath(string path)
        {
            currentPath = path;
            preview?.SetReference(player ? BlueprintReference.ToReference(path) : path);
            if (preview is null || player)
                edit.Text = path;
        }
        displayPath(initialValue);
        Button browse = new() { Content = "..." };
        browse.Click += async (_, _) =>
        {
            if (fileName == "System" && fieldNames[value] == "startMap" && values is null)
            {
                MapTargetPickerResult? target = await MapTargetPickerWindow.ShowPositionAsync(
                    owner, gameData, currentPath, data["startPos"]?["value"], requirePosition: true);
                if (target?.Position is not JsonArray position
                    || !gameData.Configs.UpdateStartMap(target.RuntimePath, position))
                {
                    return;
                }
                if (resourceDocument?.Data is JsonObject current)
                    data = current;
                rebuild();
                return;
            }
            string? selected = await selectFileName(value, currentPath, extensions);
            if (selected is null || selected == currentPath || TopLevel.GetTopLevel(row) != owner)
                return;
            if (values is not null && index is int targetIndex)
            {
                if (!updateArrayValue(value, values, targetIndex, JsonValue.Create(selected)))
                    return;
            }
            else
            {
                if (!gameData.Configs.UpdateConfigValue(fileName, fieldNames[value], JsonValue.Create(selected)))
                    return;
                value["value"] = selected;
            }
            displayPath(selected);
        };
        row.Children.Add((Control?)preview ?? edit);
        if (showRemove)
        {
            Button remove = createMinusButton();
            remove.Click += (_, _) => onRemove!();
            Grid.SetColumn(remove, 2);
            row.Children.Add(remove);
        }
        Grid.SetColumn(browse, 1);
        row.Children.Add(browse);
        return row;
    }

    private static Button createMinusButton() => new()
    {
        Content = "-",
        Foreground = EditorTheme.Brush("Error"),
    };

    private async Task<string?> selectFileName(JsonObject value, string current, IReadOnlyList<string> extensions)
    {
        string root = getFileRoot(value);
        if (gameData.Worlds.MapPathPolicy.IsMapsRoot(root))
            return await MapTargetPickerWindow.ShowPathAsync(owner, gameData, current);
        string filterStr = extensions.Count == 0
            ? FileSelectorDialog.AllFilesFilter(star: true)
            : FileSelectorDialog.FilesFilter(extensions.Select(e => "*" + e).ToArray());
        bool gameAsset = isGameAssetFile(value);
        string? initialFilePath = gameAsset
            ? GameAssetPath.TryToProjectFile(gameData.ProjectPath, current,
                out string resolvedCurrent)
                ? resolvedCurrent
                : null
            : string.IsNullOrWhiteSpace(current)
                ? null
                : Path.Combine(root, current);
        string? path = await FileSelectorDialog.ShowAsync(
            owner,
            root,
            filterStr,
            initialFilePath: initialFilePath,
            allowEmpty: true);
        if (string.IsNullOrEmpty(path)) return path;
        string fileName = Path.GetFileName(path);
        if (extensions.Count != 0
            && !extensions.Any(e => fileName.EndsWith(e, StringComparison.OrdinalIgnoreCase)))
            return null;
        if (gameAsset)
        {
            return gameData.AssetPaths.TryFromProjectFile(path,
                out string assetPath)
                ? assetPath
                : null;
        }
        return Path.GetRelativePath(root, path).Replace('\\', '/');
    }

    private string getFileRoot(JsonObject value)
    {
        if (isGameAssetFile(value))
        {
            string? assetBase = value["base"]?.GetValue<string>();
            return gameData.AssetPaths.TryResolveBaseHint(assetBase,
                out string directory)
                ? directory
                : Path.Combine(gameData.ProjectPath, "Assets");
        }
        string root = value["root"]?.GetValue<string>() is { Length: > 0 } rootKey
            ? Path.Combine(gameData.ProjectPath, rootKey.Trim())
            : Path.Combine(gameData.ProjectPath, "Assets");
        string? basePath = value["base"]?.GetValue<string>();
        return string.IsNullOrWhiteSpace(basePath) ? root : Path.Combine(root, basePath.Trim());
    }

    private static bool isGameAssetFile(JsonObject value)
    {
        string? root = value["root"]?.GetValue<string>();
        return string.IsNullOrWhiteSpace(root)
            || string.Equals(root, "Assets", StringComparison.Ordinal);
    }

    private void updateScalar(string type, decimal? number, JsonObject value)
    {
        JsonNode? next = toJsonNumber(type, number);
        if (next is null && value["nullable"]?.GetValue<bool>() != true)
            return;
        updateValue(value, next);
    }

    private void updateScalar(string? text, JsonObject value)
    {
        JsonNode next = JsonValue.Create(text ?? string.Empty)!;
        updateValue(value, next);
    }

    private void updateValue(JsonObject value, JsonNode? next)
    {
        if (JsonNode.DeepEquals(value["value"], next))
            return;
        if (!gameData.Configs.UpdateConfigValue(fileName, fieldNames[value], next))
            return;
        value["value"] = next;
    }

    private bool updateArrayValue(JsonObject value, JsonArray values, int index, JsonNode? next)
    {
        if (!gameData.Configs.UpdateConfigArrayValue(fileName, fieldNames[value], index, next))
            return false;
        values[index] = next?.DeepClone();
        value["value"] = values;
        return true;
    }

    private static NumericUpDown createNumericUpDown(string type, JsonNode? initialValue)
    {
        bool isInt = type == "int";
        NumericUpDown box = EditorInputs.CreateNumericUpDown(
            isInt ? getInt(initialValue) : JsonScalar.ToDecimal(JsonScalar.NumberFromText(initialValue)),
            isInt ? int.MinValue : (decimal)-999999999.0,
            isInt ? int.MaxValue : (decimal)999999999.0,
            isInt ? 1m : 0.1m);
        box.FormatString = isInt ? "0" : "0.##";
        box.ParsingNumberStyle = isInt ? NumberStyles.Integer : NumberStyles.Float;
        return box;
    }

    private static TextBox createTextBox(JsonNode? initialValue) =>
        EditorInputs.CreateEditableTextBox(initialValue?.ToString() ?? string.Empty);

    private static bool isNumericType(string type) => type is "int" or "float";

    private static JsonNode? toJsonNumber(string type, decimal? value)
    {
        if (value is null)
            return null;
        return type == "int"
            ? JsonValue.Create((int)Math.Round(value.Value, MidpointRounding.AwayFromZero))
            : JsonValue.Create((double)value.Value);
    }

    private static (string Type, int? Length) parseType(string type)
    {
        type = type.Trim();
        int open = type.IndexOf('[');
        int close = type.IndexOf(']');
        if (open < 0 || close <= open)
            return (type, null);
        string inner = type[(open + 1)..close];
        string baseType = type[..open];
        if (inner.Length == 0)
            return (baseType + "[]", null);
        return int.TryParse(inner, NumberStyles.Integer, CultureInfo.InvariantCulture, out int length)
            ? (baseType, Math.Max(0, length))
            : (type, null);
    }

    private static JsonArray getValues(JsonObject value)
    {
        if (value["value"] is JsonArray values)
            return values;
        JsonArray empty = new();
        value["value"] = empty;
        return empty;
    }

    private static JsonNode defaultValue(string type) => type switch
    {
        "bool" => JsonValue.Create(false)!,
        "int" => JsonValue.Create(0)!,
        "float" => JsonValue.Create(0.0)!,
        _ => JsonValue.Create(string.Empty)!,
    };

    private static int getInt(JsonNode? value) => int.TryParse(value?.ToString(), NumberStyles.Integer, CultureInfo.InvariantCulture, out int result) ? result : 0;

    private static IReadOnlyList<string> getExtensions(JsonNode? value)
    {
        if (value is JsonValue && value.GetValue<string>() is { Length: > 0 } extension)
            return [extension];
        if (value is not JsonArray values)
            return [];
        return values.Select(item => item?.GetValue<string>()).Where(item => !string.IsNullOrWhiteSpace(item)).Cast<string>().ToArray();
    }
}
