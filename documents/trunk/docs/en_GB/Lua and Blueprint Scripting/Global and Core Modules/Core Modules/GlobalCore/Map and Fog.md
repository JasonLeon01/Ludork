# GlobalCore: Map and Fog

This page documents native map services, fog and panorama controllers, shared and static-preview map rendering, and composite-world streaming state. Instance method tables omit the implicit `self` receiver exposed as the first Blueprint target pin; static methods and constructors take no receiver.

## FogController

Construct one `GlobalCore.FogController` per map session with `GlobalCore.FogController.new()`. The controller owns the fog configuration while the shared renderer owns the GPU resources. The Game project attaches a separate controller to each `GameMap`, so configuring one map never overwrites another map's fog.

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `new` | — | `GlobalCore.FogController` | Static. |
| `applyFromMapData` | `settings: Engine.MapFogSettings` | — | Replaces the base configuration while keeping existing world regions. |
| `applyWorldFromMapData` | `settings: Engine.MapFogSettings` | — | Lua only. Starts a world configuration by clearing prior regions. |
| `setWorldRegionFog` | `key: string`, `cellRect: sf.IntRect`, `settings: Engine.MapFogSettings` | — | Lua only. Sets regional fog clipped to `cellRect`. |
| `removeWorldRegionFog` | `key: string` | — | Lua only. |
| `clearFog` | — | — | Clears both base and regional fog configuration. |
| `getSettings` | — | `Engine.MapFogSettings` | Returns a copy of the base settings. |
| `getWorldRegionSettings` | `key: string` | `Engine.MapFogSettings \| nil` | Lua only. Returns a settings copy or `nil`. |

Fog has no global `update` or `drawOverlay` calls:

