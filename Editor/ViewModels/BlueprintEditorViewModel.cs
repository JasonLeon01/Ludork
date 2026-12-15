using Ludork.Models;
using Ludork.Services;
using MoonSharp.Interpreter;
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.ViewModels;

internal sealed class BlueprintEditorViewModel : ViewModelBase, IDisposable
{
    private readonly LuaMetadataService metadata;
    private readonly ProjectDataStore gameData;
    private readonly BlueprintClassResolver resolver;
    private BlueprintNodeDefinitionCatalog? nodeCatalog;
    private BlueprintEditorTabItem? selectedTab;

    public BlueprintEditorViewModel(
        BlueprintEditorDocument document,
        ProjectDataStore data,
        LuaMetadataService metadata,
        BlueprintClassResolver resolver)
    {
        Document = document;
        gameData = data;
        this.metadata = metadata;
        this.resolver = resolver;
        FieldBuilder = new BlueprintVariableFieldBuilder(data, metadata);
    }

    public BlueprintEditorDocument Document { get; }
    public BlueprintVariableFieldBuilder FieldBuilder { get; }
    public ResolvedBlueprintClass? ResolvedClass { get; private set; }
    public ResolvedBlueprintClass? ResolvedParent { get; private set; }
    public string ParentReference => Document.Data["parent"]?.GetValue<string>() ?? string.Empty;
    public bool IsBlueprint => Document.Kind == BlueprintEditorDocumentKind.Blueprint;
    public bool IsGraphReadOnly => IsBlueprint && ResolvedClass?.ScriptMixin == true;
    public bool CanEditAttributes => Document.CanEditAttributes;
    public IReadOnlyList<BlueprintEditorTabItem> Tabs { get; private set; } = [];

    public BlueprintEditorTabItem? SelectedTab
    {
        get => selectedTab;
        set => SetProperty(ref selectedTab, value);
    }

    public ResolvedBlueprintClass ResolveClass()
    {
        ResolvedClass = IsBlueprint ? resolver.ResolveBlueprint(Document.Data, Document.BlueprintKey)
            : resolver.Resolve("GlobalCore.GameplayEventData");
        return ResolvedClass;
    }

    public IReadOnlyList<BlueprintVariableField> RefreshFields()
    {
        ResolvedBlueprintClass resolved = ResolveClass();
        ResolvedParent = ParentReference.Length == 0 ? null : resolver.Resolve(ParentReference);
        OnPropertyChanged(nameof(ParentReference));
        OnPropertyChanged(nameof(IsGraphReadOnly));
        return FieldBuilder.Build(resolved, IsBlueprint);
    }

    public bool SupportsPreview()
    {
        return resolver.IsDerivedFrom(ResolvedClass ?? ResolveClass(), "Engine.Actor");
    }

    public bool HasLocalAttribute(string name, string? member = null)
    {
        return Document.Data["attrs"] is JsonObject attrs && (member is null
            ? attrs.ContainsKey(name) : attrs[name] is JsonObject value && value.ContainsKey(member));
    }

    public bool IsGeneralDataSelector(string name)
    {
        return ResolvedClass is not null && FieldBuilder.IsGeneralDataSelector(ResolvedClass, name);
    }

    public bool CanChangeParent(string parent)
    {
        JsonObject prospective = (JsonObject)Document.Data.DeepClone();
        prospective["parent"] = parent;
        ResolvedBlueprintClass next = resolver.ResolveBlueprint(prospective, Document.BlueprintKey);
        return !next.HasBlueprintParent || prospective["attrs"] is not JsonObject attrs
            || !tryGetBoolean(attrs["scriptMixin"], out bool localMode) || localMode == next.ParentScriptMixin;
    }

    public BlueprintAttributeChange PrepareScriptPath(JsonNode? value)
    {
        string candidate = value is JsonValue scalar && scalar.TryGetValue(out string? text) ? text : string.Empty;
        string normalized;
        try
        {
            normalized = ScriptMixinPaths.Normalize(candidate);
            string fullPath = ScriptMixinPaths.GetScriptPath(metadata.ProjectPath, normalized);
            if (string.IsNullOrEmpty(normalized) || !File.Exists(fullPath))
                throw new FileNotFoundException($"Mixin script '{normalized}' was not found", fullPath);
            metadata.LoadScriptMixinMetadata(normalized);
            return prepareScriptPathChange(JsonValue.Create(normalized), false);
        }
        catch (InterpreterException exception)
        {
            return BlueprintAttributeChange.Failed(exception.DecoratedMessage ?? exception.Message);
        }
        catch (InvalidDataException exception)
        {
            return BlueprintAttributeChange.Failed(exception.Message);
        }
        catch (IOException exception)
        {
            return BlueprintAttributeChange.Failed(exception.Message);
        }
        catch (UnauthorizedAccessException exception)
        {
            return BlueprintAttributeChange.Failed(exception.Message);
        }
    }

