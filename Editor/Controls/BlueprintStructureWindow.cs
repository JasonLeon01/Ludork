using Ludork.Models;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Input;
using Avalonia.Layout;
using Ludork.Services;
using Ludork.Views.Utils;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Controls;

internal sealed class BlueprintStructureWindow : Window
{
    private readonly BlueprintVariableForm variableForm;
    private readonly JsonObject value;
    private bool hasEdits;

    private BlueprintStructureWindow(
        string title,
        IReadOnlyList<BlueprintVariableField> fields,
        JsonNode? initialValue,
        string assetsDirectory,
        int cellSize,
        IGameVariableCatalog? gameVariables,
        bool readOnly,
        Func<JsonObject, IReadOnlyList<BlueprintVariableField>>? createFields,
        LuaEnumService? enums,
        ResourcePreviewContext? previews,
        LuaMetadataType? spriteInput)
    {
        Title = title;
        BlueprintVariableField? instances = fields.FirstOrDefault(field =>
            field.Name == "instances" && field.Type == InstancedSpriteFields.InstanceType + "[]");
        double contentHeight = instances is null ? Math.Max(200, fields.Count * 38 + 68) : fields.Count == 1 ? 410 : 540;
        Width = instances is null ? 520 : 780;
        Height = Math.Min(contentHeight, 640);
        MinWidth = instances is null ? 420 : 698;
        MinHeight = Math.Min(contentHeight, instances is null ? 640 : 410);
        WindowStartupLocation = WindowStartupLocation.CenterOwner;
        EditorWindowIcon.Apply(this);
        EditorLayoutService.AttachWindow(this, instances is null ? nameof(BlueprintStructureWindow)
            : fields.Count == 1 ? "SpriteInstanceList" : nameof(SpriteInstanceListEditor));

        value = initialValue is JsonObject record ? record.DeepClone().AsObject() : [];
        variableForm = new BlueprintVariableForm
        {
            AssetsDirectory = assetsDirectory,
            ProjectDirectory = Path.GetDirectoryName(assetsDirectory) ?? string.Empty,
            CellSize = cellSize,
            GameVariables = gameVariables,
            EnumService = enums,
            ResourcePreviews = previews,
            IsReadOnly = readOnly,
        };
        SpriteInstanceListEditor? list = instances is null ? null
            : new SpriteInstanceListEditor(instances, variableForm, value["texture"]);
        variableForm.ValueChanged += (_, args) =>
        {
            value[args.Name] = args.Value?.DeepClone();
            hasEdits = true;
            if (list is not null && args.Name == "texture")
                list.SetTexture(args.Value);
            if (list is not null && args.Name == "material")
            {
                value["materialParameters"] = new JsonObject();
                BlueprintVariableField parameters = variableForm.Fields.Single(field => field.Name == "materialParameters");
                parameters.Value = new JsonObject();
                parameters.DisplayValue = null;
                variableForm.RefreshEditors();
            }
            if (args.RequiresRefresh && createFields is not null)
                variableForm.SetFields(createFields(value));
        };
        variableForm.SetFields(createFields?.Invoke(value) ?? fields.Where(field => field != instances));
        Closed += (_, _) =>
        {
            list?.Dispose();
            variableForm.Dispose();
        };

        ScrollViewer scroll = new()
        {
            Content = list is null ? variableForm : new StackPanel { Spacing = 12, Children = { variableForm, list } },
            AllowAutoHide = list is null,
            HorizontalScrollBarVisibility = ScrollBarVisibility.Auto,
            VerticalScrollBarVisibility = ScrollBarVisibility.Auto,
        };
        Button confirm = new()
        {
            Content = LocaleService.Get("CONFIRM"),
            IsEnabled = !readOnly,
        };
        confirm.Click += async (_, _) =>
        {
            if (list?.HasChanges == true)
            {
                value["instances"] = list.Snapshot();
                hasEdits = true;
            }
            if (spriteInput is not null && previews is not null)
            {
                bool array = spriteInput.Kind == LuaMetadataTypeKind.List;
                JsonNode? input = array ? value["instances"] : hasEdits ? value : initialValue ?? value;
                string? error = InstancedSpriteValidation.NodeInputError(previews.Data.Metadata, spriteInput,
                    input, string.Empty, array ? "instances" : "instance");
                if (error is not null)
                {
                    await AlertDialog.ShowAsync(this, LocaleService.Get("ERROR"), error);
                    return;
                }
            }
            else if (list is not null && previews is not null && hasEdits)
            {
                IReadOnlyList<string> errors = new InstancedSpriteValidation(previews.Data)
                    .Validate(value, InstancedSpriteFields.Name);
                if (errors.Count > 0)
                {
                    await AlertDialog.ShowAsync(this, LocaleService.Get("ERROR"), string.Join(Environment.NewLine, errors));
                    return;
                }
            }
            Close((hasEdits || initialValue is null) && !JsonNode.DeepEquals(initialValue, value) ? value : null);
        };
        Button cancel = new() { Content = LocaleService.Get("CANCEL") };
        cancel.Click += (_, _) => Close(null);
        StackPanel actions = new()
        {
            Orientation = Orientation.Horizontal,
            HorizontalAlignment = HorizontalAlignment.Right,
            Spacing = 8,
            Children = { confirm, cancel },
        };
        Grid layout = new()
        {
            Margin = new Thickness(10),
            RowDefinitions = new RowDefinitions("*,Auto"),
            RowSpacing = 8,
        };
        layout.Children.Add(scroll);
        Grid.SetRow(actions, 1);
        layout.Children.Add(actions);
        Content = layout;
        KeyDown += (_, args) =>
        {
            if (args.Key != Key.Escape)
                return;
            Close(null);
            args.Handled = true;
        };
    }

    public static System.Threading.Tasks.Task<JsonObject?> ShowAsync(
        Window owner,
        string title,
        IReadOnlyList<BlueprintVariableField> fields,
        JsonNode? initialValue,
        string assetsDirectory,
        int cellSize,
        IGameVariableCatalog? gameVariables,
        bool readOnly,
        Func<JsonObject, IReadOnlyList<BlueprintVariableField>>? createFields = null,
        LuaEnumService? enums = null,
        ResourcePreviewContext? previews = null,
        LuaMetadataType? spriteInput = null)
    {
        BlueprintStructureWindow window = new(
            title,
            fields,
            initialValue,
            assetsDirectory,
            cellSize,
            gameVariables,
            readOnly,
            createFields,
            enums, previews, spriteInput);
        return window.ShowDialog<JsonObject?>(owner);
    }
}
