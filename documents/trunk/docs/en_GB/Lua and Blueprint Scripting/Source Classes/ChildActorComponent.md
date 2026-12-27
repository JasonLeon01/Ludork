# Source.Components.ChildActorComponent

All game templates provide this Lua component. Each named entry spawns one child on the owning Actor’s layer, as shown in [ChildActor configuration](<../../Editor User Guide/Actor Components/ChildActor.md#configuration>).

**Metadata source:** `Scripts/Source/Components/ChildActorComponent_meta.lua`

## ChildActorComponent

**Inherits:** `Engine.Component`

### Properties

| Field | Type | Default | Notes |
|---|---|---|---|
| `className` | `string` | `""` | Child Actor class name to instantiate. |
| `relativePosition` | `sf.Vector2f` | `sf.Vector2f(0, 0)` | Position offset relative to the owning Actor. |

### Creation and identity

The optional constructor argument `values` must be a table. Omitted members take their defaults from the actual component class, including a derived class.

The engine calls `onAttach(owner)` after the owner’s `onCreate`. The component reads `className` and `relativePosition` at that point and returns a one-element array with the spawned Actor, or an empty array if no child was created. An empty class name skips creation. A non-Actor class or a reference back to an ancestor class raises an error.

Changing the fields later does not replace or move an existing child. To move that Actor, call `child:setRelativePosition(position)` on it.

`ChildActorComponent.ChildTag(parentTag, componentName)` returns the map tag used at runtime and in floor previews. It joins the parent’s map tag, `/child/` and the component name, escaping `%` as `%25` and `/` as `%2F` in that name. A `LeftLantern` component on `Guard` produces `Guard/child/LeftLantern`.

Children of an untagged map Actor are distinct objects without saved positions or destruction records. Renaming a component changes its future tag, so records under the old tag no longer apply. An ordinary Actor manually attached to a player can keep its own map tag. If that tag is `Pet`, its `Pet/child/Aura` child still uses the map’s position and destruction records.

For a player, the game identifies each child by player ID and component path. See [Child Actor persistence](<../Default Gameplay/Runtime Data Configuration and Saves.md#child-actor-persistence>) for the difference between map cells and player-relative offsets.
