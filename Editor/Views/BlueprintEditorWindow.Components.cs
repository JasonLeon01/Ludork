using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Input;
using Avalonia.Threading;
using Ludork.Controls;
using Ludork.Models;
using Ludork.Services;
using Ludork.Views.Utils;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json.Nodes;
using System.Threading.Tasks;

namespace Ludork.Views;

public sealed partial class BlueprintEditorWindow
{
    private BlueprintComponentPanel componentPanel = null!;
    private Button addAttribute = null!;

    private IReadOnlyList<BlueprintVariableField> refreshFieldSelection()
    {
        IReadOnlyList<BlueprintVariableField> fields = viewModel.RefreshFields();
        componentPanel.IsVisible = viewModel.IsBlueprint && resolvedClass?.SupportsComponents == true;
        if (componentPanel.IsVisible)
            componentPanel.SetComponents(resolvedClass!.Components, viewModel.SelectedComponentName, gameData.ProjectPath);
        variableForm.ComponentName = viewModel.SelectedComponentName;
        addAttribute.IsVisible = document.CanEditAttributes && viewModel.SelectedComponentName is null;
        return fields;
    }

    private Control? createComponentAction(string componentName, BlueprintVariableField field)
    {
        if (!document.CanEditAttributes || field.IsReadOnly)
            return null;
        Button revert = createRevertButton(document.HasComponentMember(componentName, field.Name));
        revertActions[(field.Name, null)] = (revert, field.DefaultValue);
        revert.Click += async (_, _) => await changeComponentMemberAsync(componentName, field.Name, null, true, true);
        return revert;
    }

    private async Task changeComponentMemberAsync(string componentName, string member, JsonNode? value, bool reset, bool refresh)
    {
        if (viewModel.SelectedComponent is not ResolvedBlueprintField component || component.Name != componentName)
            return;
        if (!await tryChangeAttributesAsync(() => document.SetComponentMember(component, member, value, reset)))
        {
            refreshAttributes();
            return;
        }
        if (revertActions.TryGetValue((member, null), out (Button Button, JsonNode? ParentValue) action))
            action.Button.IsEnabled = document.HasComponentMember(componentName, member);
        if (refresh)
            refreshAttributes();
        refreshPreview(refresh ? resolvedClass : null);
    }

    private void showComponentPicker()
    {
        if (!variableForm.CanSwitchFields() || IsDebugging || gameData.EditOperations.IsBusy)
            return;
        MenuFlyout picker = new();
        IEnumerable<IGrouping<string, BlueprintFieldMetadata>> choices = viewModel.AvailableComponentTypes()
            .GroupBy(field => BlueprintComponentPanel.DisplayName(field.Type, gameData.ProjectPath))
            .OrderBy(group => group.Key, StringComparer.CurrentCulture);
        foreach (IGrouping<string, BlueprintFieldMetadata> group in choices)
        {
            foreach (BlueprintFieldMetadata field in group)
            {
                MenuItem item = new() { Header = group.Count() == 1 ? group.Key : $"{group.Key} ({field.Type.QualifiedName})" };
                ToolTip.SetTip(item, field.Type.QualifiedName);
                item.Click += async (_, _) => await addComponentAsync(field.Type);
                picker.Items.Add(item);
            }
        }
        if (picker.Items.Count > 0)
            picker.ShowAt(componentPanel.AddButton);
    }

    private async Task addComponentAsync(LuaTypeReference? type)
    {
        if (IsDebugging || gameData.EditOperations.IsBusy || !variableForm.CanSwitchFields())
            return;
        if (await tryChangeAttributesAsync(() => type is null ? viewModel.PasteComponent() : viewModel.AddComponent(type)))
            refreshComponentSelection();
    }

    private void refreshComponentSelection()
    {
        refreshAttributes();
        refreshPreview(resolvedClass);
        Dispatcher.UIThread.Post(componentPanel.FocusSelection, DispatcherPriority.Loaded);
    }

