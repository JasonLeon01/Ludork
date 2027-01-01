# Engine: Gameplay Types

This page documents core gameplay object types under `Engine`: `Actor`, `BPBase`, `Character`, `Component`, `InstancedSpriteComponent`, `BillboardComponent` and `LightComponent`. Instance method tables omit the implicit `self` receiver exposed as the first Blueprint target pin; static methods and events take no receiver.

## Actor

Map entity owning the sprite, transform, material, hierarchy and components.

A map position is measured in tiles. `getMapPosition()` and `getRelativeMapPosition()` return floating-point coordinates, and `setMapPosition()` and `setRelativeMapPosition()` accept fractional tiles. For tile queries, `getMapCell()` rounds each coordinate down, so `(-0.2, 1.75)` occupies cell `(-1, 1)`. `getPosition()`, `setPosition()` and the immediate transform offset `move()` use logical pixels. For motion over time, see [Global.BaseActor](<../../Global APIs/BaseActor.md>).

When a child Actor follows its parent, its logical position is the sum of its immediate parent’s `getPosition()` and its own `getRelativePosition()`. Calling `setTranslation()` shifts the Actor’s sprite and collision bounds, which can change the cells returned by `getOccupiedMapCells()`. The Actor’s logical position, its `getMapCell()` result and the positions of its descendants stay the same.

