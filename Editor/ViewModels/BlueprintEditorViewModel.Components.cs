using Ludork.Models;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;

namespace Ludork.ViewModels;

internal sealed partial class BlueprintEditorViewModel
{
    private static CopiedComponent? componentClipboard;

    internal string? SelectedComponentName { get; set; }
    internal ResolvedBlueprintField? SelectedComponent => ResolvedClass?.Components
        .FirstOrDefault(component => component.Name == SelectedComponentName);

    internal IEnumerable<BlueprintFieldMetadata> AvailableComponentTypes()
    {
        if (!CanEditAttributes || ResolvedClass is not { SupportsComponents: true } resolved)
            return [];
        return resolved.ComponentTypes.Where(resolved.CanAddComponent);
    }

    internal bool CanPasteComponent => componentClipboard is CopiedComponent copied &&
        AvailableComponentTypes().Any(type => type.Type == copied.Type);

    internal void CopyComponent()
    {
        if (SelectedComponent is { Value: JsonObject values } component)
            componentClipboard = new CopiedComponent(component.Name, component.Type, (JsonObject)values.DeepClone());
    }

    internal bool PasteComponent()
        => componentClipboard is CopiedComponent copied && AddComponent(copied.Type, copied.Name, copied.Values);

    internal bool AddComponent(LuaTypeReference type, string? copiedName = null, JsonObject? copiedValues = null)
    {
        ResolvedBlueprintClass resolved = ResolveClass();
        if (Document.BlueprintKey is not string key || !AvailableComponentTypes().Any(candidate => candidate.Type == type))
            return false;
        string name = gameData.CreateBlueprintComponentName(key, copiedName ?? type.TypeName, resolved.Components.Select(field => field.Name));
        if (!Document.AddComponent(name, type, copiedValues ?? []))
            return false;
        SelectedComponentName = name;
        return true;
    }

    private sealed record CopiedComponent(string Name, LuaTypeReference Type, JsonObject Values);
}
