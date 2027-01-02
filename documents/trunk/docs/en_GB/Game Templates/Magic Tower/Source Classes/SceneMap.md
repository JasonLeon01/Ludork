# Source.Scenes.SceneMap

`Source.Scenes.SceneMap` is the map scene in all game templates. In Empty it inherits `Source.Scenes.MapSceneBase`, loads the current map and Player, and provides save and load windows. Its Magic Tower implementation adds movement, dialogue, shops, tutorials and a HUD. The additional methods and windows below belong to Magic Tower.

**Metadata source:** `Scripts/Source/Scenes/SceneMap_meta.lua`

## Scene

**Inherits:** `Source.Gameplay.GameplayScene` → `Source.Scenes.MapSceneBase` (see the [GameplayScene contract](<Gameplay.md#gameplayscene>)).

`SceneMap` is the public gameplay entry point and owns the current `inst` and `player`. `getGameInstance()`, `getPlayer()` and `getGameMap()` read the current objects. The Scene coordinates lifecycle and frame order, map input blocking, Game Over requests, tutorials and locale refresh. It creates HUD and Region Title directly; optional windows follow [Windows, Menus, Input and Controls](<../../../Lua and Blueprint Scripting/Default Gameplay/Windows Menus Input and Controls.md>).

The Magic Tower scene owns these services. The map session extends the shared map lifecycle to handle floor travel and previews.

| Module | State and responsibility |
|---|---|
| `Source.Mota.MapSession` | Loaded map, map path, region, builder and pending transfers; map replacement, destination resolution, floor previews and persistence commands. |
| `Source.Mota.FloorPreparation` | On native platforms, prepares map data, terrain and texture requests for at most two adjacent ordinary floors in the map root, constructing Actors only after a stair transfer is accepted. |
| `Dialogue` | Message window, active operation, voice, movement restoration and dialogue locale snapshots. |
| `Windows` | Other optional windows, focus groups, window operations, movement restoration and deferred menu/save requests. |
| `Environment` | Map audio and panorama settings, return-to-scene restoration and world ambient-light transitions. |

The Scene passes current objects to components or exposes them through getters and commands. Components keep their private state separate; gameplay scripts use the Scene entry points.

Ordinary map loading binds the Scene and current map identity, restores terrain and Actor records, then binds the Player and runs surviving Actors' `onCreate`. Map replacement and Scene destruction release the departing map's ConditionalActor subscriptions without dispatching Actor destruction or altering persistent records, and the map session discards unused floor data and cancels outstanding requests when the map changes or the Scene exits.

During a native stair transfer, the map session pauses automatic Lua garbage collection for each floor-construction slice and restores it before returning (including on error), then advances collection in small steps after presenting cross-fade frames; if the collector was already stopped, it stays stopped.

### Functions and events

Instance methods omit the implicit `self` receiver (`Source.Scenes.SceneMap`, metadata class `Scene`), which Blueprint nodes expose as the first target pin.

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `getGameMap` | — | `gameMap: Global.GameMap` | Pure. Returns the loaded `GameMap` or compatible `WorldGameMap`. |
| `openPlayerName` | — | `Engine.AsyncOperation` | Latent. Branch: `Closed` (`true`). Opens the player rename window. |
| `showMessage` | `name: string`, `message: string`, `refActor: Engine.Actor`, `localeArgs: Dict[string, any] = {}` | `Engine.AsyncOperation` | Latent. Branch: `FinishedDialogue` (`true`). |
| `showSelection` | `name: string`, `options: string[]`, `refActor: Engine.Actor`, `allowCancel: bool = true`, `localeArgs: Dict[string, any] = {}` | `Engine.AsyncOperation` | Latent. Branches: `Selected0` (`0`), `Selected1` (`1`), `Selected2` (`2`), `Selected3` (`3`), `Cancelled` (`-1`). |
| `applyLoadedGame` | `inst: Source.GameInstance` | — | Rebinds player, HUD and windows from `inst` and forces a map reload. Default execution output. |
| `showEnemyBook` | — | — | Opens the monster handbook window. Default execution output. |
| `showFloorTeleporter` | — | — | Opens the floor-teleporter window. Default execution output. |
| `showShopRecords` | — | — | Opens the visited-shop list (Lua callers receive a boolean indicating whether it opened). Default execution output. |
| `openMenu` | — | — | Opens the in-game menu. Default execution output. |
| `recordAddedActor` | `actor: Engine.Actor` | — | Records a tagged root Actor. Attached children are skipped. Default execution output. |
| `recordActorPosition` | `actor: Engine.Actor`, `position: sf.Vector2i = nil` | — | Records the Actor's current position, or explicit `position` when supplied. Default execution output. |
| `recordDestroyedActor` | `actor: Engine.Actor` | — | Records destruction without removing the live Actor. Default execution output. |

### Script operations and lifetime

`showShopRecords()` opens the [visited-shop list](<../Windows HUD and Shops.md#visited-shops>) under the same conditions as `V` and returns a Lua boolean indicating whether it opened. `openShop(buyItemIDs, canSell, actor?)` accepts an optional shop Actor for recording; direct Scene calls supply that Actor explicitly.

`showMessage` and `showSelection` return the operations described in [Dialogue](<../Node Functions/Dialogue.md#lua-waiting-and-results>). The rename and shop operations (`openPlayerName`, `openShop` and `openAttrShop`) follow [Mota](<../Node Functions/Mota.md>).

`showVoiceMessage(name, message, voiceFileName, refActor, minDistance, spatial)` is also available to Lua. With `spatial = true`, it positions the voice at `refActor` and passes `minDistance` to the audio manager; with `false`, the voice is non-spatial. Even with `spatial = false`, `refActor` positions the message window.

Lua wrappers that supply node-local formatting values can call `showMessageWithContext`, `showSelectionWithContext` or `showVoiceMessageWithContext`. Each takes its corresponding ordinary method's arguments followed by `localVars: table<string, any>`, copied when the dialogue starts, and returns the same `Engine.AsyncOperation`. The ordinary Scene methods and Scene nodes capture their active node context before delegating. The `WithContext` methods have no Blueprint nodes.

Scene exit, destruction and map replacement cancel unfinished tutorials, dialogues, shops, player-name windows and scene timers, dismissing windows and releasing input blocks. They also close the shop-record list and release its remote shop Actor. Registered operations on departing map Actors, including movement and doors, are also cancelled. Waiting Lua tasks and Blueprint events stop without running subsequent statements or completion outputs.

Scene exit and destruction also discard deferred menu, Save/Load and quick-save requests and queued map transfers. Cancelling a queued transfer releases its frozen background and restores movement for the player captured by that request. `applyLoadedGame(inst)` and `applyPrimaryPlayer()` cancel outgoing interactions and pending requests before rebinding the player, HUD and existing windows, then force a map reload. Movement restoration therefore targets the outgoing player rather than changing the newly bound player's movement state.

Pushing another Scene stops map BGM/BGS and clears weather and panorama. On `SceneManager.popScene()`, the departing Scene's BGM/BGS and weather are cleared, then the map's configured audio and panorama are reapplied. Ordinary maps use settings captured at load; worlds follow the [composite-world environment rules](<../../../Lua and Blueprint Scripting/Default Gameplay/Resources Audio Video and Effects.md#composite-world-environment>). Music restarts with the map filter's offset and loop-point settings rather than its previous playback position. Temporary script changes to music, filters, weather and panorama are not restored.

The map, Actors, fog and ambient-light transitions remain alive. Returning neither reloads the map nor repeats Actor `onCreate`.

### Composite-world behaviour

`getGameMap` returns `Global.GameMap` or a compatible `WorldGameMap`. `gotoMapAndPos` accepts either world coordinates for a manifest or local coordinates for a placed child, and stores the manifest as the primary player's map. `blockTransition` skips the mask, but not the target readiness checks.

World Actor records use the manifest. Terrain uses child paths and local cells. `recordActorPosition` updates regional ownership only for roots. Saving a [child’s position](<../../../Lua and Blueprint Scripting/Default Gameplay/Runtime Data Configuration and Saves.md#child-actor-persistence>) leaves the root in its own region. Its optional `position` input defaults to `nil`, which records the Actor's current position; an explicit `sf.Vector2i` records that position instead. For a map tag, `recordDestroyedActorTag` releases the matching resident tree’s condition subscriptions and suppresses that tree without loading an absent region. For a player’s child, it records destruction for that party member without releasing subscriptions or removing the Actor. `recordDestroyedActor` only records destruction.
