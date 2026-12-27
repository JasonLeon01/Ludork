using Ludork.Models;
using Avalonia;
using Avalonia.Controls;
using Ludork.Controls;
using Ludork.Services;
using System;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.Views.Utils;

public sealed class BlueprintNodeParameterEditorFactory
{
    private readonly ProjectDataStore gameData;
    public BlueprintNodeParameterEditorFactory(ProjectDataStore gameData)
    {
        this.gameData = gameData;
    }

    public Control? Create(
        BlueprintVariableEditorRequest request,
        Func<string, JsonNode?> getRawSiblingValue,
        Action<string, JsonNode?> setRawSiblingValue,
        Func<bool> isAlive)
    {
        return request.Field.EditorKind switch
        {
            BlueprintVariableEditorKind.MoveRoute => createMoveRouteEditor(request, isAlive),
            BlueprintVariableEditorKind.TransferPosition => createTransferPositionEditor(
                request,
                getRawSiblingValue,
                setRawSiblingValue,
                isAlive),
            BlueprintVariableEditorKind.BlueprintClass => CreateBlueprintClassEditor(gameData, request, isAlive),
            BlueprintVariableEditorKind.CommonFunction => createCommonFunctionEditor(request, isAlive),
            _ => null,
        };
    }

    private Control createMoveRouteEditor(BlueprintVariableEditorRequest request, Func<bool> isAlive)
    {
        JsonArray current = BlueprintNodeParameterValues.NormalizeRoute(request.Value);
        TextBox summary = EditorInputs.CreateReadOnlyTextBox(
            BlueprintNodeParameterValues.FormatRoute(current));
        Button editButton = new()
        {
            Content = LocaleService.Get("MOVE_ROUTE_EDIT"),
            MinHeight = EditorInputs.FieldMinHeight,
        };
        Grid editor = createSummaryEditor(summary, editButton);
        editButton.Click += async (_, _) =>
        {
            if (TopLevel.GetTopLevel(editor) is not Window owner)
                return;
            using IDisposable? interaction = BlueprintVariableForm.BeginInteraction(editor);
            JsonArray? selected = await MoveRouteEditWindow.ShowAsync(
                owner,
                gameData,
                current);
            if (selected is null || !isControlAlive(editor, isAlive))
                return;
            if (!JsonNode.DeepEquals(current, selected))
            {
                current = (JsonArray)selected.DeepClone();
                request.Commit(current, false);
            }
            summary.Text = BlueprintNodeParameterValues.FormatRoute(current);
        };
        return editor;
    }

    private Control createTransferPositionEditor(
        BlueprintVariableEditorRequest request,
        Func<string, JsonNode?> getRawSiblingValue,
        Action<string, JsonNode?> setRawSiblingValue,
        Func<bool> isAlive)
    {
        JsonArray? current = BlueprintNodeParameterValues.NormalizePosition(request.Value);
        TextBox summary = EditorInputs.CreateReadOnlyTextBox(
            BlueprintNodeParameterValues.FormatPosition(current));
        Button editButton = new()
        {
            Content = LocaleService.Get("TRANSFER_POS_EDIT"),
            MinHeight = EditorInputs.FieldMinHeight,
        };
        Grid editor = createSummaryEditor(summary, editButton);
        editButton.Click += async (_, _) =>
        {
            if (TopLevel.GetTopLevel(editor) is not Window owner)
                return;
            string relatedFieldName = request.Field.RelatedFieldName ?? string.Empty;
            JsonNode? rawMapValue = relatedFieldName.Length == 0
                ? null
                : getRawSiblingValue(relatedFieldName);
            string currentMapReference = JsonScalar.String(rawMapValue, string.Empty);
            using IDisposable? interaction = BlueprintVariableForm.BeginInteraction(editor);
            TransferPositionSelection? selected = await TransferPositionPickWindow.ShowAsync(
                owner,
                gameData,
                current,
                currentMapReference);
            if (selected is null || !isControlAlive(editor, isAlive))
                return;
            if (!JsonNode.DeepEquals(current, selected.Position))
            {
                current = selected.Position?.DeepClone() as JsonArray;
                request.Commit(current, false);
            }
            summary.Text = BlueprintNodeParameterValues.FormatPosition(current);
            if (relatedFieldName.Length == 0 || selected.MapKey.Length == 0)
                return;
            string resolvedPath = resolveMapPath(selected.MapKey);
            string currentPath = resolveMapPath(
                JsonScalar.String(getRawSiblingValue(relatedFieldName), string.Empty));
            if (resolvedPath.Length != 0
                && !string.Equals(resolvedPath, currentPath, StringComparison.Ordinal)
                && isControlAlive(editor, isAlive))
            {
                setRawSiblingValue(relatedFieldName, JsonValue.Create(resolvedPath));
            }
        };
        return editor;
    }