    public BlueprintAttributeChange? PrepareRemoveScriptPath()
    {
        return HasLocalAttribute("scriptPath") ? prepareScriptPathChange(null, true) : null;
    }

    private BlueprintAttributeChange prepareScriptPathChange(JsonNode? value, bool remove)
    {
        ResolvedBlueprintClass previous = ResolvedClass ?? ResolveClass();
        JsonObject prospective = (JsonObject)Document.Data.DeepClone();
        JsonObject prospectiveAttrs = prospective["attrs"] as JsonObject ?? [];
        prospective["attrs"] = prospectiveAttrs;
        if (remove)
            prospectiveAttrs.Remove("scriptPath");
        else
            prospectiveAttrs["scriptPath"] = value;
        Dictionary<string, JsonNode?> previousMixinValues = previous.LocalMixinFieldNames
            .Where(prospectiveAttrs.ContainsKey)
            .ToDictionary(name => name, name => prospectiveAttrs[name]?.DeepClone(), StringComparer.Ordinal);
        foreach (string name in previousMixinValues.Keys)
            prospectiveAttrs.Remove(name);
        ResolvedBlueprintClass next = resolver.ResolveBlueprint(prospective, Document.BlueprintKey);
        HashSet<string> nextSchema = new(next.DeclaredFieldNames, StringComparer.Ordinal);
        List<string> stale = previous.LocalMixinFieldNames
            .Where(name => HasLocalAttribute(name) && !nextSchema.Contains(name))
            .Distinct(StringComparer.Ordinal).ToList();
        BlueprintAttributeSchema schemaValidation = new(metadata);
        foreach (KeyValuePair<string, JsonNode?> entry in previousMixinValues)
        {
            if (!next.DeclaredFields.TryGetValue(entry.Key, out BlueprintFieldMetadata? field))
                continue;
            try
            {
                schemaValidation.ValidateValue(field.Type.Schema, entry.Value,
                    Document.BlueprintKey ?? string.Empty, "attrs." + entry.Key);
            }
            catch (InvalidDataException)
            {
                stale.Add(entry.Key);
            }
        }
        Dictionary<string, JsonNode?> updates = new(StringComparer.Ordinal);
        List<string> removals = [.. stale];
        if (remove)
            removals.Insert(0, "scriptPath");
        else
            updates["scriptPath"] = value?.DeepClone();
        return new BlueprintAttributeChange(updates, removals, stale, null);
    }

    public bool CommitAttributeChange(BlueprintAttributeChange change)
    {
        return change.Error is null && Document.CommitAttributes(change.Updates, change.Removals);
    }

    public string? ValidateAttributeName(string name)
    {
        if (BlueprintAttributeSchema.IsReservedName(name))
            return LocaleService.Get("ATTR_NAME_CANNOT_START_WITH_DIGIT");
        return (ResolvedClass ?? ResolveClass()).InvalidVars.Contains(name, StringComparer.Ordinal)
            ? LocaleService.Get("INVALID_NAME")
            : null;
    }

    public bool AddComponent(BlueprintVariableField field) => Document.CommitAttribute(field.Name, materializeComponent(field));
    public bool AddAttribute(BlueprintAttributeCreation creation)
    {
        ResolvedBlueprintClass resolved = ResolveClass();
        JsonObject? definition = null;
        if (!resolved.DeclaredFields.ContainsKey(creation.Name))
        {
            definition = new JsonObject { ["type"] = creation.Type.ToSchema() };
            if (!string.IsNullOrEmpty(creation.FileBase))
                definition["base"] = creation.FileBase;
        }
        return Document.AddAttribute(creation.Name, definition, creation.Value);
    }
    public bool CommitAttribute(string name, JsonNode? value) => Document.CommitAttribute(name, value);

    internal bool EditSurfaceProperty(string member, JsonNode? value)
    {
        JsonNode? current = Document.Data["attrs"]?[SurfacePropertyFields.Name];
        JsonObject? next = SurfacePropertyFields.EditOverride(current, member, value);
        return next is null
            ? Document.RemoveAttribute(SurfacePropertyFields.Name)
            : Document.CommitAttribute(SurfacePropertyFields.Name, next);
    }
    public bool RemoveAttribute(string name) => Document.RemoveAttribute(name);
    public bool CommitParent(string parent) => Document.CommitParent(parent);
    public bool AddEvent(string name)
    {
        if (!IsBlueprint || IsGraphReadOnly)
            return false;
        nodeCatalog ??= new BlueprintNodeDefinitionCatalog(metadata, resolver);
        BlueprintGraphNodeDefinition? parentEvent = nodeCatalog.GetParentEventDefinitions(ParentReference)
            .FirstOrDefault(definition => string.Equals(definition.MemberName, name.Trim(), StringComparison.Ordinal));
        return Document.AddEvent(name, BlueprintEventGraphInitializer.Create(parentEvent));
    }

    public IReadOnlyList<string> GetLocalGraphNames()
    {
        return Document.Data["graph"]?["nodeGraph"] is JsonObject localGraphs
            ? localGraphs.Select(entry => entry.Key).ToArray()
            : [];
    }

