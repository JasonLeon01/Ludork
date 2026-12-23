using Avalonia.Threading;
using Ludork.Plugin.Abstractions;
using System;
using System.Collections.Generic;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services.Mcp;

internal sealed class McpMapEditorHost(McpContext context, string pluginDirectory,
    PluginToolAccess access, CancellationToken active) : IMapEditorHost
{
    private readonly IMapEditorHost host = context.CreateMapEditorHost();

    private T read<T>(Func<T> action)
    {
        active.ThrowIfCancellationRequested();
        if (!Dispatcher.UIThread.CheckAccess())
            return Dispatcher.UIThread.InvokeAsync(() => read(action)).GetAwaiter().GetResult();
        context.CheckOpen();
        return action();
    }

    public string ProjectPath => read(() => host.ProjectPath);
    public int CellSize => read(() => host.CellSize);
    public string? SuggestedMapKey => null;
    public IReadOnlyList<PluginMapSummary> ListMaps() => read(host.ListMaps);
    public IReadOnlyList<PluginActorBlueprintSummary> ListActorBlueprints() => read(host.ListActorBlueprints);
    public string ResolveAssetFile(string assetPath) => read(() => host.ResolveAssetFile(assetPath));
    public IPluginActorPreview AcquireActorPreview(PluginMapActorSnapshot actor) =>
        throw new NotSupportedException("Actor rendering is only available to plug-in windows.");

    public PluginMapSnapshot ReadMap(string mapKey) => read(() =>
    {
        McpAuthoring.CheckKey(context.Data, "Maps", mapKey);
        return host.ReadMap(mapKey);
    });

    public PluginTilesetSnapshot ReadTileset(string tilesetKey) => read(() =>
    {
        McpAuthoring.CheckKey(context.Data, "Tilesets", tilesetKey);
        return host.ReadTileset(tilesetKey);
    });

    public PluginMapActorSnapshot ReadActorBlueprintPreview(string blueprintReference) => read(() =>
    {
        McpAuthoring.CheckKey(context.Data, "Blueprints", BlueprintReference.NormalizeKey(blueprintReference));
        return host.ReadActorBlueprintPreview(blueprintReference);
    });

    public PluginMapWriteResult ValidateRegion(PluginMapRegionWriteRequest request) => read(() =>
    {
        McpAuthoring.CheckKey(context.Data, "Maps", request.MapKey);
        McpAuthoring.CheckKey(context.Data, "Tilesets", request.ExpectedTilesetKey);
        foreach (PluginMapActorPlacement actor in request.Placements)
            McpAuthoring.CheckKey(context.Data, "Blueprints", BlueprintReference.NormalizeKey(actor.BlueprintReference));
        return host.ValidateRegion(request);
    });

    public async Task<string> GetSaveDirectoryAsync(CancellationToken cancellationToken)
    {
        using CancellationTokenSource linked = CancellationTokenSource.CreateLinkedTokenSource(active, cancellationToken);
        return await read(() => host.GetSaveDirectoryAsync(linked.Token));
    }

    public async Task<PluginProjectScriptResult> RunProjectScriptAsync(
        string scriptPath, JsonObject request, CancellationToken cancellationToken)
    {
        if (access != PluginToolAccess.Run || !EditorPathSandbox.TryResolveProjectFile(pluginDirectory, scriptPath, out string file))
            throw new UnauthorizedAccessException("Only a Run tool may execute a script packaged with its plug-in.");
        using CancellationTokenSource linked = CancellationTokenSource.CreateLinkedTokenSource(active, cancellationToken);
        return await read(() => host.RunProjectScriptAsync(file, request, linked.Token));
    }

    public Task<PluginMapWriteResult> ReplaceLayerAndSaveAsync(PluginMapLayerWriteRequest request,
        CancellationToken cancellationToken) => throw directWriteDenied();

    public Task<PluginMapWriteResult> ReplaceActorsInRegionAndSaveAsync(PluginMapActorRegionWriteRequest request,
        CancellationToken cancellationToken) => throw directWriteDenied();

    public Task<PluginMapWriteResult> ReplaceRegionAndSaveAsync(PluginMapRegionWriteRequest request,
        CancellationToken cancellationToken) => throw directWriteDenied();

    private static UnauthorizedAccessException directWriteDenied() =>
        new("Return an Edit operation and use the separate MCP review and save workflow.");
}
