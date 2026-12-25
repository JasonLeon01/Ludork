# GlobalFunctions.Scene

`GlobalFunctions.Scene` provides nodes for map transfers, timers, cameras, terrain, spawning Actors and recording map changes.

**Metadata source:** `Scripts/GlobalFunctions/Scene_meta.lua`

## Scene

### Functions and events

| Function | Parameters | Returns | Notes |
|---|---|---|---|
| `GotoMap` | `mapPath: string = ""`, `blockTransition: bool = false`, `position: sf.Vector2i` | — | Transfers to `position` on `mapPath`. `Transfer` metadata links `position` to `mapPath`. |
| `GameClear` | — | `Engine.AsyncOperation` | Latent. Branch: `Finished` (`true`). Runs the project's victory flow without switching scenes; the [default implementation](<../../Editor User Guide/h5mota API Integration.md#customise-sourcegameclear>) completes immediately when h5mota integration is off. |
| `AddTimer` | `interval: float`, `blocking: bool = false` | `Engine.AsyncOperation` | Latent. Branch: `TimeUp` (`true`). Waits for `interval` seconds. |
| `LockCamera` | — | — | Starts [following the player](<../Global and Core Modules/Core Modules/GlobalCore/Camera and Focus.md#camera>) immediately. |
| `UnlockCamera` | — | — | Stops automatic tracking so you can move the camera manually. |
| `AttachCamera` | `actor: Engine.Actor` | — | Immediately follows `actor` using the same viewport limits as `LockCamera`. |
| `MoveCamera` | `delta: sf.Vector2f` | — | Moves the view by `delta` within the overall map or world bounds. |
| `CreateActorFromBPPath` | `bpPath: string = ""`, `layerName: string = "default"`, `position: sf.Vector2i`, `tag: string = ""`, `emitCreateEvent: bool = true` | `actor: Engine.Actor` | Blueprint class picker on `bpPath` (`BlueprintClassVars`). Spawns an Actor on `layerName`. |
| `CreateActorFromBPPathWithDefaults` | `bpPath: string = ""`, `defaults: any = {}`, `layerName: string = "default"`, `position: sf.Vector2i`, `tag: string = ""`, `emitCreateEvent: bool = true` | `actor: Engine.Actor` | Blueprint class picker on `bpPath` (`BlueprintClassVars`). Spawns an Actor with overridden defaults. |
| `DestroyTerrain` | `layerName: string`, `position: sf.Vector2i`, `tileID: any` | — | Destroys a terrain tile on `layerName` at `position`. |
| `DestroyTerrainList` | `layerName: string`, `positions: sf.Vector2i[] = {}`, `tileID: any` | — | Destroys terrain tiles on `layerName` at each position in `positions`. |
| `GetTerrainTile` | `layerName: string`, `position: sf.Vector2i` | `tileID: any` | Pure. Returns the tile ID on `layerName` at `position`. |
| `GetTerrainTilePositions` | `layerName: string`, `tileID: any` | `positions: sf.Vector2i[]` | Pure. Returns all positions on `layerName` matching `tileID`. |
| `RecordAddedActor` | `actor: Engine.Actor` | — | Records `actor` as added in map persistence. |
| `SelfRecordAdded` | — | — | Records the current graph owner Actor as added in map persistence. |
| `RecordActorPosition` | `actor: Engine.Actor` | — | Records `actor`'s current position in map persistence. |
| `SelfRecordActorPosition` | — | — | Records the current graph owner Actor's position in map persistence. |
| `RecordDestroyedActor` | `actor: Engine.Actor` | — | Records `actor` as destroyed in map persistence without destroying it. |
| `SelfRecordDestroyed` | — | — | Records the current graph owner Actor as destroyed in map persistence. |
| `RecordAndDestroyActor` | `actor: Engine.Actor` | — | Records `actor` as destroyed and destroys it. |
| `SelfRecordAndDestroy` | — | — | Records the current graph owner Actor as destroyed and destroys it. |

### GotoMap world destinations

`GotoMap` accepts ordinary maps, world manifests and placed children. Manifest positions are world coordinates, and child positions are local. `GotoMap` fails on unplaced children, invalid data and out-of-range positions. World entry waits for a complete target viewport. `blockTransition` skips only the visual mask, not the readiness checks.
