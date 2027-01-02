# Runtime Data, Configuration and Saves

This page documents the base project's configuration files, data-service bootstrap contract, runtime state and persistence model, composite-world save records and `.json`/`.ldc` save formats. For Magic Tower's `Gameplay.json` overrides, party/inventory persistence and `telepoints`/`triggeredTutorials`/`shops` save collections, see [Magic Tower: Gameplay Configuration and Saves](<../../Game Templates/Magic Tower/Gameplay Configuration and Saves.md>).

## Configuration

`Data/Configs` stores project configuration JSON, while mutable user preferences live in the [platform game configuration](<../../Editor User Guide/Project Settings and Asset Layout.md#game-configuration>). Use the configuration APIs and editor controls so unknown sections and keys survive round trips.

> **Note:** Optional [remote account dictionaries](<../../Simple Server/Native Client API.md>) are an independent service and do not automatically upload, download or overwrite local saves; gameplay code explicitly chooses what to read and write.

### Paths, constants and keys

- **Config resource vs. data references**: Resource-valued `file` fields store complete `/Game/Assets/...` paths (`base` and `ext` constrain only the editor selector). In `System.json`, `startPlayerBlueprint` is relative to `Data/Blueprints` (`root = "Data"`, resolving to `Data.Blueprints.*`) and `startRegion` names the starting region; both apply to new games only, as saves keep their stored player class and region.
- **Engine constants and Lua config modules**: Grid cell size is compiled into the engine (`32` by default; read with `Engine.GetCellSize()`, not configured in `System.json`). Lua config modules live under `Scripts/Source/Configs` (`Source.Configs.*`). `Source.Locale.Core.DEFAULT_LANGUAGE` (`en_GB`) is the shared initial and fallback language (also used by `Source.Configs.Main`), `Source.Configs.MapConstants.WORLD_MANIFEST_FILE` is `"_world.json"`, and data readers/saves use suffixes from `Engine.ResourceFileConstants`.
- **Initial data keys**: Keys are paths relative to their category directory using `/` separators with only the final extension stripped, preserving internal dots (e.g. `folder.v1/item.v2.json` becomes `folder.v1/item.v2`). Animation keys strip the full `.anim.json` cache suffix. The loading scene also recursively indexes files under the optional `Data/Blueprints` directory and retains their raw contents for first-use decoding; class resolution accepts an unqualified leaf name only when it is unique.
- **User-data directories**: `Engine.getUserDataPath(appNameOverride?)`, `Engine.getMainConfigPath(appNameOverride?)` and `Engine.getSavePath(appNameOverride?)` resolve the user-data root, config file and `Save/` directory after `Entry` calls `Engine.setAppName(APP_NAME)`. Passing `appNameOverride` queries another application name without altering the active one. All launch modes obey the same [directory rules](<../../Editor User Guide/Project Settings and Asset Layout.md#game-configuration>); `LUDORK_EDITOR` does not redirect them.
- **Loading user config**: `Source.Configs.Main.LoadOrCreate()` returns the user configuration path and `ConfigParser`, creating platform defaults only when the file is missing. Unreadable files, directories, symbolic links or path-redirecting Windows reparse points, and malformed plist files raise an error without modifying the existing file. Entry script selection is independent of user preferences (see [Entry and module order](<../Lua Runtime and Modules.md#entry-and-module-order>)).
- **Android paths**: Android mirrors immutable runtime assets into `filesDir/ludork/runtime/<runtime-hash>` before native startup and writes mutable configuration and saves to `filesDir/ludork/user-data/<APP_NAME>` without modifying the runtime directory or requiring external-storage permission.

## Data services

`Global.Data` owns shared data loading, resource queries, Blueprint classes and Common Functions, Actor construction and static previews; require it directly. Empty initialises the runtime without General Data definitions; templates such as [Magic Tower](<../../Game Templates/Magic Tower/Gameplay Configuration and Saves.md#magic-tower-data-services-and-variables>) add typed `Source.Data` queries and `CreateGeneralAttributeSet(typeName, memberID)`. The `Data/Tilesets`, `Data/General` and `Data/TextConfigs` collections may be empty or absent, and looking up a missing named resource retains the relevant query's normal error behaviour.

`Source.Data.InitializeRuntime()` installs the shared providers by calling `Global.Data.InitializeRuntime(options)` once per Lua session (a second call raises an error, and requiring either module leaves initialisation to the caller). Supply `configResolver`; each preview base class is optional and may be omitted independently.

| Option | Type and purpose |
|---|---|
| `configResolver` | `(configName: string, settingName: string) -> string`; resolves config references for empty string overrides. |
| `conditionalActorBase` | `Class.ClassType<Engine.Actor>` (optional); Actor base whose subclasses expose `conditionVariable`, `conditionOperator` and `conditionValue` in previews. |
| `childActorComponentBase` | Optional `Class.ClassType<Engine.Component>`. Previews use `className` and `relativePosition` from every component of this class or a subclass. |

Pass finalised class objects satisfying `Class.isSubclass` against `Engine.Actor` and `Engine.Component` respectively. All templates supply `Source.System.GetConfigValue` and [`Source.Components.ChildActorComponent`](<../Source Classes/ChildActorComponent.md>). Magic Tower also supplies `Source.MapActors.ConditionalActor`. `Source.System.InstallRuntimeProviders()` separately registers the configuration provider.

## Runtime state

Keep static definitions in Blueprint, Config and General Data files, and mutable session state on `GameInstance`, Actors and components — avoid writing transient state back to source JSON.

- `Global.Data.GetClassData(path)` returns the shared session definition; see [Class definitions and session lifetime](<../Blueprint Scripting/Execution Flow Events and Variables.md#class-definitions-and-session-lifetime>).
- `Global.Data.GetBlueprintTexturePath(classPath)` returns the non-empty `texturePath` stored directly on an indexed Blueprint, or `nil` if the path or field is absent; it does not load the class or apply inherited values or instance overrides.
- Construct General Data Attribute Sets with `Source.Configs.GeneralDataTypes.Create`, using type keys from `Enums.GeneralDataKey` and member keys from `Enums.GeneralData.<TypeName>` (e.g. `Enums.GeneralData.Item`). The editor resolves these from live data and regenerates their Lua modules alongside `Enums.Animation` and `Enums.Particle` during **Export**. See [General Data and Text Config](<../../Editor User Guide/General Data and Text Config.md>).

### Static Actor display data

`Global.Data.GetActorPreviewData(classPath, classVarChanges?)` returns `Global.Data.ActorPreviewData` (or `nil` for an empty path; invalid paths and non-`Engine.Actor` classes raise an error):

- **Resolution**: Merges inherited Blueprint and Script Mixin defaults, then applies declared display and condition overrides using typed conversion. Unknown overrides fail; unrelated gameplay values and `BlueprintOnly` overrides are skipped.
- **Returned record**: The result contains the texture and material paths, first-frame `rect`, `translation`, `rotation` in degrees, `scale`, `origin`, `visible`, `surfaceProperties`, `materialParameters` and condition fields. Its `children` array follows component order, skipping empty class names. Each child has a component `name`, a `relativePosition` in local pixels and its own recursive `appearance` record. Cycles raise an error. Each call copies the tables, `Engine.SurfaceProperties` and mutable `sf` vectors and rectangles.
- **Preview resources**: An Actor with a sprite group supplies an independent `instancedSpriteComp` on the preview record, including member overrides. Its atlas and material can be loaded for display. Extraction does not construct gameplay Actors, invoke lifecycle callbacks or initialise combat. `Global.Data.ClearActorPreviewCache()` clears cached display templates without changing class definitions. Clearing the floor preview cache also calls it.

### Players

`Source.MapGameInstance` stores ordered player keys in `_playerKeys` and objects in `_players`, with the first key as the primary player returned by `getPlayer()`. In Empty, each player serialises `{ playerClass, tag, position }` via [`Source.MapActors.Player`](<../Source Classes/Player.md>). For Magic Tower's multi-member party helpers, attributes, inventory, equipment and State persistence, see [Players and party persistence](<../../Game Templates/Magic Tower/Gameplay Configuration and Saves.md#players-and-party-persistence>).

### Game variables

Initial game variables load from generated `Scripts/Source/Configs/GameVariables.lua` (save edits in the [Game Variable Manager](<../../Editor User Guide/General Data and Text Config.md#game-variable-manager>) before launching). List and dictionary initial values are ordinary Lua tables rather than Standard containers, and empty tables round-tripped through JSON may not preserve array-vs-object shape.

- **New game vs. save load**: `GameInstance:init` deep-copies the generated map so each new game starts independently (runtime code can add dynamic keys, though only editor-declared keys appear in `InstVar` selectors). Loading a save replaces the variable table wholesale — generated initial values apply to new games only, and adding, removing or retyping a declaration does not migrate existing saves (retyping resets only the project initial value).
- **Monitored fields**: Snapshots capture logical values while `deepcopy` strips monitor proxies and subscriptions so listeners (such as Magic Tower's `ConditionalActor`) stay local to the live session. On load, `onCreate` resubscribes and recomputes visibility without extra save fields.

### Map Actor identity

- **Map tags**: The placement `tag` in map JSON is the value of `Actor:getMapTag()`. Both `GameMap:getActorByTag` and the persistence records for placed Actors use this tag independently of `Actor.tag`. Actors without a map tag have no map record. `Global.Utils.MapPath.Normalise` normalises map paths.
- **Added and destroyed Actors**: `scene:recordAddedActor(actor)` saves a runtime-spawned root with a placement tag. A child with a parent cannot be saved as a separate root. A destruction record for that tag suppresses the addition when the map reloads. `Reborn` enemies use this mechanism with a new tag.
- **Composite-world tags**: World runtime tags use `<child-file-stem>.runtime_default_<N>` inside placements and `<world-directory>.runtime_default_<N>` in holes; all tags stay reserved for the world's lifetime and conflicts raise errors. Editor tags are unique world-wide and survive map renames.
- **Typed overrides**: Map `BPClassVarChanged` and saved `classVarChanges` can hold declared Actor fields from metadata, Script Mixins and `attrDefs`, plus [`componentOverrides`](<../Blueprint Scripting/Metadata Schema and Decorators.md#named-actor-components>) keyed by existing component name. Overrides merge member by member. Unknown names and schema mismatches fail loading. Enums store scalar values. Vectors and records use typed conversion. For a spawned Actor or a root moved across regions, an `instances` override can contain `Engine.SpriteInstance` values. Each entry saves its frame, position, rotation, scale, origin, colour and visibility. Reacquire instance IDs after loading.
- **Surface property overrides**: Successive `surfaceProperties` overrides on the same Actor merge field by field. When recording an added Actor or a root moved between regions, `classVarChanges` keeps the last explicit value of each overridden field (including defaults such as `opacity = 1`), whereas inherited values and temporary script edits alone do not create overrides.

### Child Actor persistence

For a map Actor, `scene:recordActorPosition(child)` stores the child’s absolute cell under its [map tag](<../Source Classes/ChildActorComponent.md#creation-and-identity>). `scene:recordDestroyedActor(child)` records a destruction without destroying the live object. When the map or region loads again, the game skips that child and its descendants before they can run `onCreate`. A child with no saved position starts at its configured offset. Magic Tower floor previews use the same tags and positions.

A player’s children travel with that player. Move one with `child:setRelativePosition(offset)`. Saving captures each child’s current pixel offset from its **immediate parent**, including fractional values, without a separate position record. A destroyed child stays absent when the player changes maps, crosses a world region or rejoins play after loading.

Suppose two party members each have a child named `Lamp`. With the first member active, `scene:recordDestroyedActorTag("PLAYER/child/Lamp")` marks only that member’s lamp. The lamp and its descendants remain active on the current map, including in a composite world. Saving immediately keeps the destruction marker. The tree is absent when that member next enters a map, returns to play or loads a save. The other member’s lamp is independent.

To remove the lamp immediately after recording it, call `lamp:destroy()`. The `RecordAndDestroyActor` node combines both operations. In Lua, load `local Scene = require("GlobalFunctions.Scene")` and call `Scene.RecordAndDestroyActor(lamp)` to do both.

In a version `1` save, the optional `players[Player.ID].childActors` object uses component names along the path from the player, separated by `/`. Each name escapes `%` as `%25` and `/` as `%2F`. For example, a child named `Lamp/1` under `Hand` has the key `Hand/Lamp%2F1`. Its record holds either `{"relativePosition":[2.5,-6.25]}` or `{"destroyed":true}`. The player tag and each path segment must be non-empty.

An absent record uses Blueprint defaults. Renaming a component changes its path and the paths below it. Loading skips old `PLAYER/child/…` entries in `addedActors`, `actorPositions`, `worldMovedActors` and `destroyedActors` because the shared tag cannot identify the owner. Other tags containing `/child/` retain their map records.

### Composite-world persistence

- **Manifest identity**: The primary player's `map` entry stores the `_world.json` manifest path even when entry targeted a child map. Player, added, moved and destroyed records use manifest identity, world coordinates and global tags; conflicting added or moved records fail loading.
- **Restoring Actors**: Added Actors spawn at `actorPositions[tag]` if present (otherwise their original position); destroyed tags are skipped. Placement Actors restore with their child without distant child I/O, while hole Actors can restore immediately.
- **Moved roots (`worldMovedActors`)**: Every save includes this object, using `{}` when there are no moved roots. Tracks authored roots that left their definition child (identity, owner, layer overrides, world position), rebuilding them only at their current owner; returning home or destroying removes the record. Moved snapshots preserve reconstruction identity, `classVarChanges`, layer and position, but not arbitrary Lua fields or timer progress (persist those separately or recover elapsed time in `onWorldWake`).
- **Suppression and terrain**: Destroying a tag removes its moved record and suppresses authored, added, resident and in-progress instances without loading absent children (tags stay reserved; invalid records/collisions fail). Terrain edits store child paths and local coordinates, applying when that child builds and updating only its live layer (holes cannot own terrain edits).

## Saves

The Default Gameplay save schema is version `1` (numeric `1`). `SaveCodec` accepts only the current structure and version, rejecting incompatible saves without migration. Schema versions are independent of application versions and the packaging dev checkbox: use `vN-dev` while developing a breaking format change and freeze it as `vN` before release.

> **Note:** [Live Debug](<../../Editor User Guide/Run Debug and Package.md#live-debug>) never edits project files or save schemas, though saving during a debug session persists gameplay state altered by live edits.

### Save data collections

- **`map`**: Object keyed by `playerKeys` where every member has one non-empty normalised map path (extra keys fail loading). `GameInstance:getCurrentMapPath()` returns the primary player's map or `nil`; `applyMapInfo` writes it; `restoreFromData(data)` applies a validated save.
- **Template extensions**: Gameplay templates add their own save fields on top of this schema; see [Magic Tower save data collections](<../../Game Templates/Magic Tower/Gameplay Configuration and Saves.md#save-data-collections>) for `telepoints`, `triggeredTutorials` and `shops`.

### Save format, encryption and UI contract

- **Native format (`SAVE_AS_LDC`)**: `false` (default) uses plain `.json`; `true` uses compressed, obfuscated binary `.ldc`. **Encrypt save contents** sets the native default for C++ Source packages. Any native project (including Standalone) can override it by setting `SAVE_AS_LDC = true` or `false` at the top of `Scripts/Entry.lua` before all `require` calls; `Source.Save` captures the setting on first load and ignores later writes.
- **WebGL format**: On WebGL (`PLATFORM == "web"`), `Source.Save` always uses plain `.json` (reading and writing `Save_<slot>.json` in the IndexedDB-backed save directory), even if `Entry.lua` sets `SAVE_AS_LDC = true`. Slot scans inspect `.json` files only and leave any existing `.ldc` files untouched without migrating them.
- **LDC codec and encryption**: `Source.Save` writes through [`Engine.SaveWriteRequest`](<../Global and Core Modules/Core Modules/Engine/Events and Module Root.md#savewriterequest>) (compressing binary `.ldc` saves at zlib level 3) and reads through [`Engine.SaveReadRequest`](<../Global and Core Modules/Core Modules/Engine/Events and Module Root.md#savereadrequest>), decoding `.ldc` directly into runtime data without intermediate JSON (legacy compressed-JSON `.ldc` saves are unsupported). Save encryption is independent of project JSON encryption, though native Pack Options groups both under **Encrypt game data**.
- **Save writes and completion**: `Source.Save.SaveGame(path, instance)`, `SaveSlot(slot, instance, screenImage?)` and the Blueprint `SaveGame` node return only after the file is committed. The Save/Load window uses `Source.Save.BeginSaveSlot(slot, instance, screenImage?)` and quick-save uses `Source.Save.BeginAutoSave(maxSlots, instance, screenImage?)`; both snapshot gameplay state on the call and return an `Engine.SaveWriteRequest`. Quick-save selects the first empty slot (or the oldest slot when full) in the same queued operation as the write. Accepted writes atomically replace slots in submission order, preserve the previous save on failure, complete before normal shutdown exits and wait for IndexedDB synchronisation on WebGL. Quick-load consumes the last unreported quick-save result even if the map scene closed during the write, waiting when necessary to load that exact slot on success or play the buzzer on failure; a later manual slot write supersedes the outstanding result.
- **Screenshots on `GameInstance`**: Both asynchronous slot-write methods (`BeginSaveSlot` and `BeginAutoSave`) track the pending request on `instance` without blocking for PNG encoding. `GameInstance:getScreenshot()` and `asDict()` (unless `includeScreenshot` is `false`) resolve the most recently committed write's PNG byte array on demand; failed writes keep the previous screenshot, and `setScreenshot` replaces it directly.
- **Loading and previews**: `GetSavePath(slot)` returns the 1-based slot path for the active format. Slot scans and thumbnail previews wait for earlier ordered save operations and then run on their own worker without constructing gameplay objects, so a slow preview never blocks later saves from committing. The Save/Load window and quick-load queue a full read behind previously submitted writes through `Save.BeginLoadGame(path)`: the worker decodes the save and the game thread converts the data across ticks via `request:poll()`, after which `Save.FinishLoadGame(request, path)` restores the instance (returning `nil` on missing, unreadable or invalid saves so the UI plays the buzzer and, in the window, restores input). `Save.LoadGame(filePath)` and the Blueprint load node wait for restoration synchronously.
- **Save/Load window**: `open` accepts `initialMode` as `Enums.SaveLoadMode.LOAD` (`"load"`, default) or `.SAVE` (`"save"`; load-only windows stay in load mode). `onClose(reason)` receives `Enums.SaveLoadCloseReason.CANCEL` (`"cancel"`), `.SAVED` (`"saved"`) or `.LOADED` (`"loaded"`) after closing. The window shows loading, empty and failed states, preselects the most recently modified slot (or slot 1 when none exists), and focuses it once both the background scan and open animation finish. While resolving a confirmed save or load, the window locks tab, slot and cancel input and prevents the parent menu from switching panels or closing. On save, success refreshes details and closes with `SAVED`, whereas failure plays the buzzer and restores input so the player can retry or cancel. New screenshots preserve aspect ratio up to `224 × 168` pixels (larger existing screenshots stay readable).

> **Important:** Changing `SAVE_AS_LDC` does not rename or migrate existing slots — choose the format before release or write a migration. Save-version upgrades, backups, cloud synchronisation and custom tuple-key record formats are project responsibilities.

## Native containers at data boundaries

Convert Standard `list`, `tuple` and `dict` values to ordinary Lua tables before writing JSON or LDC:

```lua
local Engine = require("Engine")
Engine.saveData("slot.ldc", payload:toTable())
```

Decoding either format produces plain Lua tables: arrays carry logical length in `n`, root `null` and `null` array slots become `nil`, and `null` object fields keep `cjson.null`. See [Ludork Lua Advanced](<../../Getting Started/Ludork Lua Advanced.md>) for tuple-key strings, `cjson.null` handling and record-array reconstruction; never persist an internal tuple hash.
