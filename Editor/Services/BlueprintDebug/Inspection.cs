using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.Json.Nodes;
using System.Threading;
using System.Threading.Tasks;

namespace Ludork.Services;

public sealed partial class BlueprintDebugSession
{
    private readonly Dictionary<(long Frame, long Reference, long Cursor), Task<BlueprintDebugPage?>> pages = [];
    private readonly Dictionary<long, List<BlueprintDebugValue>> additionalValues = [];
    private readonly SemaphoreSlim pageSlots = new(Environment.ProcessorCount);
    private CancellationTokenSource? pageLifetime;
    private int activePageLoads;
    public long ValueRevision { get; private set; }

    private void clearPages()
    {
        CancellationTokenSource? previous = pageLifetime;
        pageLifetime = null;
        previous?.Cancel();
        previous?.Dispose();
        pages.Clear();
        additionalValues.Clear();
    }

    internal IEnumerable<BlueprintDebugValue> frameValues(BlueprintDebugFrame frame) =>
        additionalValues.TryGetValue(frame.Id, out List<BlueprintDebugValue>? extra) ? frame.Values.Concat(extra) : frame.Values;

    public async Task<BlueprintDebugPage?> ExpandAsync(long frameId, long reference, long cursor = 0)
    {
        BlueprintDebugFrame? frame = Stack.FirstOrDefault(item => item.Id == frameId);
        if (disposed || lifetime is null || !IsPaused || frame is null || reference <= 0 || cursor < 0)
            return null;
        (long Frame, long Reference, long Cursor) key = (frameId, reference, cursor);
        if (pages.TryGetValue(key, out Task<BlueprintDebugPage?>? cached))
            return await cached;
        pageLifetime ??= CancellationTokenSource.CreateLinkedTokenSource(lifetime.Token);
        Task<BlueprintDebugPage?> loading = loadPageAsync(frame, reference, cursor, PauseId, pageLifetime.Token);
        pages[key] = loading;
        BlueprintDebugPage? result = await loading;
        if (result is null && pages.GetValueOrDefault(key) == loading)
            pages.Remove(key);
        return result;
    }

    private async Task<BlueprintDebugPage?> loadPageAsync(BlueprintDebugFrame frame, long reference, long cursor,
        long pause, CancellationToken token)
    {
        bool acquired = false;
        ++activePageLoads;
        try
        {
            await pageSlots.WaitAsync(token);
            acquired = true;
            if (token.IsCancellationRequested || pause != PauseId)
                return null;
            JsonObject request = new()
            {
                ["action"] = "blueprintExpand", ["pause"] = pause, ["frame"] = frame.Id,
                ["reference"] = reference, ["cursor"] = cursor
            };
            JsonObject? response = await runner.SendLiveDebugRequestAsync(request, generation, connection, token);
            if (token.IsCancellationRequested || pause != PauseId || response?["success"]?.GetValue<bool>() != true)
                return null;
            IReadOnlyList<BlueprintDebugValue> values = readValues(frame.Position, response["values"]);
            if (values.Any(item => item.Scope is not ("item" or "more")))
            {
                if (!additionalValues.TryGetValue(frame.Id, out List<BlueprintDebugValue>? extra))
                    additionalValues.Add(frame.Id, extra = []);
                extra.AddRange(values.Where(item => item.Scope is not ("item" or "more")));
                ++ValueRevision;
                notify();
            }
            return new BlueprintDebugPage(values, response["next"]?.GetValue<long>() ?? 0);
        }
        catch (OperationCanceledException) when (token.IsCancellationRequested)
        {
            return null;
        }
        finally
        {
            if (acquired)
                pageSlots.Release();
            if (--activePageLoads == 0 && disposed)
                pageSlots.Dispose();
        }
    }
}