- **Materials:** Each Actor keeps its [built-in surface properties](<Maps and Materials.md#surfaceproperties>) when you change or clear `material`. Changing the material path clears the previous graph’s `materialParameters`, and parameter writes validate against the selected graph; see [Material resources](<Maps and Materials.md#material-resources>).
- **Material bounds:** The Lua-only `getMaterialBounds()` (`metadata = false`) returns world-space visual bounds including the material's declared maximum vertex displacement and the Actor transform. Capture effects use these bounds to avoid clipping displaced pixels without altering collision bounds or occupied map cells.
- **Hierarchy:** `collectTree()` (`metadata = false`) returns a root-first BFS snapshot preserving child order and ownership, raising an error on duplicates or cycles.
- **Visibility:** `visible` defaults to `true`. `isVisibleInHierarchy()` checks the Actor, its ancestors and their map layers. An invisible Actor keeps its instance, lifecycle and Tick behaviour but skips drawing, attached lights and light blocking, collision, overlap and pathfinding obstruction.
- **Layer visibility:** Use `actor:isLayerHierarchyVisible()` in Lua to check only the Actor's and its ancestors' map layers. It returns a boolean and ignores the Actors' own flags, so a hidden child can detect when its layer is available again.
- **Update snapshots:** Each update phase visits the Actors present when that phase begins. If a callback adds an Actor, it can first run in the next phase. Removing an Actor from the map or destroying it skips its remaining callbacks in the current phase.
- **Visibility writes:** Lua `actor.visible` reads or writes only the Actor’s own flag. In C++, use `getOwnVisible()` and `setOwnVisible(value)`. The virtual methods `getVisible()` and `setVisible(value, applyToChildren = true)` support overrides. The default setter also updates descendants, even if the parent’s flag already matches; pass `false` to preserve their flags.
- **Footprint queries:** `getOccupiedMapCellsAtMapPosition(mapPosition)` computes the Actor footprint placed at `mapPosition * CellSize`, keeping current origin, translation, rotation and scale while excluding fractional in-cell offset (empty bounds return the requested cell). `getOccupiedMapCells(worldPosition)` floors `worldPosition / CellSize` to a cell and queries that footprint; omitting `worldPosition` reports the live footprint including cells crossed during motion.
- **Texture path in editor:** `texturePath` stores a `/Game/Assets/...` path, opening `Assets/Characters` by default. The **From Tileset** checkbox tracks whether the path sits under `/Game/Assets/Tilesets`: checking it rewrites `/Game/Assets/Characters/...` to the matching relative path under `/Game/Assets/Tilesets`, clearing it restores `/Game/Assets/Characters`, and reopening the Actor restores the checkbox from the stored path.

### Actor-scoped operations

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `trackAsyncOperation` | `operation: Engine.AsyncOperation` | — | Lua only. Registers an operation to cancel when the Actor is destroyed, released or changes map; cancels immediately if the Actor is already destroyed. |
| `cancelAsyncOperations` | — | — | Lua only. Cancels registered operations without stopping their underlying animations. |

### Properties

| Field | Type | Default | Notes |
|---|---|---|---|
| `scriptMixin` | `bool` | `false` | Blueprint only. |
| `scriptPath` | `string` | `""` | Blueprint only. Visible when `scriptMixin == true`; project path under `Scripts/Mixins` (`*.lua`). |
| `tag` | `string` | `""` | — |
| `switchInterval` | `float` | `0.2` | — |
| `animatable` | `bool` | `false` | — |
| `visible` | `bool` | `true` | — |
| `surfaceProperties` | [`Engine.SurfaceProperties`](<Maps and Materials.md#surfaceproperties>) | `{}` | Hue, opacity, light blocking and lighting weight. |
| `material` | `string` | `""` | Optional `Data/Materials/...json` path. |
| `materialParameters` | `Dict[string, any]` | `{}` | — |
| `collisionEnabled` | `bool` | `false` | — |
| `tickable` | `bool` | `false` | — |
| `speed` | `float` | `64` | Logical pixels per second; used by movement subclasses. |
| `autoSound` | `string` | `""` | Path under `/Game/Assets/Sounds`. |
| `autoSoundInterval` | `float` | `0` | Active when `autoSound ~= ""`. |
| `autoSoundParams` | `Engine.AutoSoundParams` | `{ volume = 100, minDistance = 64, attenuation = 1, loop = false, maxDistance = 0 }` | Active when `autoSound ~= ""`. |
| `texturePath` | `string` | `""` | Path under `/Game/Assets/Characters` (or `/Game/Assets/Tilesets`). |
| `defaultRect` | `sf.IntRect` | `[0, 0, 32, 32]` | Bounds validated against `texturePath`. |
| `defaultTranslation` | `sf.Vector2f` | `[0, 0]` | — |
| `defaultRotation` | `float` | `0` | — |
| `defaultScale` | `sf.Vector2f` | `[1, 1]` | — |
| `defaultOrigin` | `sf.Vector2f` | `[0, 0]` | — |
| `components` | `Engine.Component[]` | `[]` | Lua only. Read-only ordered snapshot. Changing the array leaves the Actor’s list intact. Its entries are live objects. |

### Functions and events

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `findComponentByName` | `name: string` | `component: Engine.Component?` | Pure. Exact, case-sensitive lookup on this Actor. Returns `nil` if absent. See [Component](#component). |
| `getCollisionEnabled` | — | `bool` | Pure. |
| `setCollisionEnabled` | `enabled: bool` | — | Exec (`default`). |
| `isDestroyed` | — | `bool` | Pure. |
| `markDestroyed` | `destroyed: bool` | — | — |
| `update` | `deltaTime: float` | — | — |
| `lateUpdate` | `deltaTime: float` | — | — |
| `fixedUpdate` | `fixedDelta: float` | — | — |
| `getPosition` | — | `pos: sf.Vector2f` | Pure. |
| `getRelativePosition` | — | `pos: sf.Vector2f` | Pure. |
| `getMapPosition` | — | `pos: sf.Vector2f` | Pure. |
| `getMapCell` | — | `cell: sf.Vector2i` | Pure. |
| `getOccupiedMapCells` | `worldPosition: sf.Vector2f = nil` | `cells: sf.Vector2i[]` | Pure. |
| `getOccupiedMapCellsAtMapPosition` | `mapPosition: sf.Vector2i` | `cells: sf.Vector2i[]` | Pure. |
| `getRelativeMapPosition` | — | `pos: sf.Vector2f` | Pure. |
| `getLocalBounds` | — | `sf.FloatRect` | Pure. |
| `getGlobalBounds` | — | `sf.FloatRect` | Pure. |
| `setPosition` | `position: sf.Vector2f` | — | Exec (`default`). |
| `setRelativePosition` | `position: sf.Vector2f` | — | Exec (`default`). |
| `setMapPosition` | `position: sf.Vector2f` | — | Exec (`default`). |
| `setRelativeMapPosition` | `position: sf.Vector2f` | — | Exec (`default`). |
| `move` | `offset: sf.Vector2f` | — | Exec (`default`). |
| `getRotation` | — | `angle: sf.Angle` | Pure. |
| `getRelativeRotation` | — | `angle: sf.Angle` | Pure. |
| `setRotation` | `angle: sf.Angle` | — | Exec (`default`). |
| `rotate` | `angle: sf.Angle` | — | Exec (`default`). |
| `setRelativeRotation` | `angle: sf.Angle` | — | Exec (`default`). |
| `getScale` | — | `scale: sf.Vector2f` | Pure. |
| `getRelativeScale` | — | `scale: sf.Vector2f` | Pure. |
| `setScale` | `factors: sf.Vector2f` | — | Exec (`default`). |
| `scale` | `factor: sf.Vector2f` | — | Exec (`default`). |
| `setRelativeScale` | `scale: sf.Vector2f` | — | Exec (`default`). |
| `getOrigin` | — | `origin: sf.Vector2f` | Pure. |
| `setOrigin` | `origin: sf.Vector2f` | — | Exec (`default`). |
| `getTranslation` | — | `translation: sf.Vector2f` | Pure. |
| `setTranslation` | `translation: sf.Vector2f` | — | Exec (`default`). |
| `setAlignment` | `alignment: sf.Vector2f` | — | Exec (`default`). |
| `getMap` | — | `map_: Engine.ActorMapService` | Pure. |
| `setMap` | `inMap: Engine.ActorMapService` | — | Exec (`default`). |
| `getParent` | — | `Engine.Actor` | Pure. |
| `setParent` | `parent: Engine.Actor` | — | — |
| `getChildren` | — | `Engine.Actor[]` | Pure. |
| `addChild` | `child: Engine.Actor` | — | Exec (`default`). |
| `removeChild` | `child: Engine.Actor` | — | — |
| `getVisible` | — | `visible: bool` | Pure. |
| `isVisibleInHierarchy` | — | `bool` | Pure. |
| `setVisible` | `visible: bool = nil`, `applyToChildren: bool = true` | — | Exec (`default`). |
| `getAnimatable` | — | `animatable: bool` | Pure. |
| `setAnimatable` | `animate: bool = nil`, `applyToChildren: bool = true` | — | Exec (`default`). |
| `getSpriteTexture` | — | `texture: sf.Texture` | Pure. |
| `getTexture` | — | `texture: sf.Texture` | Pure. |
| `setSpriteTexture` | `texture: sf.Texture = nil`, `resetRect: bool = false` | — | Exec (`default`). |
| `setTexture` | `texture: sf.Texture = nil`, `resetRect: bool = false` | — | Exec (`default`). Pass `nil` to clear the main texture and frame without removing the sprite group. An empty `texturePath` override has the same effect. |
| `setTextureRect` | `rectangle: sf.IntRect` | — | — |
| `getTextureRect` | — | `sf.IntRect` | Pure. |
| `getMaterial` | — | `material: string` | Pure. |
| `setMaterial` | `material: string` | — | Exec (`default`). |
| `getMaterialParameter` | `id: string` | `any` | Pure. |
| `setMaterialParameter` | `id: string`, `value: any` | — | — |
| `resetMaterialParameter` | `id: string` | — | — |
| `getMapTag` | — | `string` | Pure. |
| `setMapTag` | `value: string` | — | — |
| `ensureMapTag` | — | — | — |
| `onCreate` | — | — | Event. Exec (`default`). |
| `onTick` | `deltaTime: float` | — | Event. Exec (`default`). |
| `onLateTick` | `deltaTime: float` | — | Event. Exec (`default`). |
| `onFixedTick` | `fixedDelta: float` | — | Event. Exec (`default`). |
| `onDestroy` | — | — | Event. Exec (`default`). |
| `onWorldSleep` | — | — | Event. Exec (`default`). |
| `onWorldWake` | `elapsedSeconds: float` | — | Event. Exec (`default`). |
| `onCollision` | `other: Engine.Actor[]` | — | Event. Exec (`default`). |
| `onOverlap` | `other: Engine.Actor[]` | — | Event. Exec (`default`). |
| `onInstanceCollision` | `other: Engine.Actor`, `hits: Engine.InstancedSpriteHit[]` | — | Event. Exec (`default`). |
| `onInstanceOverlap` | `other: Engine.Actor`, `hits: Engine.InstancedSpriteHit[]` | — | Event. Exec (`default`). |
| `destroy` | — | — | Exec (`default`). |
| `getTickable` | — | `tickable: bool` | Pure. |
| `setTickable` | `tickable: bool = nil`, `applyToChildren: bool = true` | — | Exec (`default`). |
| `intersects` | `other: Engine.Actor` | `intersects: bool` | Pure. |
| `BlueprintEvent` | `object: any`, `objectType: any`, `eventName: string`, `keywordArguments: any = nil`, `onComplete: any = nil` | — | Static. |
| `HasBlueprintEvent` | `object: any`, `eventName: string` | `bool` | Static. |
| `IsBlueprintEventEmpty` | `object: any`, `eventName: string` | `bool` | Static. |
| `GenActor` | `actorModel: any`, `texture: any = nil`, `textureRect: any = nil`, `tag: string = nil` | `any` | Static. |

`onWorldSleep` fires when world streaming removes an Actor from Active simulation; `onWorldWake` fires when it returns to Active simulation with the elapsed dormant duration. Both base implementations are empty, and ordinary maps emit neither event.

## BPBase

Static helpers for checking and dispatching Blueprint events.

### Functions and events

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `BlueprintEvent` | `object: any`, `objectType: any`, `eventName: string`, `keywordArguments: any = nil`, `onComplete: any = nil` | — | Static. |
| `HasBlueprintEvent` | `object: any`, `eventName: string` | `bool` | Static. |
| `IsBlueprintEventEmpty` | `object: any`, `eventName: string` | `bool` | Static. |
| `ExecuteParentEvent` | `object: any`, `classType: any`, `eventName: string`, `arguments: any = nil`, `keywordArguments: any = nil`, `localGraph: any = nil`, `onComplete: any = nil` | `bool` | Static. |

`BlueprintEvent` dispatches an event to the instance with optional named arguments in `keywordArguments`: a connected local event runs its generated method, whereas an unconnected event inherits the next implementation. For latent events, `onComplete` waits for pending operations to finish; cancellation suppresses remaining branches and the completion callback.

## Character

**Inherits:** `Engine.Actor`

Directional four-frame animated Actor (`defaultRect` is excluded from editable Blueprint properties via `InvalidVars: { "defaultRect" }`).

The read-only class constants `Engine.Character.SPRITE_FRAME_COLUMNS` and `SPRITE_DIRECTION_ROWS` are both `4`, counting animation columns and directional rows respectively. The default frame rectangle divides texture width and height by these constants; custom frame rectangles remain supported.

The Lua-only `setMovementPresentation(moving, facingVelocity?)` (`metadata = false`) updates animation presentation before `update(deltaTime)` runs: `moving` selects walk-cycle or idle frames (resetting to column `0` when `false` and `animateWithoutMoving` is `false`), and a non-zero `facingVelocity` (`sf.Vector2f`) updates `direction` along the dominant axis (vertical wins ties) unless `directionFix` is active.

### Properties

| Field | Type | Default | Notes |
|---|---|---|---|
| `direction` | `Engine.Direction` | `0` | Blueprint enum: `Enums.Engine.Direction`. |
| `directionFix` | `bool` | `false` | — |
| `animateWithoutMoving` | `bool` | `false` | — |

### Functions and events

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `setSpriteTexture` | `texture: sf.Texture = nil`, `resetRect: bool = false` | — | Exec (`default`). |
| `setTexture` | `texture: sf.Texture = nil`, `resetRect: bool = false` | — | Exec (`default`). |
| `setTextureRect` | `rectangle: sf.IntRect` | — | Exec (`default`). |
| `update` | `deltaTime: float` | — | — |
| `GenActor` | `actorModel: any`, `texture: any = nil`, `textureRect: any = nil`, `tag: string = nil` | `any` | Static. |

## Component

`Engine.Component` is the base class of the named components configured in [Actor Components](<../../../../Editor User Guide/Actor Components/Overview.md#configuration>). Its `name` is a read-only string. Each Actor has separate instances. Use `actor:findComponentByName(name)` to read or change public members and call methods on one instance. For example, a torch may have a Light named `Lantern`.

Even for a single light or sprite group, use its exact, case-sensitive name from the component list. In Lua, check the returned object with `Class.isInstance`. In a graph, connect the output to a [Cast node](<../../../Blueprint Scripting/Execution Flow Events and Variables.md#typed-connections>) for the required class.

```lua
local Engine = require("Engine")
local lamp = actor:findComponentByName("Lantern")
if Class.isInstance(lamp, Engine.LightComponent) then
    lamp.lightRadius = 48
end
```

Check the concrete type before using a specialised method such as [`Engine.EmitterComponent`](<Time Rendering and Particles.md#emittercomponent>)’s `getEmitter()`. In a Blueprint, check the **Find Component by Name** output with `IsValidValue` before passing the component to `GetAttr` or `SetAttr`.

The engine calls `onAttach(owner)` during map initialisation after the Actor’s `onCreate`. A Lua component overriding it calls `Engine.Component.onAttach(self, owner)` first and returns an array of spawned Actors or `{}`. Returning an array alone does not spawn the Actors.

Game code cannot add, remove, replace, rename, reorder or reattach components. `addChild` and `removeChild` operate on the Actor hierarchy independently.

## InstancedSpriteComponent

**Inherits:** `Engine.Component`

Configure one [instanced sprite component](<../../../../Editor User Guide/Actor Components/InstancedSprite.md>) named `Trees` in the Blueprint. Give it an atlas at least 64 × 32 pixels in size. In `onCreate`, this example adds a sprite to the existing group and changes its frame without changing its ID.

```lua
local Engine = require("Engine")
local group = self:findComponentByName("Trees")
if not Class.isInstance(group, Engine.InstancedSpriteComponent) then
    return
end
local id = group:addInstance(Engine.SpriteInstance.new({
    position = sf.Vector2f.new(64, 32),
    textureRect = sf.IntRect.new(0, 0, 32, 32)
}))
group:setInstanceTextureRect(id, sf.IntRect.new(32, 0, 32, 32))
```

The component owns its atlas path (`texture`, empty disables drawing), `material` (empty selects the default), `materialParameters` (initially empty) and `instances` (initially empty). Changing the material clears its parameters. Read these fields on the component. The Actor keeps its own material and can have a separate main sprite. The component stays with its original Actor. Each Actor can have at most one such component.

Lua’s `clonePreset()` returns a detached `Engine.InstancedSpriteComponent` for a preview. It shares the atlas and copies the material parameters and sprite list. Use the copy’s own IDs. Modifying it leaves the original intact.

### SpriteInstance

Use `Engine.SpriteInstance.new({...})` to create a value. Coordinates are logical pixels in the host’s local space. The host transform applies to the whole group.

| Field | Type and default | Meaning |
|---|---|---|
| `textureRect` | `sf.IntRect`, all zeros | An all-zero rectangle uses the entire atlas. Any other frame must stay inside the atlas and have non-zero width and height. |
| `position`, `origin` | `sf.Vector2f(0, 0)` | Position of the pivot in host space and pivot in frame pixels. |
| `rotation`, `scale` | `float` 0°, `sf.Vector2f(1, 1)` | Clockwise rotation and scale about the pivot. A negative scale mirrors that axis. |
| `color`, `visible` | `sf.Color` opaque white, `bool` true | RGBA tint and individual visibility. Use alpha for fading and `visible = false` to exclude the instance from interaction too. |

### Editing instances

IDs are positive integers local to a component. Removing another instance preserves the ID and relative draw order. `instances` and `getInstance(id)` return copies. Assigning the entire list or calling `clearInstances()` invalidates all previous IDs. Keep the ID returned by insertion or use `getInstanceIds()` for presets. IDs have no cross-session guarantee.

| Method | Result |
|---|---|
| `getInstanceCount()`, `getInstanceIds()` | Count and ID array in draw order, including hidden entries. |
| `addInstance(instance)`, `addInstances(instances)` | New ID or array of new IDs in input order. |
| `isInstanceValid(id)`, `isInstanceVisible(id)` | Boolean. An unknown ID returns `false` for both. |
| `getInstance(id)`, `getInstanceBounds(id)` | Instance value or world-space `sf.FloatRect`. An invalid ID raises an error. A hidden instance or missing atlas gives empty bounds. |
| `updateInstance(id, instance)`, `updateInstances(ids, instances)` | Replace one or more values without changing IDs. Pair the two arrays in order. Different lengths raise an error. |
| `removeInstance(id)`, `removeInstances(ids)`, `clearInstances()` | Remove the specified entries or clear the entire group. Clear has no return value. |
| `setInstancePosition`, `setInstanceRotation`, `setInstanceScale`, `setInstanceOrigin`, `setInstanceTextureRect`, `setInstanceColor`, `setInstanceVisible` | Pass `(id, value)` with the field type above. |

Updates, removals by ID and individual setters return `true` on success. Missing or repeated IDs return `false` without applying part of a batch. Invalid atlas rectangles and non-finite transforms raise errors. To animate many sprites, update the copies and submit them together with `updateInstances`.

### Looking up instances

The following component methods return ID arrays in draw order. They test axis-aligned bounds after the instance and host transforms, independently of movement blocking. Component queries scan the list. For frequent picking or small areas, the map’s cell index narrows the search to [visible targets across Actors](<../GlobalCore/Map and Fog.md#sprite-instance-queries>).

- `getInstancesAtCell(cell)` takes an `sf.Vector2i` grid coordinate. `getInstancesAtPoint(point)` takes an `sf.Vector2f` in world pixels.
- `getInstancesOverlappingRect(rect)`, `getInstancesOverlappingCircle(center, radius)` and `getInstancesOverlappingActor(actor)` test an `sf.FloatRect`, a circle in world pixels or the Actor’s main bounds. Dimensions and radius must be non-negative.
- `lineTrace(start, end)` returns one ID for the nearest segment hit, or `0` on a miss. Both endpoints are `sf.Vector2f` in world pixels. The last drawn instance wins a tie.

In Lua, `getInstanceIdAt(index)` returns the ID at a zero-based draw index or `0` if out of range. `getInstanceIndex(id)` returns that index or `-1` for an unknown ID. `moveInstance(id, index)` moves a sprite without changing IDs. It returns `false` for an unknown ID or an invalid destination.

`getInstanceRevision()` tracks changes to the list and draw order, including replacement of a nonempty list with equal values and new IDs. Changing only the atlas or material leaves this counter unchanged. These four methods are Lua-only.

### InstancedSpriteHit

The host’s `collisionEnabled` controls blocking for the group. Gaps between sprites stay passable. Turning blocking off keeps overlap events and explicit queries available. Visual vertex displacement leaves collision bounds unchanged.

Magic Tower and Bullet Hell dispatch these events during movement. For your own movement rules, call the map’s instance queries when checking a proposed step or after arriving.

`onInstanceCollision(other, hits)` reports blocked movement and `onInstanceOverlap(other, hits)` reports overlaps. The moving Actor and the instance owner receive the other Actor plus an array of contacts with that owner. Each entry identifies the owner (`actor`), its `component`, the stable `instanceId`, the map `cell` (`sf.Vector2i`), the world `point` (`sf.Vector2f`) and the `blocking` flag. Several cells of one instance produce one contact. In a pickup Actor’s Script Mixin, remove only its own touched instances.

```lua
function Pickups:onInstanceOverlap(other, hits)
    for _, hit in ipairs(hits) do
        if hit.actor == self and hit.component ~= nil then
            hit.component:removeInstance(hit.instanceId)
        end
    end
end
```

## BillboardComponent

**Inherits:** `Engine.Component`

One [Billboard](<../../../../Editor User Guide/Actor Components/Billboard.md>) displays a stack of upright text and images above the Actor’s head.

| Property | Type | Default | Description |
|---|---|---|---|
| `items` | `Engine.BillboardItem[]` | `[]` | Image and text items ordered from top to bottom. |
| `showRange` | `float` | `128` | Maximum player-to-Actor world-position distance in map logical pixels (inclusive). |

In Lua, `getItemCount()` returns the number of rows. `getItemIdAt(index)` returns the item ID at a zero-based index or `0` for an invalid index. `getItemIndex(id)` returns the current index or `-1`. IDs belong to one component. Replacing `items` invalidates all prior IDs, even when the new entries look identical.

`getItem(id)` returns a copy and raises an error for an unknown ID. `addItem(item)` appends a row and returns its ID. `updateItem(id, item)`, `moveItem(id, index)` and `removeItem(id)` return a boolean. An unknown ID or invalid destination returns `false`. The other rows keep their IDs. `getItemRevision()` tracks changes. These methods are Lua-only.

### BillboardItem

| Property | Type | Default | Description |
|---|---|---|---|
| `kind` | `string` | `"text"` | `"text"` or `"image"`. |
| `text` | `string` | `""` | Text content. |
| `fontSize` | `uint` | `12` | Text font size. |
| `color` | `sf.Color` | `[255, 255, 255, 255]` | Text RGBA colour. |
| `image` | `string` | `""` | Image resource path. |

Text renders with the system default font and images render at native pixel size. Items align along the Actor head's horizontal centreline (including each line of multiline text) with no extra spacing; at rest, the bottom item meets the top centre of the Actor's image bounds. The stack stays upright regardless of Actor rotation or flipping.

### Visibility and animation

Display requires the player to be within `showRange` and the Actor bounds to intersect the Camera view, subject to Actor/ancestor visibility, map region activity and layer visibility (`tickable` does not affect display). The stack draws after its Actor and all its attached emitters — allowing later Actors and layers to cover it — and clips to the map window.

Entrance and exit rise and fade over `0.35` seconds using four system curves (default keys use linear interpolation and constant extrapolation):

| Curve resource | Value over `0–0.35` s |
|---|---|
| `Global/BillboardYIn` | `16` → `0` logical pixels |
| `Global/BillboardAlphaIn` | `0` → `255` |
| `Global/BillboardYOut` | `0` → `-16` logical pixels |
| `Global/BillboardAlphaOut` | `255` → `0` |

Animation opacity multiplies item alpha. Reversing a transition continues smoothly from its current position and opacity over a new `0.35` seconds; leaving the Camera view, hiding or sleeping resets the display so returning starts a fresh entrance.

## LightComponent

**Inherits:** `Engine.Component`

An Actor can carry one dynamic point light. Add a [Light](<../../../../Editor User Guide/Actor Components/Light.md>) in the Blueprint and change its public properties on the component.

### Properties

| Field | Type | Default | Notes |
|---|---|---|---|
| `lightColour` | `sf.Color` | `[255, 255, 255, 255]` | — |
| `lightRadius` | `float` | `16` | — |
| `lightOffset` | `sf.Vector2f` | `[0, 0]` | Measured from the centre of the Actor's local bounds; follows the full Actor transform. |

> **Note:** A wall-mounted emitter needs a separate Actor whose `lightOffset` places the light on the room side, because the renderer does not search for a neighbouring passable cell.
