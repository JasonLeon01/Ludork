# GlobalFunctions.GameMap

`GlobalFunctions.GameMap` looks up Actors and the primary Player and controls layers on the active map.

**Metadata source:** `Scripts/GlobalFunctions/GameMap_meta.lua`

## GameMap

### Functions and events

| Function | Parameters | Returns | Notes |
|---|---|---|---|
| `GetActorByTag` | `tag: string` | `actor: Engine.Actor` | Pure. Returns the Actor matching `tag` on the active map. |
| `GetAllActors` | — | `actors: Engine.Actor[]` | Pure. Returns all Actors on the active map. |
| `GetPlayer` | — | `player: Source.MapActors.Player` | Pure. Returns the primary Player Actor. |
| `IsLayerVisible` | `layerName: string` | `visible: bool` | Pure. |
| `SetLayerVisible` | `layerName: string`, `visible: bool` | — | Exec (`default`). |

On an ordinary map, connect an Actor event to `SetLayerVisible`. Set `layerName` to `bridge` and `visible` to `false` to hide that layer. Pass `true` to show the layer again. `IsLayerVisible` reads the current flag. Both nodes raise an error for an unknown layer. See [Layer visibility at runtime](<../Global and Core Modules/Global APIs/GameMap.md#layer-visibility-at-runtime>) for effects on interaction and saves.
