# Source.Scenes.SceneMap

In the Empty project base, `Source.Scenes.SceneMap` inherits directly from `Source.Scenes.MapSceneBase` (`Scripts/Source/Scenes/MapSceneBase.lua`) to load ordinary maps and composite worlds, bind the active Player and `GameInstance`, and expose Save (`S`) and Load (`L`) windows. Gameplay templates extend or replace `SceneMap` with their own controls and windows; see [Magic Tower: Source.Scenes.SceneMap](<../../Game Templates/Magic Tower/Source Classes/SceneMap.md>). [Bullet Hell](<../../Game Templates/Bullet Hell.md#scripts-effects-and-hud>) extends this base to drive wave progression, projectile simulation and its HUD.

**Metadata sources:** `Scripts/Source/Scenes/MapSceneBase_meta.lua`, `Scripts/Source/Scenes/SceneMap_meta.lua`

**Inherits:** `Source.Scenes.MapSceneBase` → [`GlobalCore.SceneBase`](<../Global and Core Modules/Core Modules/GlobalCore/Scenes and System.md#scenebase>)

## Scene services

`MapSceneBase` owns `inst` (`Source.GameInstance`, inheriting `Source.MapGameInstance`) and `player`, exposing `getGameInstance()`, `getPlayer()` and `getGameMap()`, and coordinates these shared helpers:

| Module | Responsibility |
|---|---|
| `Source.Scenes.SceneMap.MapSession` | Loaded map, map path, `Source.SceneComponents.MapBuilder`, queued transfers and map/world persistence commands. |
| `Source.Scenes.SceneMap.SaveWindows` | Lazy Save/Load window handles (`openSaveUI`, `openLoadUI`) and deferred save/load requests. |
| `Source.Scenes.SceneMap.Environment` | Map BGM/BGS, audio filters, panorama settings, return-to-scene restoration and world ambient-light transitions. |

## Functions

Instance methods omit the implicit `self` receiver (`Source.Scenes.MapSceneBase` / `Source.Scenes.SceneMap`), which Blueprint nodes expose as the first target pin.

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `getGameMap` | — | `gameMap: Global.GameMap` | Pure. Returns the loaded `GameMap` or compatible `WorldGameMap`. |
| `peekGameMap` | — | `Global.GameMap \| nil` | Lua only. Returns the loaded map or `nil` while unavailable. Use `getGameMap()` when a loaded map is required. |
| `applyLoadedGame` | `inst: Source.GameInstance` | — | Rebinds the player and windows from `inst` and forces a map reload. |
| `recordAddedActor` | `actor: Engine.Actor` | — | Records an added Actor in map persistence. |
| `recordActorPosition` | `actor: Engine.Actor`, `position: sf.Vector2i = nil` | — | Records the Actor's current position, or explicit `position` when supplied. |
| `recordDestroyedActor` | `actor: Engine.Actor` | — | Records a destroyed Actor in map persistence. |

## Scene stack and world behaviour

- **Map replacement and scene exit:** Cancel pending transfers and scene timers and discard deferred save/load requests. Pushing another Scene stops map BGM/BGS and clears weather and panorama; `SceneManager.popScene()` restores the map's configured audio and panorama without reloading the map or repeating Actor `onCreate`.
- **Composite worlds:** `gotoMapAndPos(mapPath, pos, blockTransition?)` accepts world coordinates for a `_world.json` manifest or local coordinates for a placed child and records the manifest as the primary player's map. `recordDestroyedActorTag` suppresses a resident world Actor tree without loading absent children.
