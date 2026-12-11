using Ludork.Models;
using Ludork.Plugin.Abstractions;
using Ludork.Services;
using System;
using System.Linq;

namespace Ludork.Views.Utils.BlueprintGraph;

internal sealed class BlueprintNodePickerEntry
{
    public BlueprintNodePickerEntry(
        BlueprintGraphNodeDefinition definition,
        string? projectPath = null)
    {
        Definition = definition;
        Title = BlueprintNodeDisplayText.GetTitle(definition, projectPath);
        string[] parts = definition.MetadataPath.Split('.', StringSplitOptions.RemoveEmptyEntries);
        GroupPath = definition.IsParent ? [LocaleService.Get("PARENT")] : parts.Length <= 1 ? [] : parts[..^1];
        string hierarchy = definition.IsParent
            ? GroupPath[0]
            : string.Join('.', GroupPath.Select(segment => DisplayNameService.Resolve(
                DisplayNameKind.BlueprintNode,
                segment,
                projectPath)));
        SearchTitle = string.IsNullOrWhiteSpace(hierarchy) ? Title : $"{Title} ({hierarchy})";
    }

    public BlueprintGraphNodeDefinition Definition { get; }
    public string Title { get; }
    public string SearchTitle { get; }
    public string[] GroupPath { get; }
}