    internal static Control CreateBlueprintClassEditor(
        ProjectDataStore gameData,
        BlueprintVariableEditorRequest request,
        Func<bool> isAlive,
        bool allowEmpty = false)
    {
        string current = JsonScalar.String(request.Value, string.Empty);
        TextBox summary = EditorInputs.CreateReadOnlyTextBox(current);
        ResourcePreview? preview = request.ResourcePreviews is { } context
            ? new ResourcePreview(context, summary, ResourcePreview.Kind.Actor) : null;
        preview?.SetReference(current);
        Button browseButton = createBrowseButton();
        Grid editor = createSummaryEditor((Control?)preview ?? summary, browseButton);
        Button? clear = null;
        void setReference(string value)
        {
            current = value;
            if (preview is null)
                summary.Text = value;
            else
                preview.SetReference(value);
            if (clear is not null)
                clear.IsEnabled = value.Length != 0;
            request.Commit(JsonValue.Create(value), false);
        }
        if (allowEmpty)
        {
            clear = new Button
            {
                Content = "×",
                Width = 24,
                MinHeight = EditorInputs.FieldMinHeight,
                Padding = new Thickness(0),
                IsEnabled = current.Length != 0 || request.Field.IsMixedValue,
            };
            ToolTip.SetTip(clear, LocaleService.Get("CLEAR"));
            clear.Click += (_, _) => setReference(string.Empty);
            editor.ColumnDefinitions = new ColumnDefinitions("*,4,Auto,4,Auto");
            Grid.SetColumn(clear, 4);
            editor.Children.Add(clear);
        }
        browseButton.Click += async (_, _) =>
        {
            if (TopLevel.GetTopLevel(editor) is not Window owner)
                return;
            using IDisposable? interaction = BlueprintVariableForm.BeginInteraction(editor);
            string? selected = await BlueprintClassSelector.ShowAsync(
                owner,
                gameData,
                current,
                null,
                BlueprintClassSelectorMode.NodeParameter);
            if (string.IsNullOrWhiteSpace(selected)
                || !isControlAlive(editor, isAlive)
                || string.Equals(current, selected, StringComparison.Ordinal))
            {
                return;
            }
            setReference(selected);
        };
        return editor;
    }

    private Control createCommonFunctionEditor(
        BlueprintVariableEditorRequest request,
        Func<bool> isAlive)
    {
        string current = JsonScalar.String(request.Value, string.Empty);
        TextBox summary = EditorInputs.CreateReadOnlyTextBox(current);
        Button browseButton = createBrowseButton();
        Grid editor = createSummaryEditor(summary, browseButton);
        browseButton.Click += async (_, _) =>
        {
            if (TopLevel.GetTopLevel(editor) is not Window owner)
                return;
            using IDisposable? interaction = BlueprintVariableForm.BeginInteraction(editor);
            string? selected = await SearchSelectorDialog.ShowAsync(
                owner,
                LocaleService.Get("COMMON_FUNCTIONS"),
                gameData.Blueprints.CommonFunctionsData.Keys.OrderBy(value => value, StringComparer.Ordinal),
                current);
            if (string.IsNullOrWhiteSpace(selected)
                || !isControlAlive(editor, isAlive)
                || string.Equals(current, selected, StringComparison.Ordinal))
            {
                return;
            }
            current = selected;
            summary.Text = current;
            request.Commit(JsonValue.Create(current), false);
        };
        return editor;
    }

    private static Grid createSummaryEditor(Control summary, Button button)
    {
        Grid editor = new()
        {
            ColumnDefinitions = new ColumnDefinitions("*,4,Auto"),
        };
        editor.Children.Add(summary);
        Grid.SetColumn(button, 2);
        editor.Children.Add(button);
        return editor;
    }

    private static Button createBrowseButton()
    {
        return new Button
        {
            Content = "...",
            Width = 24,
            MinHeight = EditorInputs.FieldMinHeight,
            Padding = new Thickness(0),
        };
    }

    private static bool isControlAlive(Control control, Func<bool> isAlive)
    {
        return isAlive() && TopLevel.GetTopLevel(control) is not null;
    }

    internal static string normalizeMapKey(string value)
    {
        string path = value.Replace('\\', '/');
        while (path.StartsWith("./", StringComparison.Ordinal))
            path = path[2..];
        const string marker = "Data/Maps/";
        int markerIndex = path.IndexOf(marker, StringComparison.Ordinal);
        if (markerIndex >= 0)
            path = path[(markerIndex + marker.Length)..];
        int slashIndex = path.LastIndexOf('/');
        int extensionIndex = path.LastIndexOf('.');
        if (extensionIndex > slashIndex)
            path = path[..extensionIndex];
        return path;
    }

    private static string resolveMapPath(string mapKey)
    {
        string normalized = normalizeMapKey(mapKey);
        return normalized.Length == 0 ? string.Empty : normalized + DataConfig.DataFileExtension;
    }
}

internal readonly record struct RouteStep(int X, int Y);

internal sealed record TransferPositionSelection(JsonArray? Position, string MapKey);
