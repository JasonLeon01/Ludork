using System.Collections.Generic;

namespace Ludork.Services;

public sealed record BlueprintDebugPosition(string Graph, string Event, int Node);

public sealed record BlueprintBreakpoint(BlueprintDebugPosition Position, bool Enabled, bool Bound,
    string HitMode = "always", int HitEvery = 1, long Id = 0);

public sealed record BlueprintDebugWatch(string Graph, string Event, string Scope, string Name,
    int Node = -1, int Pin = -1);

public sealed record BlueprintDebugValue(string Scope, string Name, string Value, int Node = -1, int Pin = -1,
    long Reference = 0, bool Unevaluated = false);

public sealed record BlueprintDebugPage(IReadOnlyList<BlueprintDebugValue> Values, long Next);

public sealed record BlueprintDebugFrame(long Id, BlueprintDebugPosition Position, string InstanceId,
    IReadOnlyList<BlueprintDebugValue> Values);

public sealed record BlueprintDebugInstance(string Id, string Graph, string Label);

public sealed record BlueprintDebugTrace(BlueprintDebugPosition Position, int Source, int Output,
    string InstanceId, long Timestamp);
