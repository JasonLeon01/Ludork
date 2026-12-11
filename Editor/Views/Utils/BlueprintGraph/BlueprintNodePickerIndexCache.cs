using Ludork.Models;
using Ludork.Services;
using System.Collections.Generic;
using System.Runtime.CompilerServices;
using System.Threading;

namespace Ludork.Views.Utils.BlueprintGraph;

public sealed class BlueprintNodePickerIndexCache
{
    private static long currentVersion;

    private readonly ConditionalWeakTable<IReadOnlyList<BlueprintGraphNodeDefinition>, BlueprintNodePickerIndex> indexes = new();
    private LuaMetadataTypeSnapshot? types;
    private string? language;
    private string? projectPath;
    private long version;

    static BlueprintNodePickerIndexCache()
    {
        TextHintService.Invalidated += (_, _) => Interlocked.Increment(ref currentVersion);
    }

    public BlueprintNodePickerIndex? Get(
        IReadOnlyList<BlueprintGraphNodeDefinition> definitions,
        BlueprintNodeSearchService? search)
    {
        if (search?.IsCurrent != true || search.Types is not LuaMetadataTypeSnapshot snapshot)
            return null;
        long latestVersion = Interlocked.Read(ref currentVersion);
        if (!ReferenceEquals(types, snapshot)
            || language != LocaleService.CurrentLanguage
            || projectPath != search.ProjectPath
            || version != latestVersion)
        {
            Clear();
            types = snapshot;
            language = LocaleService.CurrentLanguage;
            projectPath = search.ProjectPath;
            version = latestVersion;
        }
        if (!indexes.TryGetValue(definitions, out BlueprintNodePickerIndex? index))
        {
            index = new BlueprintNodePickerIndex(definitions, snapshot, search.ProjectPath);
            indexes.Add(definitions, index);
        }
        return index;
    }

    public void Clear() => indexes.Clear();
}
