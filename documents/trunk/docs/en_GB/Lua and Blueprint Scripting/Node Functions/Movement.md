# GlobalFunctions.Movement

`GlobalFunctions.Movement` provides Blueprint nodes that toggle Actor movement, assign explicit movement routes and start automatic pathfinding.

**Metadata source:** `Scripts/GlobalFunctions/Movement_meta.lua`

Route and pathfinding functions return `Engine.AsyncOperation`. They emit `Enums.MovementLatentOutput.STARTED` (`0`) and complete with `FINISHED` (`1`), matching the Blueprint `Started` / `Finished` branches. Route replacement and cancellation follow [MotaActor.setRoute](<../Source Classes/MotaActor.md#routes-and-operation-lifetime>).

`destination` uses map units (`sf.Vector2f`), with each coordinate rounded down to its target cell. A missing or non-`MotaActor` target, a `Player` with movement forbidden or a Scene blocking input returns an operation that emits `Started` and completes with `Finished` immediately.

## Movement

### Functions and events

| Function | Parameters | Returns | Notes |
|---|---|---|---|
| `SetMoveEnabledByTag` | `tag: string`, `enabled: bool = true` | — | Enables or disables movement on the `MotaActor` matching `tag` (no-op if missing or not a `MotaActor`). |
| `SetMoveRoute` | `actor: Source.MapActors.MotaActor`, `route: sf.Vector2i[] = {}` | `Engine.AsyncOperation` | Latent. Branches: `Started` (`0`), `Finished` (`1`). Move-route editor on `route` (`MoveRouteVars`). |
| `SetAutoPathToDestination` | `actor: Source.MapActors.MotaActor`, `destination: sf.Vector2f = sf.Vector2f(0, 0)` | `Engine.AsyncOperation` | Latent. Branches: `Started` (`0`), `Finished` (`1`). Pathfinds `actor` to `destination`. |
| `SetAutoPathToDestinationByTag` | `tag: string`, `destination: sf.Vector2f = sf.Vector2f(0, 0)` | `Engine.AsyncOperation` | Latent. Branches: `Started` (`0`), `Finished` (`1`). Pathfinds the Actor matching `tag` to `destination`. |
