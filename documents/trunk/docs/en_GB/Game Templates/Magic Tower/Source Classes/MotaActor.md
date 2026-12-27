# Source.MapActors.MotaActor

The optional Default Gameplay module `require("Source.MapActors.MotaActor")` specialises [`Global.BaseActor`](<../../../Lua and Blueprint Scripting/Global and Core Modules/Global APIs/BaseActor.md>) for grid-cell stepping, scripted movement routes and four-way A* pathfinding.

**Metadata source:** `Scripts/Source/MapActors/MotaActor_meta.lua`

**Inherits:** [`Global.BaseActor`](<../../../Lua and Blueprint Scripting/Global and Core Modules/Global APIs/BaseActor.md>)

`getMapPosition()` overrides `Engine.Actor` to return an `sf.Vector2f` with each coordinate rounded down to its tile boundary. `getStepOriginCell()` returns the departure cell of the active step, or the current cell when stationary.

`moveTo(destination)` rounds `destination` down to a cell, queues a four-way A* route and returns whether a route was found (`false` if movement is disabled, the Actor is destroyed or it has no map). To await completion in Lua, call `local operation, found = actor:setRouteTo(destination)`. If a step is already in progress, the Actor finishes that step and follows the new route from its endpoint. `GlobalFunctions.Movement.SetAutoPathToDestination` wraps this behaviour for Blueprints.

`MapMove(offset)` accepts an `sf.Vector2i`, clamps each component to `-1`, `0` or `1` and attempts a single-cell step. It returns `true` when the step starts, and `false` if movement is disabled, the Actor has no map, a step is already in progress, the clamped offset is `(0, 0)` or the target cell is out of bounds or impassable. When the target cell is impassable, it dispatches `onCollision` to the moving Actor and then to each remaining visible, undestroyed blocking Actor.

For [sprite instances](<../../../Lua and Blueprint Scripting/Global and Core Modules/Core Modules/Engine/Gameplay Types.md#instancedspritecomponent>), a blocked step uses the attempted cell and arrival uses the occupied cells at the destination. The mover receives the usual Actor list first. For each host, the mover and then the host receive `onInstanceCollision` or `onInstanceOverlap` with that host’s hits before the host’s ordinary event. Removing an instance in the mover’s callback removes it from the remaining notifications. Instant click movement uses the same overlap sequence.

In Lua, `findPathResult(start, goal, excludedAnchors?, map?)` searches `map` (defaulting to the Actor's own map) using four-way A*. Positions accept `sf.Vector2i` or `sf.Vector2f`, with fractional coordinates rounded down; optional `excludedAnchors` lists `sf.Vector2i` anchor cells the search must not enter. The result table holds three `sf.Vector2i[]` arrays: `offsets` (relative steps), `points` (absolute cells after `start`) and `route` (absolute cells including `start`). An unreachable goal, out-of-range coordinate or unready map leaves all three arrays empty; if `start` and `goal` coincide on a ready map, only `route` contains that cell. The search respects the moving Actor's footprint, the map's directional edges and pathfinding transit blockers.

## Blueprint functions

Instance methods omit the implicit `self` receiver (`Source.MapActors.MotaActor`), which Blueprint nodes expose as the first target pin. `moveTo`, `getVelocity`, `isMoving`, `getMoveEnabled`, `setMoveEnabled` and `stop` are inherited from [`Global.BaseActor`](<../../../Lua and Blueprint Scripting/Global and Core Modules/Global APIs/BaseActor.md>) with grid-step semantics where overridden above.

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `getMapPosition` | — | `pos: sf.Vector2f` | Pure. Coordinates rounded down to tile boundaries. |
| `MapMove` | `offset: sf.Vector2i` | `bool` | Exec branches: `success` (`true`), `fail` (`false`). |
| `getStepOriginCell` | — | `cell: sf.Vector2i` | Pure. |
| `isInRoute` | — | `isInRoute: bool` | Pure. |
| `setRoute` | `route: sf.Vector2i[] = {}` | `Engine.AsyncOperation` | Exec (`default`). Editor metadata: `MoveRouteVars = { "route" }`. |
| `getRoute` | — | `route: sf.Vector2i[]` | Pure. Returns `nil` after the route is cleared. |

## Routes and operation lifetime

`actor:setRoute(route)` returns an `Engine.AsyncOperation` that emits `0` on start and completes with `1` when the route and any active step finish (or a cancelled operation if the Actor is already destroyed). Omitting `route` defaults to `{}`; passing `nil` clears the stored route so `getRoute()` returns `nil`. If a queued step fails, remaining route steps are cleared unless a callback starts a new route. The `setRoute` Blueprint node continues through `default` immediately; use [Movement nodes](<../Node Functions/Movement.md>) for `Started` / `Finished` branches.

- **Cancellation triggers:** Starting a new route, calling `stop()`, disabling movement, destroying the Actor or changing its map cancels any unfinished route operation.
- **Interrupted steps:** `stop()` and `setMoveEnabled(false)` snap to the nearest map cell. When that cell differs from the departure cell, the Actor clears its movement and updates occupancy, then runs the overlap sequence once before `_onArrivedAtMapCell()`. Stopping in the departure cell, stopping an unstarted route or repeating `stop()` emits no arrival notification.
- **Re-entrant callbacks:** Normal and interrupted arrivals stop dispatching old-cell notifications if a callback destroys or hides the moving Actor, changes its map or moves it away from the arrival cell (normal movement also discards remaining frame time). `stop()` clears the old movement before cancellation callbacks run, so a new route started from a callback is preserved.

`getRoute()` returns a copy of the remaining relative steps, or `nil` after the route has been cleared. `isInRoute()` reports whether a route is active, and `isMoving()` includes pending route steps. Subclasses can override `_getContinueMoveOffset()` for held-input stepping and `_onArrivedAtMapCell()` for per-cell arrival hooks.