- **Procedural rendering:** Map composition samples GPU procedural noise in world coordinates at the frame's absolute time, after material and light composition and before foreground weather and particles. No fog texture path is required.
- **World layering:** Base world fog composes first, followed by resident child fog clipped to its placement in stable placement order. Matching settings and time produce seamless noise across neighbouring placements.
- **Lighting:** Lit fog samples scene ambient and direct light; unlit fog renders its configured colour. See [Engine.MapFogSettings](<../Engine/Maps and Materials.md#mapfogsettings>) for fields and defaults.

## PanoramaController

Manages the panorama background underlay rendered behind the map. All methods are static.

### Functions and events

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `applyFromMapData` | `mapData: GlobalCore.MapPanoramaSettings` | — | Static. |
| `clear` | — | — | Static. |
| `isActive` | — | `bool` | Static. Pure. |

`MapPanoramaSettings` accepts a Lua table with a `panorama` string field:

- A missing or `nil` `panorama` defaults to `""`, which disables the underlay.
- Extra map fields are ignored; an invalid type raises an error.
- `applyFromMapData` and `applyWorldFromMapData` share this configuration. A non-blank path loads the texture immediately and propagates load failures.

`getPath()` returns the current panorama path. Panorama rendering runs through the shared compositor with Cover scaling and Camera-dependent scrolling.

## GameMapBase

Provides native passability caching, Actor occupancy tracking, directional edge queries and disconnected-region visibility for maps.

- **Independent caches:** Terrain passability and active Actor occupancy are cached separately. Actor creation, destruction, view synchronisation and world sleep or wake update occupancy without rebuilding the terrain grid.
- **Incremental sync:** Synchronisation removes Actors leaving the active view and updates only added Actors or changed footprints, keeping unchanged occupancy and the relative order of retained Actors. Hidden Actors stay registered and apply their current visibility during queries.
- **Cache maintenance:** `rebuildPassabilityCache(size)` rebuilds terrain passability, refreshes Actor occupancy and returns the terrain boolean grid (or an empty grid for a sparse world). `invalidatePassabilityCache()` marks terrain passability and disconnected-region visibility for refresh without clearing Actor occupancy; the Game project's terrain-editing APIs call it automatically.
- **Manual occupancy updates:** After manually changing an active Actor's map position or bounds, call `updateActorOccupancy(actor)` to refresh its occupied cells. It does not register an Actor absent from the active view (including a sleeping world Actor). Lifecycle and batch updates flush pending occupancy before subsequent Actor queries.

### Functions and events

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `playParticleOnce` | `particleKey: string`, `worldPosition: sf.Vector2f`, `parameters: table<string, number\|sf.Color\|sf.Vector2f> = nil`, `sourcePosition: sf.Vector2f = nil` | `float`, `Engine.AnimationTimeTag[]` | Plays one cycle at a fixed position in world pixels. The Blueprint selector uses `Enums.Particle`. |
| `generateDataFromMap` | `size: sf.Vector2u`, `materialMap: any[][]`, `smooth: bool` | `sf.Texture` | — |
| `rebuildPassabilityCache` | `size: sf.Vector2u` | `bool[][]` | — |
| `updateActorOccupancy` | `actor: Engine.Actor` | — | — |
| `getActorsAt` | `x: int`, `y: int` | `Engine.Actor[]` | — |
| `getActorsInRange` | `x: int`, `y: int`, `radius: int` | `Engine.Actor[]` | — |
| `getCollisionAt` | `x: int`, `y: int`, `selfActor: Engine.Actor` | `Engine.Actor[]` | — |
| `getOverlapsAt` | `x: int`, `y: int`, `selfActor: Engine.Actor` | `Engine.Actor[]` | — |
| `setTilemap` | `tilemap: Engine.Tilemap` | — | — |
| `syncActorsRef` | `actors: any` | — | — |
| `setHideDisconnectedRegions` | `enabled: bool` | — | — |
| `setVisibilityObserver` | `position: sf.Vector2i? = nil` | — | — |
| `isCellVisible` | `position: sf.Vector2i` | `bool` | Pure. |
| `isActorVisibleOnMap` | `actor: Engine.Actor` | `bool` | Pure. |
| `getVisibilityRevision` | — | `int` | Pure. |

`playParticleOnce` takes a case-sensitive key relative to `Data/Particles` without the extension. It disables looping and prewarming for this instance only, preserving bursts within the cycle and texture frame playback. It returns the largest `delay + duration` in seconds among enabled independent visual tracks, followed by the effect's time tags in chronological order. Neither sound clip duration nor a fading ribbon tail adds to the returned time. An empty key or a valid resource without enabled independent visual tracks returns `0` and an empty list; an enabled [sound track](<../../../../Editor User Guide/Common Particles.md#sound-tracks>) with events but no such visual track raises an error, as do invalid non-empty keys and non-finite coordinates. Sound tracks play once at `worldPosition`, and live particles finish naturally unless the map changes or the scene exits.

The optional third argument supplies initial [named parameters](<../Engine/Time Rendering and Particles.md#emitter>) for this playback only; an unknown key, mismatched value type or invalid value raises an error. In the Magic Tower template, this call tints the sparks and embers, halves the spark count and reduces the shockwave’s displacement to half strength:

```lua
local duration, tags = map:playParticleOnce("Sparks", position, {
    HitTint = sf.Color.new(255, 180, 120, 255),
    Intensity = 0.5,
    Size = 1.2,
    DistortionStrength = 0.5,
})
```

The optional fourth argument gives the attack origin in world pixels. For [arcs](<../../../../Editor User Guide/Common Particles.md#ribbons-and-trails>), the angle from that origin to `worldPosition` is added to `rotationOffset` (omit it or pass the target position to keep the configured direction; sprites keep their own direction). Pass `nil` for the parameter table when only the origin is needed:

```lua
local duration, tags = map:playParticleOnce("SwordSlash", targetCentre, nil, attackerCentre)
```

This call does not return an emitter handle. To update a moving target, use an Actor’s `EmitterComponent` or a UI `EmitterView` and [set a named target](<../Engine/Time Rendering and Particles.md#emitterforcefield>) on its emitter.

Runtime-only methods (`metadata = false`) cover synchronous path-transition queries (`_createPathTransitionQuery`), sparse-region readiness, the 1-based `getSparseWorldRegionIndexAt(position)`, and region installation and removal.

### Sprite instance queries

Use these methods on the current map to identify individual [sprite instances](<../Engine/Gameplay Types.md#instancedspritecomponent>). A hit identifies the host Actor, component and stable `instanceId`. Keep the component and ID together because different components can issue the same ID. Lists include each instance once, even if it touches several cells.

`cell` and `position` use zero-based map cells. Other coordinates, dimensions and radii use logical world pixels. Tests use the axis-aligned bounds of each transformed frame, including transparent pixels. Material vertex displacement affects drawing only. Queries skip hidden instances, frames without a texture or with zero area, hidden layers and hidden or inactive hosts.

| Method | Parameters | Returns | Behaviour |
|---|---|---|---|
| `getInstanceHitsAt` | `cell: sf.Vector2i` | `Engine.InstancedSpriteHit[]` | All instances occupying the cell, across visible layers. |
| `pickInstance` | `point: sf.Vector2f` | `Engine.InstancedSpriteHit?` | The topmost instance at the point, or `nil`. |
| `getInstanceHitsInRect` | `rect: sf.FloatRect` | `Engine.InstancedSpriteHit[]` | All instances sharing positive area with the rectangle. |
| `getInstanceHitsInCircle` | `center: sf.Vector2f`, `radius: float` | `Engine.InstancedSpriteHit[]` | All instances intersecting the disc, including those that only touch its edge. |
| `getInstanceHitsOverlappingActor` | `actor: Engine.Actor` | `Engine.InstancedSpriteHit[]` | All instances intersecting the Actor’s main sprite or its instances. Excludes the Actor and its descendants. |
| `traceInstanceSegment` | `start: sf.Vector2f`, `end: sf.Vector2f` | `Engine.InstancedSpriteHit?` | The nearest intersection from `start` to `end`, or `nil`. The topmost instance wins a tie. |
| `getInstanceCollisions` | `actor: Engine.Actor`, `position: sf.Vector2i` | `Engine.InstancedSpriteHit[]` | Instances blocking the Actor’s footprint at the attempted destination. Requires collision enabled on both Actors. |
| `getInstanceOverlaps` | `actor: Engine.Actor` | `Engine.InstancedSpriteHit[]` | Instances sharing cells with the Actor at its current position, regardless of collision settings. |

The six spatial queries from `getInstanceHitsAt` through `traceInstanceSegment` are pure Blueprint nodes with data pins only. They can hit the part of a loaded, visible instance outside the map. Movement and pathfinding stay within map bounds. Queries do not load additional regions.

**Cell, point, area and segment queries** use `isActorVisibleOnMap`, including disconnected-region visibility. Results follow front-to-back draw order. Within a layer the last drawn Actor comes first, then its most recently added instance. These queries still work with collision disabled. `blocking` reports the host’s `collisionEnabled` setting. Coordinates must be finite, and negative dimensions or radii raise an error.

The hit’s `point` is the selected point, the first intersection along a segment, or the point on or inside the instance nearest the circle’s centre. For a rectangle, Actor or cell, it is the centre of the intersecting area.

**Movement queries** use the highest occupied layer in each tested cell, excluding the mover and its descendants. Region masking affects the image only. Within a cell, collisions follow reverse draw order and overlaps follow draw order. The first matching cell supplies `cell`, and `point` is the centre of its intersection with the instance. A collision hit has `blocking = true`, an overlap hit has `blocking = false`.

Instance edits refresh occupancy automatically. Gaps between instances remain clear. A host with no main sprite occupies only the cells covered by its instances. The Actor queries `getActorsAt`, `getActorsInRange`, `getCollisionAt` and `getOverlapsAt` still report the host once.

### Region visibility

For ordinary finite maps, the visibility APIs operate as follows:

- `setHideDisconnectedRegions(enabled)` enables or disables region hiding (`getHideDisconnectedRegions()` is a runtime-only getter).
- `setVisibilityObserver(position)` accepts an `sf.Vector2i` cell for previews; passing `nil` resumes following the player.
- `isCellVisible(position)` returns `true` for an impassable cell even when the renderer replaces its decoration with wall tiles. For a passable cell, it reports whether its region is visible.
- `isActorVisibleOnMap(actor)` checks the Actor and every ancestor against their visibility flags and region rules: passable anchors use their region, while impassable anchors require the transformed image rectangle to overlap a visible passable cell.
- `getVisibilityRevision()` returns the current revision for display and preview caches, tracking terrain edits even while hiding is disabled. Visibility queries flush pending updates before returning.

Terrain edits rebuild connectivity and replacement sources. Moving within one region reuses the mask; crossing into another region or toggling hiding swaps separate display layers without modifying the underlying tilemap, reusing renderer resources and layer occlusion state so only lights affected by changed cells redraw. For selection rules and gameplay effects, see [Global.GameMap](<../../Global APIs/GameMap.md#disconnected-regions>).

## Shared map rendering

`GlobalCore.GameMapRenderer` adapts live map and Actor state to Core `MapRenderer`:

- `renderFrame(ambientLight, time, applyPlayerCover, materialRevision, drawLayerEffects, drawOverlay)` renders materials, lighting, reflection, panorama and fog. It collects the displacement of Actor emitters and one-shot effects for [Camera composition](<Camera and Focus.md#camera>).
- `drawLayerEffects(layerName, target, states)` runs once per layer per frame, and `drawOverlay()` runs once per frame for component overlays. Both callbacks draw only in the main view and are excluded from reflections; gameplay advances during normal updates.
- `drawContent` preserves supplied render states for offscreen drawing.
- `prewarm(ambientLight, time)` renders a full lit frame to the renderer's offscreen target when called explicitly (normal map and world rendering do not invoke it automatically); `setFogController(controller)` attaches the map fog controller and `setLayerOrder(names)` tracks world layer changes.

Wait for `renderFrame`, `drawContent` or `prewarm` to return before calling any of them again on the same renderer. For example, starting another frame from `drawOverlay` raises an error. Draw the overlay in the current frame or schedule the next render after the callback returns and the frame finishes.

For the shared renderer and editor preview data flow, see [PreviewHost: Architecture and Data Flow](<../../../../PreviewHost/Architecture and Data Flow.md>). For editor display options, see [Map and World Previews](<../../../../PreviewHost/Map and World Previews.md>).

## Static preview rendering

`GlobalCore.PreviewSprite` and `GlobalCore.GameMapRenderer` are runtime-only Lua APIs (`metadata = false`) and do not create Blueprint nodes. `PreviewSprite.new(table)` accepts these fields:

| Field | Type | Default | Description |
|---|---|---|---|
| `layer` | `string` | — | Target layer name. |
| `texture` | `sf.Texture \| nil` | `nil` | The retained texture. With `nil` the main sprite is skipped, but the record keeps its transform and parent role. |
| `instancedSpriteComp` | `Engine.InstancedSpriteComponent \| nil` | `nil` | An optional sprite group, drawn even when the main sprite has no texture. |
| `rect` | `sf.IntRect` | — | Source rectangle in texture pixels. |
| `position` | `sf.Vector2f` | — | Pixel anchor in map coordinates. |
| `mapPosition` | `sf.Vector2i` | — | Cell used for region-visibility checks. |
| `translation` | `sf.Vector2f` | — | Pixel display offset. |
| `rotation` | `float` | `0` | Rotation in degrees. |
| `scale` | `sf.Vector2f` | `[1, 1]` | Scale factors. |
| `origin` | `sf.Vector2f` | — | Pixel origin. |
| `visible` | `bool` | `true` | Record's own visibility flag. |
| `parentIndex` | `int` | `-1` | Zero-based index of an earlier parent record, or `-1` for a root. |
| `surfaceProperties` | [`Engine.SurfaceProperties`](<../Engine/Maps and Materials.md#surfaceproperties>) | `{}` | Hue, opacity, light blocking and lighting weight. |
| `material` | `string` | `""` | Material resource path. |
| `materialParameters` | `Dict[string, any]` | `{}` | Per-instance material parameter overrides. |

Static preview installation and updates follow these rules:

- `renderer:setPreviewSprites(records)` requires a renderer created with `previewOnly = true`. It retains display resources and preserves record order within each configured layer. Parents must precede children; invalid parent indices fail without replacing the installed records. Passing an empty array draws no static sprites; before records are installed, the renderer uses its ordinary Actor rendering contract.
- `renderer:setPreviewVisibility(flags)` requires installed records and one boolean per record in matching order. It updates each record's own visibility, while effective visibility also applies ancestors and map region rules. Geometry is already resolved into map coordinates; `parentIndex` controls visibility rather than transform composition.
- Static material drawing uses the current frame, instance parameters and supplied absolute time (`0` for floor previews), combining sprite and caller transforms including world offsets. An invalid material raises an error. The native-only `GameMapBase::isSpriteVisibleOnMap(position, bounds, transform)` shares the geometry visibility test with live Actors and is not bound to Lua.

## WorldStreamingState

Tracks demand queues, Camera ordering, LRU cache accounting, eviction and streaming statistics for composite worlds using 1-based region indices. All methods are runtime-only (`metadata = false`); Blueprint uses contextual world-map nodes.

- **Enums:** `WorldRegionState` exposes `Unloaded`, `Reading`, `Prepared`, `Active` and `Dormant`. `WorldRegionDemand` exposes `None`, `Prepared` and `Active`.
- **Priority ordering:** Camera ordering places Active regions first, then orders by squared centre distance, breaking ties by region index.
- **Lua loop integration:** Lua calls `updateCameraCenter` and `updateDemand`, consumes `takeReadBatch` and `takePublishItem`, reports read and publish completion or cancellation, marks activation, deactivation and eviction, and queries `getEvictionList` and `getStats`. Files, builders and payloads stay Lua-owned.
