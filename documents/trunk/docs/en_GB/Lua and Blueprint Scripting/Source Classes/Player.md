# Source.MapActors.Player

The Empty project base provides a minimal, stationary `Source.MapActors.Player` class so a project can place, render and persist a player Actor without imposing movement, combat or inventory mechanics. The Magic Tower template replaces this module with a full Character and Battler implementation; see [Magic Tower: Source.MapActors.Player](<../../Game Templates/Magic Tower/Source Classes/Player.md>).

**Metadata source:** `Scripts/Source/MapActors/Player_meta.lua`

**Inherits:** [`Engine.Actor`](<../Global and Core Modules/Core Modules/Engine/Gameplay Types.md#actor>)

## Properties

| Field | Type | Default | Notes |
|---|---|---|---|
| `ID` | `string` | `"Player"` | Stable player key used by `Source.MapGameInstance` and save records. |

## Lua runtime API

Instance methods omit the implicit `self` receiver (`Source.MapActors.Player`); static functions are called directly on `Player`.

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `InitPlayer` | `path: string` | `Source.MapActors.Player` | Static. Constructs a Player from a Blueprint class path and records it on the instance. |
| `FromDict` | `data: SaveData` | `Source.MapActors.Player` | Static. Reconstructs the Player from saved `playerClass`, `tag` and `position`. |
| `asDict` | — | `SaveData` | Serialises `{ playerClass, tag, position }` for `Source.MapGameInstance`. The shared save codec adds the optional [`childActors` record](<../Default Gameplay/Runtime Data Configuration and Saves.md#child-actor-persistence>) when saving the party. |
| `getClassPath` | — | `string` | Returns the reconstructable Blueprint class path. |
| `setClassPath` | `path: string` | — | Sets the reconstructable Blueprint class path. |
