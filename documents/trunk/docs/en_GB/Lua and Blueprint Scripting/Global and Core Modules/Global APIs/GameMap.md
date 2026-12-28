# Global.GameMap

`Global.GameMap` declares the project map-level API for Player and Actor lookup, Actor creation and destruction, passability, camera binding, tilemaps, terrain tiles and the map environment. Instance method tables on this page omit the implicit `self` receiver (`Global.GameMap.GameMap`), which Blueprint nodes expose as the first target pin.

Metadata source: `Scripts/Global/GameMap_meta.lua`

## Map data and region builders

Shared map data declarations belong to `Global.GameMap.*` and `Global.WorldGameMap.*` in their matching stubs. These are Lua annotation types; they add no constructors and do not change the map file format.

| Namespace | Types |
|---|---|
| `Global.GameMap` | `MapDataBase`, `SerializedMapData`, `MapData`, `MapLayerData`, `MapEnvironmentData`, `SerializedMapFogSettings` |
| `Global.GameMap` | `SerializedTileCell`, `SerializedAutoTileCell`, `SerializedTileRow`, `SerializedAutoTileRow` |
| `Global.WorldGameMap` | `WorldMapData`, `WorldRegionData`, `WorldRegionEnvironmentData` |

`SerializedMapData` describes loaded map records, whereas `MapData` describes normalised Actor data and native environment values. The project module `Source.SceneComponents.MapBuilder.MapDataParser` provides shared parsing operations for ordinary maps and streamed child maps:

- `ValidateMapData(data)` checks a `Global.GameMap.SerializedMapData` record against the [map layer-order rules](<../../../Editor User Guide/Tilesets Autotiles and Maps.md#tilesets-and-autotiles>). It raises an error for invalid data without modifying the record.
- `NormaliseActorData(actorData)` returns a new `Global.Data.ActorData` record that preserves `bp` and `tag` and converts `position` to native unsigned cell coordinates (`sf.Vector2u`). Missing positions or coordinates default to zero.

`NormaliseMap` applies both operations to an ordinary map. A streamed region validates its map data when construction starts, then normalises each authored Actor incrementally rather than in one initial pass.

The default world builder reads JSON or LDC terrain into native 8×8 blocks. It applies the current saved terrain changes before building the requested 32×32 geometry chunks. Actor records and other map metadata are delivered incrementally to the Lua logic thread. A custom region factory receives the complete `SerializedMapData` table.

The world facade receives `WorldMapData` and an injected factory matching this signature:

```lua
---@param region Global.WorldGameMap.WorldRegionData
---@param data Global.GameMap.SerializedMapData
---@param priorityRect Global.WorldGeometry.CellRect | nil
---@return Global.WorldGameMap.RegionBuildState
```

`RegionBuildState` exposes build progress, the region payload, and `step`, `prepareActors`, `prepareRect`, `areActorsReady`, `isCellReady` and `isRectReady`. `Global` consumes this interface without importing the project's builder. `Source.SceneComponents.MapBuilder.WorldRegionBuildState.State` extends it with `layerBuildStates` (elements of type `Source.SceneComponents.WorldLayerBuildState`). Project Actor descriptors, persistence records, layer construction state and floor-preview caches stay in `Source`.

Region builders also implement the resource-lifetime contract:

| Member | Contract |
|---|---|
| `waitingForResources` | `true` when the last build step returned because requested resources were pending. A later step can retry; waiting does not mark the region ready. |
| `waitingForGeometry` | The last step is waiting for a requested chunk. Background streaming polls again on a later logic update. |
| `setResourcePriority(priority)` | Updates current pending subscriptions and the priority for dependencies discovered later. The world supplies `1` for Active or explicitly forced regions and `0` for Prepared regions. |
| `resolvePendingResources()` | Synchronously finishes already-discovered pending resource loads for an explicit drain. It does not advance layer construction, Actors or publication; those proceed through normal builder steps. |
| `cancel()` | Releases resource subscriptions and closes the construction coroutine. Safe to call repeatedly when publication is cancelled, the region is evicted or the world is disposed. A cancelled builder cannot advance again. |

Texture loading during map and region construction follows these rules:

- **Ordinary maps** queue distinct tilesets via `TextureManager.request` and autotiles via `TextureManager.requestAutoTile` across all layers before resolving them for layer construction.
- **Streamed regions** request tilesets via `TextureManager.request` and autotiles via `TextureManager.requestAutoTile` as dependency scanning discovers them, including autotiles introduced by saved terrain changes (runtime terrain edits likewise resolve autotiles through `requestAutoTile`). The default builder collects dependencies across layers before constructing those layers, reuses duplicate requests and reads autotile frame counts only after the textures are ready. Authored, added and moved Actors use the same request queue for their Blueprint class texture and any instance texture override. [TextureManager](<../Core Modules/GlobalCore/Resource Managers.md#texturemanager>) owns the request, atlas-preparation, error and memory semantics.
- **Background streaming budgets:** A resource wait ends the current builder step, and a waiting region is attempted at most once per logic update so other regions retain budget. Required texture failures propagate rather than producing a partial layer.
- **Synchronous drains:** `ensureRegionLoadedAt` and explicit viewport preparation resolve pending resources while draining the builder, whereas background preparation uses its normal time budget.

## GameMap

**Inherits:** `GlobalCore.GameMapBase`

A `getGameMap` output connects to parameters declared as `GlobalCore.GameMapBase`, including `Camera.setMap`. `setTerrainTile` and `setTerrainTiles` expose Blueprint execution pins because they modify terrain, and their result pins report the changes.

### Properties

| Field | Type | Default | Notes |
|---|---|---|---|
| `HideDisconnectedRegions` | `bool` | `false` | — |
| `DefaultCoverAlpha` | `int` | — | — |
| `MapViewRect` | `sf.IntRect` | `nil` | Full logical screen when unset. |

### Composite-world facade

For world manifests, `WorldGameMap` exposes world coordinates backed by a native sparse-region index that supplies passability, Dir4, materials and terrain for placed children. Holes are passable, and queries do not load distant children. If a script moves an Actor directly to an unprepared child cell, the Actor sleeps while that child streams and rejoins it once the destination cell is ready; ordinary colliding movement still requires destination cells to be ready.

- `getTilemap()` returns sparse backing storage rather than a flattened world.
- `getActorByTag` performs no I/O and searches Active or previously activated resident roots.
- When you attach a child to an Actor already registered in the world, call `map:spawnActor(child, layer)` to register the child on its layer. The child sleeps and wakes with the root of the tree. On reactivation it keeps its own layer and draws after its parent if both share that layer. `ChildActorComponent` handles this registration automatically. Recording a [child’s position](<../../Default Gameplay/Runtime Data Configuration and Saves.md#child-actor-persistence>) in another region leaves the root in its current region.
- `getGameplayCellRect()` returns a copied cell rectangle without loading regions: full bounds for an ordinary map, or Active bounds for a world map (falling back to visible bounds until the Active area exists).
- `prepareViewportAt` queues the required camera neighbourhood's cold child maps together, reuses reads already in flight, completes their Actors and publication, and renders the destination before returning. Surrounding placements continue streaming asynchronously; failures in a required child, Actor or publication propagate.

### Rendering and fog

Ordinary maps, composite worlds and floor previews delegate map content to the shared native `MapRenderer`. The game adapter preserves Actor callbacks, particles, billboards, layer effects and ordinary-map player cover. World regions draw in global layer order, and their Actor lights and tile blockers share world coordinates so lighting crosses placement boundaries.

An Actor’s `Engine.LightComponent` supplies its point light. Use `getAmbientLight` and `setAmbientLight` for ambient light.

Each `GameMap` owns a separate fog controller. The runtime Lua methods `getFogSettings()` and `setFogSettings(settings)` read a copy of or replace its `Engine.MapFogSettings`. `getRegionFogSettings(path)` returns a world child's settings, or `nil` when it has no resident configuration.

> **Note:** Mutating a settings value returned by `getFogSettings()` does not modify the map. Pass the updated value to `setFogSettings(settings)`.

### Map change notifications

In Lua, load `local keys = require("Enums.MapEventKey")`. For example, `local token = Engine.subscribe(keys.ActorVisualChanged, handler)` calls `handler(actor)` synchronously on each change. Call `Engine.unsubscribe(token)` when the listener is no longer needed.

| Key | Payload | When it fires |
|---|---|---|
| `ActorVisualChanged` | Actor | An Actor joins, leaves or changes maps, or its parent, own visibility, destruction state or texture rectangle size changes on the map. Moving or changing only the frame origin does not trigger it. |
| `AbilitySystemRevisionChanged` | Component owner | An ability system with an owner changes revision. |
| `RenderScaleChanged` | `nil` | The effective render scale changes. |
| `TileLayerShown` | `nil` | A layer becomes visible or `addLayer` replaces a layer of the same name. Check the current visibility of the relevant layer. |
| `PlayerChanged` (`MapPlayerChanged`) | Map | `setPlayer` changes the map's Player. |

Use the Lua method `map:requestRenderUpdate(callback)` to combine changes before drawing. The map calls `callback(map)` once before its next camera or off-screen content draw, even if you submit the same function several times. Callback order is unspecified. Requests made during the callbacks wait for the following draw.

Call `map:cancelRenderUpdate(callback)` with the same function to cancel a pending request. Once the map has collected the callbacks for the current draw, cancellation leaves that batch unchanged.

### Actor visibility

`getAllActors` and tag lookups include hidden instances. Position and range queries, collision, overlap and pathfinding exclude Actors hidden by their own `visible` flag or by an ancestor's. Rendering also excludes their attached lights and light blocking.

The Game project filters hidden Actors from enemy lists and movement hazards. Visibility changes refresh cached danger before the next query without waiting for a Tick.

### Layer visibility at runtime

Layers on ordinary maps are visible by default. Use `map:setLayerVisible("bridge", false)` to hide the `bridge` layer and `map:setLayerVisible("bridge", true)` to show it again. `map:isLayerVisible("bridge")` returns the current layer flag. Both methods raise an error if the layer does not exist.

Hiding a layer removes it from view and excludes its terrain from movement checks. The map stops updating its Actors and skips them in position and range queries, collision, overlap and pathfinding. They receive no `onCollision` or `onOverlap` events. You can still find them by tag or through `getAllActors()`.

Hiding a layer keeps its Actors alive and preserves their individual `visible` flags. Restoring the layer does not trigger another `onCreate` event. For example, a hidden chest on the bridge remains hidden when the bridge reappears.

Changes apply to this map instance. To restore the bridge after a floor change or loading a save, store its state in a game variable. Place an Actor on a layer that stays visible. In its `onCreate` event, read the variable and pass it to [SetLayerVisible](<../../Node Functions/GameMap.md#gamemap>).

### Disconnected regions

`GameMap.HideDisconnectedRegions` enables native region hiding for ordinary finite maps. Configure its startup value with [`hideDisconnectedRegions` in Magic Tower Gameplay](<../../../Game Templates/Magic Tower/Gameplay Configuration and Saves.md#shared-gameplay-configuration>), set the module default before constructing maps, or call `setHideDisconnectedRegions(enabled)` on an existing map. `GameMap` skips this default for `sparseWorldConfig`; calling the native setter with `true` on a sparse world raises an error.

Tile connectivity and replacement follow these rules:

- **Connectivity:** Regions use four-way connectivity based solely on tile passability, determined by the topmost visible layer with tile content in each cell. Map edges bound connectivity; doors and other Actors do not divide regions.
- **Wall tiles for cover** come from pairs of impassable cells that share an edge and have identical tiles and autotiles on every visible layer. On maps with only one region or no matching pair, every wall can provide cover.
- **Passable cells** stay visible in the observer’s region. Elsewhere they copy the layers of the nearest eligible wall, preserving textures, autotile shapes and animation. Distance counts horizontal and vertical steps (Manhattan distance). Ties favour the topmost wall, then the leftmost.
- **Isolated decorations** are walls ineligible for cover, such as the sides of a shop front. Each decoration is visible only in the region sharing the most edges with it. Other regions show the nearest eligible wall in its place. A tie favours the region whose adjacent floor cells share more edges with other decorations. If the tie persists or no floor touches the decoration, it remains visible everywhere.
- **Missing observer:** Without a valid observer (no player, an out-of-bounds position or an impassable observer cell), all passable cells and all Actors are hidden while walls stay visible. Previews supply an explicit observer cell.

Actor visibility follows these geometric rules:

- **Passable anchors:** Actors anchored on passable cells follow their anchor cell's region.
- **Impassable anchors:** The Actor's local image rectangle is transformed by its position, translation, origin, rotation and scale; the resulting quadrilateral must overlap a visible passable cell with positive area (touching an edge is insufficient). Images entirely inside walls or with zero area stay hidden. This allows wall-mounted torches to follow the room their graphics enter.
- **Hierarchy and extent:** The test is geometric rather than per-pixel alpha, and an image spanning multiple regions draws in full whenever it overlaps the visible region. Every ancestor must independently pass the rule and its own `visible` flag; a hidden parent hides all descendants.

Entering a region reveals it and leaving hides it again without storing exploration state in saves. Rendering suppresses hidden-region Actors, their descendants, attached particles and lights, and damage text in hidden cells, without altering Actor `visible` flags, terrain data, collision, pathfinding or events. Enemy Book filters through `isActorVisibleOnMap(actor)` before grouping enemies.

Terrain edits, layer visibility changes and observer movement take effect on the next visibility query, even before drawing. Actor cell queries respect overrides of `getMapPosition()`. See [GameMapBase](<../Core Modules/GlobalCore/Map and Fog.md#gamemapbase>).

### Functions and events

The map delegates `findPath(start, goal, actor, excludedAnchors?)` to the Actor's Lua `findPathResult(start, goal, excludedAnchors, self)` implementation and returns its step offsets. Lua can request the full result with `map:findPathResult(start, goal, actor, excludedAnchors?)`. Actors without `findPathResult` return empty paths.

Custom Lua pathfinders can call `map:preparePathTransitionQuery(actor, start, goal)` for a synchronous test of adjacent cells, `(fromX, fromY, toX, toY) -> boolean`. It considers terrain, directional edges and Actor footprints. On a `WorldGameMap`, it returns `nil` if either endpoint is unready.

During transit, automatic paths avoid non-blocking Actors with an implemented `onOverlap`. If the host implements only `onInstanceOverlap`, avoidance applies only to cells occupied by its instances. Start and goal cells are exempt from transit avoidance. This lets a player deliberately walk onto a trigger without crossing it on another route.

Use [sprite instance queries](<../Core Modules/GlobalCore/Map and Fog.md#sprite-instance-queries>) to identify a specific image. Pass a mouse or touch position in display pixels to `screenToWorldPosition` or `pickInstanceAtScreenPosition`. Both account for display scale, the map viewport and the camera. Both return `nil` outside the viewport or without a camera.

In a map scene, this highlights the topmost instance under the pointer.

```lua
local Engine = require("Engine")
local Maps = require("GlobalFunctions.GameMap")

local map = Maps.GetCurrentGameMap()
if map ~= nil then
    local hit = map:pickInstanceAtScreenPosition(Engine.Input.getMousePosition())
    if hit ~= nil and hit.component ~= nil then
        hit.component:setInstanceColor(hit.instanceId, sf.Color.Yellow)
    end
end
```

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `getPlayer` | — | `player: Engine.Actor` | Pure. |
| `setPlayer` | `player: Engine.Actor` | — | Exec (`default`). |
| `getAllActors` | — | `actors: Engine.Actor[]` | Pure. |
| `getActorsByPosition` | `position: sf.Vector2i` | `actors: Engine.Actor[]` | Pure. |
| `getActorByLayerAndPosition` | `layer: string`, `position: sf.Vector2i` | `actor: Engine.Actor` | Pure. |
| `getActorsByRange` | `position: sf.Vector2i`, `radius: int` | `actors: Engine.Actor[]` | Pure. |
| `getActorByTag` | `tag: string` | `actor: Engine.Actor` | Pure. |
| `isPassable` | `actor: Engine.Actor`, `targetPosition: sf.Vector2i` | `passable: bool` | Pure. |
| `spawnActor` | `actor: Engine.Actor`, `layer: string`, `emitCreateEvent: bool = true` | — | Exec (`default`). |
| `createActor` | `actorClass: Engine.Actor`, `layer: string`, `kwargs: any`, `emitCreateEvent: bool = true` | `actor: Engine.Actor` | Exec (`default`). |
| `destroyActor` | `actor: Engine.Actor` | — | Exec (`default`). |
| `screenToWorldPosition` | `position: sf.Vector2i` | `point: sf.Vector2f?` | Pure. Returns world pixels. |
| `pickInstanceAtScreenPosition` | `position: sf.Vector2i` | `hit: Engine.InstancedSpriteHit?` | Pure. Returns `nil` if nothing is hit. |
| `getCamera` | — | `camera: GlobalCore.Camera` | Pure. |
| `setCamera` | `camera: GlobalCore.Camera` | — | Exec (`default`). |
| `getTilemap` | — | `tilemap: Engine.Tilemap` | Pure. |
| `isLayerVisible` | `layerName: string` | `visible: bool` | Pure. |
| `setLayerVisible` | `layerName: string`, `visible: bool` | — | Exec (`default`). |
| `getTerrainTile` | `layerName: string`, `position: sf.Vector2i` | `tileID: any` | Pure. |
| `getTerrainTilePositions` | `layerName: string`, `tileID: any` | `positions: sf.Vector2i[]` | Pure. |
| `setTerrainTile` | `layerName: string`, `position: sf.Vector2i`, `tileID: any` | `success: bool` | Exec (`default`). |
| `setTerrainTiles` | `layerName: string`, `positions: sf.Vector2i[]`, `tileID: any` | `positions: sf.Vector2i[]` | Exec (`default`). |
| `getAmbientLight` | — | `ambientLight: sf.Color` | Pure. |
| `setAmbientLight` | `ambientLight: sf.Color` | — | Exec (`default`). |
| `getSize` | — | `size: sf.Vector2u` | Pure. |
| `getTopMaterial` | `pos: sf.Vector2i` | `topMaterial: string?` | Pure. |
| `findPath` | `start: sf.Vector2i`, `goal: sf.Vector2i`, `actor: Engine.Actor`, `excludedAnchors: sf.Vector2i[] = {}` | `path: sf.Vector2i[]` | Pure. |
| `isPathfindingPassable` | `actor: Engine.Actor`, `targetPosition: sf.Vector2i` | `passable: bool` | Pure. |
| `hasPathBlockingOverlapActor` | `actor: Engine.Actor`, `targetPosition: sf.Vector2i` | `hasActor: bool` | Pure. |
| `getScene` | — | `scene: GlobalCore.SceneBase` | Pure. |
| `addCommonTip` | `text: string` | — | Exec (`default`). |
| `addDamageText` | `text: string`, `position: sf.Vector2f` | — | Exec (`default`). |