    private void onComponentContextRequested(object? sender, ContextRequestedEventArgs args)
    {
        args.Handled = true;
        if (IsDebugging || gameData.EditOperations.IsBusy || !variableForm.CanSwitchFields())
            return;
        string? name = componentPanel.ContextTarget(args);
        bool local = name is not null && document.IsLocalComponent(name);
        ContextMenu menu = new()
        {
            Placement = args.TryGetPosition(componentPanel, out _) ? PlacementMode.Pointer : PlacementMode.Bottom,
        };
        void addCommand(string label, KeyGesture gesture, bool enabled)
        {
            MenuItem item = new() { Header = LocaleService.Get(label), InputGesture = gesture, IsEnabled = enabled };
            item.Click += async (_, _) => await runComponentCommandAsync(gesture.Key, name);
            menu.Items.Add(item);
        }
        addCommand("COPY", new KeyGesture(Key.C, EditorShortcuts.PrimaryModifier), name is not null);
        addCommand("PASTE", new KeyGesture(Key.V, EditorShortcuts.PrimaryModifier), viewModel.CanPasteComponent);
        addCommand("RENAME_FILE", new KeyGesture(Key.F2), local);
        addCommand("DELETE", new KeyGesture(Key.Delete), local);
        menu.Open(componentPanel);
    }

    private static bool isComponentShortcut(KeyEventArgs args)
        => args.KeyModifiers == EditorShortcuts.PrimaryModifier && args.Key is Key.C or Key.V
            || args.KeyModifiers == KeyModifiers.None && args.Key is Key.Delete or Key.Back or Key.F2;

    private async Task runComponentCommandAsync(Key key, string? name)
    {
        if (closed || IsDebugging || gameData.EditOperations.IsBusy || !variableForm.CanSwitchFields())
            return;
        if (key == Key.V)
        {
            if (viewModel.CanPasteComponent)
                await addComponentAsync(null);
            return;
        }
        if (name is null || name != viewModel.SelectedComponentName || document.BlueprintKey is not string blueprint)
            return;
        if (key == Key.C)
        {
            viewModel.CopyComponent();
            return;
        }
        if (!document.CanEditAttributes || !document.IsLocalComponent(name))
            return;
        flushGraphViews();
        bool rename = key == Key.F2;
        string title = LocaleService.Get(rename ? "RENAME_COMPONENT" : "DELETE_COMPONENT");
        string? nextName = null;
        if (rename)
        {
            nextName = await SingleRowDialog.ShowAsync(this, title, LocaleService.Get("COMPONENT_NAME"),
                resolvedClass!.Components.Select(item => item.Name).Where(item => item != name), name);
            if (string.IsNullOrWhiteSpace(nextName) || nextName == name)
                return;
        }
        bool changed;
        try
        {
            changed = await EditorEditWorkflow.RunAsync(this, gameData, title, async progress =>
            {
                if (nextName is not null)
                    return await gameData.RenameBlueprintComponentAsync(blueprint, name, nextName, progress);
                BlueprintComponentRemoval removal = await gameData.PreviewBlueprintComponentRemovalAsync(blueprint, name, progress);
                if (removal.References.Count > 0)
                {
                    string message = LocaleService.Get("CONFIRM_DELETE_COMPONENT_OVERRIDES")
                        .Replace("{name}", name, StringComparison.Ordinal);
                    bool confirmed = await EditorEditWorkflow.RunInteractionAsync(progress, this, owner =>
                        ConfirmationDialog.ShowAsync(owner, title, message, details: string.Join(Environment.NewLine, removal.References),
                            confirmLabel: LocaleService.Get("DELETE")));
                    if (!confirmed)
                        return false;
                }
                return await gameData.RemoveBlueprintComponentAsync(removal, progress);
            }, false);
        }
        catch (InvalidDataException exception)
        {
            await AlertDialog.ShowAsync(this, LocaleService.Get("ERROR"), exception.Message);
            return;
        }
        if (changed && !closed)
        {
            viewModel.SelectedComponentName = nextName;
            refreshComponentSelection();
        }
    }
}
