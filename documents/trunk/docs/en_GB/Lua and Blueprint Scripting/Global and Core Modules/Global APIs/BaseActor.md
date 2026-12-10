# Global.BaseActor

Load `require("Global.BaseActor")` to derive a Lua map Actor with unobstructed continuous movement in map coordinates.

**Metadata source:** `Scripts/Global/BaseActor_meta.lua`

**Inherits:** [`Engine.Actor`](<../Core Modules/Engine/Gameplay Types.md#actor>)

`actor:moveTo(destination)` accepts an absolute `sf.Vector2f` in map units (for example, `2.5` is halfway through cell `2`). During fixed updates, the Actor moves in a straight line toward `destination` at its positive `speed` in logical pixels per second (default `64`), snaps to `destination` on arrival and updates its map occupancy. Supplying a new destination replaces the previous one; supplying the Actor's current position clears any active destination and returns `true`. The call returns `false` if movement is disabled or the Actor has been destroyed.

`getVelocity()` returns the current pixel velocity (`sf.Vector2f`), or `nil` when there is no active direction of travel. `isMoving()` returns `true` while a destination is active or if the Actor moved during the most recent fixed update. `stop()` halts movement at the current fractional position. Movement starts enabled: read it with `getMoveEnabled()`, or call `setMoveEnabled(false)` to stop and disable movement. Removing the Actor from its map, switching maps or marking it destroyed clears its destination.

## Blueprint functions

Instance methods omit the implicit `self` receiver (`Global.BaseActor`), which Blueprint nodes expose as the first target pin.

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `moveTo` | `destination: sf.Vector2f` | `bool` | Exec branches: `success` (`true`), `fail` (`false`). |
| `getVelocity` | — | `velocity: sf.Vector2f` | Pure. Returns `nil` when stationary. |
| `isMoving` | — | `isMoving: bool` | Pure. |
| `getMoveEnabled` | — | `moveEnabled: bool` | Pure. |
| `setMoveEnabled` | `enabled: bool` | — | Exec (`default`). Passing `false` also stops active movement. |
| `stop` | — | — | Exec (`default`). |
