# Gameplay Configuration and Saves

This page documents Magic Tower's `Gameplay.json` overrides, General Data queries, party and player persistence, and tower-specific save collections. For shared configuration paths, `Global.Data`, static Actor previews, Game Variables, map/world persistence and `.json`/`.ldc` save mechanics, see [Runtime Data, Configuration and Saves](<../../Lua and Blueprint Scripting/Default Gameplay/Runtime Data Configuration and Saves.md>).

## Shared Gameplay configuration

`Data/Configs/Gameplay.json` stores project-wide overrides for shared Magic Tower script defaults. Edit them in [Database → System Config → Gameplay](<../../Editor User Guide/Project Settings and Asset Layout.md#system-config>).

| Key | Type | Script default | Effect |
|---|---|---|---|
| `enemyDamageHintLevel` | `Enums.DamageHintLevel` | `BATTLE` (`1`) | Sets `EnemyDamageText.EnemyDamageHintLevel`: `NONE` (`0`) hides expected-damage hints, `BATTLE` shows enemy readouts, and `MAP` (`2`) also shows movement-danger cell totals. Owning the required Item gates hints; actual damage particles are unaffected. |
| `enemyDefeatShatterEffectEnabled` | boolean | `true` | Sets `Enemy.DefeatShatterEffectEnabled`, toggling the [enemy-defeat shatter effect](<Actors Enemies Items and Equipment.md#enemy-defeat-shatter-effect>). |
| `hideDisconnectedRegions` | boolean | `false` | Sets `GameMap.HideDisconnectedRegions`, enabling the [tile mask for disconnected regions](<../../Lua and Blueprint Scripting/Global and Core Modules/Global APIs/GameMap.md#disconnected-regions>) on newly constructed ordinary maps. |
| `enableShopRecord` | boolean | `true` | Sets `GameInstance.EnableShopRecord`. Disabling stops new shop records and the [visited-shop shortcut](<Windows HUD and Shops.md#visited-shops>) without deleting saved records. |
| `maxSaveSlots` | positive integer | `100` | Sets `WindowSaveSlot.MAX_SAVE_SLOTS` for the slot list and quick-save, quick-load and latest-slot queries. Lowering it hides higher slots without deleting their files. |
| `tutorialShrinkDuration` | finite positive number (seconds) | `0.25` | Sets `WindowTutorial.SHRINK_DURATION`, the tutorial mask contraction time. |

- **JSON override schema**: Fields use string `type` values (`"int"`, `"float"`, `"bool"`), `nullable: true` to permit script defaults, and `enum: "Enums.DamageHintLevel"` for enum choices. Overrides store under `value` with no separate `useDefault` flag; new Gameplay files default every override to `null`.
- **`null` vs. concrete overrides**: `null` selects **Use default** (leaving the script default active without assigning `nil`), whereas explicit `false` and `0` are concrete overrides (`0` selects `NONE` for damage hints, but fails validation for positive numeric fields). `Source.Configs.Gameplay.Apply()` also configures the Magic Tower map viewport (`GameMap.MapViewRect`).
- **`scriptDefault` source reference**: Every nullable field requires `scriptDefault: { module, field }` pointing to a Lua file under `Scripts` and a `table.field` assignment (such as `Controller.MAX_SAVE_SLOTS`). The editor parses one unconditional top-level assignment of scalar literals, imported enum members or simple scalar arithmetic without executing Lua; missing files or unsupported expressions keep **Use default** selected and report an error.
- **Startup application and runtime overrides**: `Source.System.Init()` calls `Source.Configs.Gameplay.Apply()`, which validates every value and fails startup on invalid types, enum values or ranges. JSON edits take effect after saving and restarting (not via Lua hot reload). Scripts can toggle `GameInstance.EnableShopRecord` directly at runtime without erasing recorded shops.

## Magic Tower data services and variables

- **`Source.Data` queries**: Magic Tower's `Source.Data` supplies `Source.MapActors.ConditionalActor` and `Source.Components.ChildActorComponent` to `Global.Data.InitializeRuntime(options)` and adds typed General Data helpers (`GetGeneralClassData`, `GetGeneralEnemyData`, `GetGeneralPlayerData`, `GetGeneralEquipData`, `GetAllGeneralEquipData`, `GetGeneralItemData`, `GetAllGeneralItemData`, `GetGeneralSpecialData`, `GetGeneralStateData`) alongside `CreateGeneralAttributeSet(typeName, memberID)`.
- **Initial game variables**: Magic Tower declares `MTExample = 0` and `ShopPrice = 20` in `Scripts/Source/Configs/GameVariables.lua`.
- **Region order**: `Source.Configs.RegionDict` maps region names (configured via `startRegion` in `Data/Configs/System.json`) to ordered map paths for adjacent-floor travel and the Floor Teleporter; it does not describe composite-world layout or streaming.

## Players and party persistence

- **Party storage and order**: `GameInstance` extends `Source.MapGameInstance`, keeping ordered keys in `_playerKeys` and objects in `_players`, keyed by the non-empty, unique Player General Data key (`Player.ID`). `getPlayers()` returns the live dictionary; `getPlayerKeys()` returns the live order (its first key is the primary player returned by `getPlayer()`). `getPlayerByIndex()` resolves 0-based indices; `setPlayer(playerKey)` and `setPlayerByClass(playerClass)` promote an existing member to primary; `addPlayerByClass(playerClass, mapPath, position)` appends a member with its required map/cell; `removePlayerByClass` also removes that key's stored map.
- **Player serialisation**: Saves mirror `playerKeys` and `players` (every key must match exactly one entry with the same restored `Player.ID`), plus a required `customName` string alongside `attr` (`""` selects the localised General Data default; non-empty values must be pre-trimmed and satisfy [Source.MapActors.Player](<Source Classes/Player.md>)).
- **Persisted attributes and inventory**: Each Magic Tower Player saves inventory and equipment counts, equipped IDs and State stacks. Its `attr` object comes from `getNumericAttributeBases()` and must include a finite Base value for every numeric attribute in the Player's current Attribute Sets, matching the generated `int`/`float` schema. Loading rebuilds non-numeric fields from Player General Data and recalculates derived Current values.
- **Load rebuild order**: Loading restores Base values first, then Item abilities, equipment Effects and State Effects without running initial-equipment or member graphs. Handles, derived Current values, transient Effects, ability specs and tags are not saved — custom persistent additions require their own record and rebuild logic.

## Save data collections

Magic Tower extends the base save schema (version `1`) with the collections below:

- **`telepoints`**: Maps normalised map paths (manifest paths + world coordinates for worlds) to ordered `{ position = {x, y}, tag = "raw tag" }` records (`sf.Vector2u` at runtime; unlocalised string tags). `GameInstance:recordTelepoint(mapPath, position, tag)` preserves the first entry per `(map, position)`; `getTelepoints(mapPath)` returns records, `getVisitedMapPaths()` returns sorted paths (copy), and `getTelepointsForMap(key)` matches ignoring extensions (copy).
- **`triggeredTutorials`**: Required array of unique tutorial keys in display-start order (`list<string>` at runtime, `[]` in a save with no entries). Loading validates the native reader's `n` count against array elements and rejects holes or invalid keys. `hasTriggeredTutorial(key)` queries history and `recordTriggeredTutorial(key)` appends once when mask contraction starts (not while queued).
- **`shops` record format**: Required shared array of `[mapPath, mapTag]` pairs using normalised map/manifest paths and `Actor:getMapTag()`. Entries are unique by full pair in first-visit order, with `[]` for an empty list.
- **`shops` API and events**: `GameInstance:getShops()` returns a copy; `recordShop(mapPath, tag)` adds a pair while `GameInstance.EnableShopRecord` is enabled (successful shop open records without requiring a purchase; see [Visited shops](<Windows HUD and Shops.md#visited-shops>)); `removeShop(mapPath, tag)` removes even when recording is disabled. Both return whether the list changed, publishing `Enums.MotaEventKey.ShopRecordsChanged` (`Source.Configs.ShopRecordsChangePayload`, `{ instance = self }`) only on real changes so subscribers can match `instance`. Revisiting a removed shop can record it again.