    public bool RenameEvent(string name, string nextName) => Document.RenameEvent(name, nextName);
    public bool DeleteEvent(string name) => Document.DeleteEvent(name);

    public IReadOnlyList<string> GetAvailableGraphNames()
    {
        List<string> result = Document.GetGraphNames().ToList();
        if (!IsBlueprint)
            return result;
        ResolvedBlueprintClass resolved = ResolvedClass ?? ResolveClass();
        if (resolved.RootType is null)
            return result;
        foreach (LuaNodeMemberMetadata member in metadata.GetNodeMembers(resolved.RootType, LuaNodeMemberKind.Event))
        {
            if (!result.Contains(member.Name, StringComparer.Ordinal))
                result.Add(member.Name);
        }
        return result;
    }

    public void RefreshTabs(string? preferredEvent, bool preferPreview)
    {
        string? selectedEvent = preferredEvent ?? SelectedTab?.EventName;
        bool selectedPreview = preferPreview || SelectedTab?.IsPreview == true;
        List<BlueprintEditorTabItem> tabs = [];
        if (SupportsPreview())
            tabs.Add(new BlueprintEditorTabItem(LocaleService.Get("PREVIEW"), null, true));
        foreach (string graph in GetAvailableGraphNames())
            tabs.Add(new BlueprintEditorTabItem(EditorDisplayName.Format(graph), graph, false));
        Tabs = tabs;
        OnPropertyChanged(nameof(Tabs));
        SelectedTab = (selectedPreview ? tabs.FirstOrDefault(tab => tab.IsPreview) : null)
            ?? (selectedEvent is null ? null : tabs.FirstOrDefault(tab => tab.EventName == selectedEvent))
            ?? tabs.FirstOrDefault();
    }

    public async Task<BlueprintGraphEditorData> LoadGraphAsync(string eventName, JsonObject eventGraph,
        BlueprintGraphLoadSession loading, Func<bool> isCurrent, CancellationToken cancellationToken)
    {
        nodeCatalog ??= new BlueprintNodeDefinitionCatalog(metadata, resolver);
        BlueprintNodeDefinitionSet definitions;
        IReadOnlyList<BlueprintGraphEventParameterDefinition> eventParameters;
        using (IDisposable read = resolver.BeginBatch())
        {
            definitions = nodeCatalog.GetNodeDefinitionSet(
                new BlueprintGraphContext(Document.Data, Document.BlueprintKey), ResolvedClass);
            eventParameters = definitions.EventParameters.TryGetValue(eventName,
                out IReadOnlyList<BlueprintGraphEventParameterDefinition>? parameters) ? parameters : [];
        }
        long metadataRevision = metadata.CacheRevision;
        BlueprintGraphDocument graph = await loading.LoadAsync(eventName, eventGraph,
            Document.Data["graph"]?["startNodes"]?[eventName], definitions, eventParameters, IsBlueprint,
            () => gameData.BlueprintNodeSearch?.IsCurrent == true ? metadata.BeginPreparedRead() : metadata.BeginRead(),
            () => isCurrent() && metadata.CacheRevision == metadataRevision, cancellationToken);
        IReadOnlyList<BlueprintGraphNodeDefinition> available = Document.IsGraphOnly
            ? definitions.NonLatentDefinitions
            : definitions.Definitions;
        return new BlueprintGraphEditorData(graph, available, metadataRevision);
    }

    public void CommitGraph(string eventName, BlueprintGraphDocument graph)
    {
        Document.CommitGraph(eventName, graph);
    }

    public void InvalidateNodeDefinitions() => nodeCatalog?.Invalidate();

    public bool DependsOnChangedAncestor(EditorDocumentsChangedEventArgs args)
    {
        return IsBlueprint && ResolvedClass is not null && args.Changes.Any(change => change.Section == "Blueprints"
            && change.DocumentId != Document.ResourceDocument?.Id
            && (change.Key is string key && ResolvedClass.DependsOnBlueprint(key)
                || change.PreviousKey is string previous && ResolvedClass.DependsOnBlueprint(previous)));
    }

    public void Dispose() => Document.Dispose();

    private static JsonNode materializeComponent(BlueprintVariableField field)
    {
        if (field.Value is not null)
            return field.Value.DeepClone();
        if (field.DefaultValue is not null)
            return field.DefaultValue.DeepClone();
        JsonObject result = [];
        foreach (BlueprintVariableField child in field.Fields)
            result[child.Name] = child.Fields.Count > 0 ? materializeComponent(child)
                : child.Value?.DeepClone() ?? child.DefaultValue?.DeepClone() ?? JsonValue.Create(string.Empty);
        return result;
    }

    private static bool tryGetBoolean(JsonNode? value, out bool result)
    {
        if (value is JsonValue scalar && scalar.TryGetValue(out result))
            return true;
        result = false;
        return false;
    }
}
