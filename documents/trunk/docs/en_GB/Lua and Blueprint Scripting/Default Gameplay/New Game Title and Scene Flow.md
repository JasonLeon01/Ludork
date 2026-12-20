# New Game, Title and Scene Flow

All game templates start in `SceneInit` and pass through the title screen to the active map. Empty starts on `Map_01.json` with a stationary Player, where `S` opens Save and `L` opens Load. For Magic Tower's additional movement, HUD, shops and floor mechanics, see [Magic Tower](<../../Game Templates/Magic Tower/Overview.md>). [Bullet Hell](<../../Game Templates/Bullet Hell.md#flying-and-collecting-upgrades>) uses `WASD` for movement and moves Save to `F5`.

The default entry creates `Source.Scenes.SceneInit` and hands control to the native System loop. `SceneInit` prepares shared data and caches with a loading bar, then transitions to the title screen. The title command window fits its visible options: **Start Game**, **Continue** and **Config** on mobile devices and [WebGL](<../../Editor User Guide/Run Debug and Package.md#webgl>), plus **Exit Game** on native desktop platforms. Its Save/Load and Config windows construct on first use and are reused until the title scene is destroyed.

Scene transitions use `GlobalCore.SceneManager`, screen freezes and transition masks use `GlobalCore.Transition`, and flash, shake and tone effects use `GlobalCore.ScreenEffects`.

## Configure New Game

Starting a new game creates or resets the game instance, loads the initial map and player data, and enters the map scene.

- **Player and region**: `Data/Configs/System.json` specifies `startPlayerBlueprint` (relative to `Data/Blueprints`) and `startRegion`. Both apply only to new games; **Continue** restores the player class and current region from the save slot.
- **Initial map and position**: `startMap` may target an ordinary map, a composite-world manifest (such as `World_01/_world.json`) or a placed world child (such as `World_01/Map_03.json`). `startPos` uses world coordinates for a manifest target and child-local coordinates for a child target. The editor displays all three forms in one map tree and stores the selected path.

See [Windows, Menus, Input and Controls](<Windows Menus Input and Controls.md>) for map-window creation and reuse.

## Enter maps and composite worlds

`GlobalFunctions.Scene.GotoMap` follows the same target path and coordinate rules as `startMap`. Moving to another placed child inside the active world reuses its `WorldGameMap` facade; unplaced children are invalid destinations.

### World facade and entry validation

- **Unified world view**: `Scene:getGameMap()` and `Actor:getMap()` expose a single world-coordinate `GameMap` facade. Child placements supply passability, Dir4 edges, materials and terrain; uncovered cells act as passable holes. Missing or inconsistent child data raises an error.
- **World display name**: The facade reads `mapName` from the required `worldName` field in `_world.json`, so UI such as the player HUD names the whole world rather than a streamed child. Child maps keep their own `mapName` for standalone loading.
- **Revalidation**: On entry, the runtime revalidates the flat world directory, exact `_world.json` filename, required `worldName`, direct JSON child files, placements and layer order. Unrelated non-JSON regular files are ignored, and invalid data fails loading.

### Streaming, simulation and transitions

- **Child lifecycle**: Streamed children progress through `Unloaded`, `Reading`, `Prepared`, `Active` and `Dormant`. Streaming prioritises the Camera neighbourhood, cancels obsolete reads, and prepares tilesets and autotiles through the [region builder's asynchronous resource requests](<../Global and Core Modules/Global APIs/GameMap.md#map-data-and-region-builders>).
- **Simulation and readiness**: Only `Active` Actors simulate (including `Active` Actors outside the Camera view, which simulate without rendering). Until all visible placements and tile chunks are ready, the Camera holds its last complete frame and colliding movement cannot enter the unprepared region.
- **Entry transitions**: With transitions enabled, world entry freezes the outgoing frame until the target viewport and its required Actors, lights and tile chunks are ready; required-data errors propagate before releasing the freeze. Setting `blockTransition = true` skips the transition mask while keeping the readiness barrier. Surrounding streaming runs asynchronously.
- **Floor transfer data**: In [Magic Tower](<../../Game Templates/Magic Tower/Gameplay Configuration and Saves.md#magic-tower-data-services-and-variables>), `RegionDict` defines floor-transfer order only; it does not describe composite-world layout or streaming.

### Map assembly and persistent state

`Source.SceneComponents.MapBuilder` owns project map assembly and supplies the world region factory, while shared map data types and the `Global.WorldGameMap.RegionBuildState` interface belong to `Global` (see [Map data and region builders](<../Global and Core Modules/Global APIs/GameMap.md#map-data-and-region-builders>)).

On WebGL, a teleporter leading to a different ordinary map prepares the terrain and detached Actors over successive frames. The scene keeps the departure frame frozen until preparation finishes. Cancelling the transfer discards the prepared objects.

Ordinary map loading calls `MapBuilder:applyPersistentState(gameMap, inst, mapFile)` (Magic Tower's adjacent-floor passability previews reuse the same helper). It restores terrain edits, added Actors, recorded positions and destroyed-Actor removals in that order without invoking Actor `onCreate`; the live Scene starts surviving Actors after binding its map and player. For each affected terrain layer, saved static tiles, autotiles and cleared cells apply together before updating passability. See [Base SceneMap](<../Source Classes/SceneMap.md>) and [Magic Tower SceneMap](<../../Game Templates/Magic Tower/Source Classes/SceneMap.md#scene>) for Scene and component ownership.

## Configure Continue

When the title command window is first constructed, it checks `Engine.getSavePath()`:

- If the directory contains any direct entry (even an unrelated file or subdirectory), **Continue** (`index = 1`) is preselected.
- If the directory is missing or empty, **Start Game** (`index = 0`) is preselected.

This check does not parse save files or filter by format. Locale refreshes and returning from Config or Save/Load preserve the active selection; constructing a new title window checks the directory again.

**Continue** reads the plain or encrypted save selected by the build via `GetSavePath(slot)`, restores game state and opens the saved scene. Missing, malformed or unsupported saves follow the explicit not-found or error path rather than building partial state.

## Preserve scene transitions

Change scenes through the documented System and Scene APIs. The C++ runtime schedules scene switches between updates so active ticks are never torn down mid-frame, and outgoing windows and temporary resources release cleanly through the scene lifecycle.

## Customise the title

Edit the title Lua scene, window composition and JSON assets to match your project, keeping all text keys aligned with [Game Localisation Workflow](<../../Plug-in Development and Installation/Official Plug-ins/Game Localisation Workflow.md>).

> **Note:** Default Gameplay does not impose a universal save-upgrade policy or title layout. Define supported save versions, presentation and error recovery messages for your release.

## h5mota

Every template exposes `local api = require("Global.H5Mota")`, enabled by the [WebGL packaging option](<../../Editor User Guide/Run Debug and Package.md#webgl>). Default map scenes automatically report a new game on first entry and resume timing when loading a save without reporting another start on map transfers or loads. Call the timing functions directly only if you replace that scene flow.

| Call | Behaviour |
|---|---|
| `api.IsEnabled()` | Returns whether this build integrates h5mota. |
| `api.BeginGame(newGame, difficulty?, elapsedMs?)` | Starts timing from `elapsedMs` (missing, negative or non-finite values default to 0, including on load). Only `newGame = true` reports a new game; `difficulty` defaults to the first configured difficulty name, or an empty string. |
| `api.GetPlayTime()` | Returns foreground play time in milliseconds for the current run, or 0 when disabled. |
| `api.EndGame()` | Stops timing and flushes accumulated play time while keeping the current run's elapsed time available for score submission. |
| `api.SubmitScore(fields)` | Submits one player-approved victory score; awaiting the returned operation yields `success`, `failed`, `unknown` or `disabled`. Only one submission may be in flight at a time, and requests are never retried automatically. |

The [score form](https://h5mota.com/creator/api/) requires string fields `username` (empty for anonymous submission) and `ending`, plus an integer `hp`. Optional integer fields `lv`, `atk`, `def`, `mdef`, `money`, `experience`, `steps` and `seed` default to 0, and optional `route` must be a string (omit it for an unverified score). When integration is enabled, missing or non-string `username`, `ending` or `route` values fail before sending.

The game submits the current run's elapsed whole seconds as `totalTime` and stores elapsed milliseconds in saves under `H5MotaPlayMs`. Across runs, the browser accumulates foreground milliseconds in `<APP_NAME>_totalTime` and syncs the total when hosted on the h5mota origin with a signed-in account. Losing window focus or hiding the page pauses timing.

Without a difficulty config, the game uses an empty difficulty name with code 0. To declare named difficulties, add `Data/Configs/H5Mota.json`—for example, `{"difficulties":[{"name":"Easy","hard":1,"title":"Easy"}]}`—using distinct names and integer codes; if a `name` or `title` cannot be encoded as UTF-8, packaging reports the file path, array index and field. The packer generates `project/data.js` from this file. In the default flow, set the game variable `H5MotaDifficulty` to the chosen difficulty's `name` before entering the first map.

[GameClear](<../Node Functions/Scene.md#scene>) delegates to `Source.GameClear.Run()`. Empty and Bullet Hell complete immediately, while [Magic Tower](<../../Game Templates/Magic Tower/Overview.md#h5mota-api>) runs its ranking and submission dialogue. You can replace `Source.GameClear` in your project as long as `Run()` returns an `Engine.AsyncOperation` that completes with `true`.
