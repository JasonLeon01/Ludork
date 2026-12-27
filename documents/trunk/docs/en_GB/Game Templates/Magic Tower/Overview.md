# Magic Tower Overview

The **Magic Tower** game template (`GameTemplates/MOTA/` or `GT_MOTA.tar.gz`) builds a complete top-down tower RPG on top of the Empty project base. Select **Magic Tower** under **Game template** when [creating a project](<../../Getting Started/Project Templates.md>).

## What Magic Tower adds

- **Movement and combat:** [`Source.MapActors.MotaActor`](<Source Classes/MotaActor.md>) adds grid-cell stepping, scripted routes and four-way A* pathfinding; [`Source.Battler`](<Source Classes/Battler.md>) and [`Source.Gameplay`](<Source Classes/Gameplay.md>) add turn-based combat, combat specials, movement hazards (`Domain`, `Flank`, `Blockade`) and status effects. See [Actors, Enemies, Items and Equipment](<Actors Enemies Items and Equipment.md>).
- **Windows, HUD and dialogue:** Adds the side HUD (`HUDPlayerAttr`), in-game menu, inventory and equipment windows, item and attribute shops, visited-shop shortcuts, Enemy Book and Encyclopedia, Floor Teleporter with static previews, dialogue (`WindowMessage`), player rename (`WindowPlayerName`) and spotlight tutorials (`WindowTutorial`). See [Windows, HUD and Shops](<Windows HUD and Shops.md>).
- **[Online leaderboard](<../Overview.md#online-leaderboards>):** Talk to the keeper at (8, 10) on the first floor (`Source.MapActors.LeaderboardKeeper`) to submit your current HP, view the top 10 or leave. When server integration is disabled, the keeper is hidden and does not block the tile.
- **[h5mota victory settlement](<../../Editor User Guide/h5mota API Integration.md#magic-tower-victory-settlement>):** Touch the Actor at (9, 9) on `Map_03` to finish the game, pick a ranking from `Scripts/Source/Configs/H5MotaBoards.lua`, enter an optional signature in `WindowH5MotaName` and submit a WebGL score to h5mota.
- **Configuration, General Data and saves:** Adds `Data/Configs/Gameplay.json` overrides, the seven [General Data schemas](<General Data Reference/Overview.md>) (`Class`, `Enemy`, `Equip`, `Item`, `Player`, `Special`, `State`), Magic Tower `Source.Data` queries and `CreateGeneralAttributeSet`, party/inventory/equipment/state persistence, and `telepoints`, `triggeredTutorials` and `shops` save collections. See [Gameplay Configuration and Saves](<Gameplay Configuration and Saves.md>).
- **Blueprint libraries and Script Mixins:** Adds five Blueprint node modules under `Scripts/GlobalFunctions/` ([Dialogue](<Node Functions/Dialogue.md>), [Gameplay](<Node Functions/Gameplay.md>), [Mota](<Node Functions/Mota.md>), [Movement](<Node Functions/Movement.md>) and [Player](<Node Functions/Player.md>)), five attachable [Script Mixins](<Game Mixins.md>) (`Bottle`, `Gem`, `Door`, `KeyDoor`, `ConditionDoor`), and step-by-step authoring [Recipes](<Recipes/Consumables.md>).
- **Extended base entry points:** Replaces `Source.MapActors.Player`, `Source.GameInstance`, `Source.Scenes.SceneMap`, `Source.Data`, `Source.Configs.Gameplay`, `Source.GameClear`, `Source.Configs.BlueprintTypes`, `Data/Configs/System.json`, `Data/Configs/Audio.json`, `Data/Maps/Map_01.json` and `.emmyrc.json` as whole files, and stores incremental `Data/Locale/Locale.xlsx`, `Data/Locale/NodeLocale.xlsx` and `Data/Locale/LabelLocale.xlsx` overlays merged on top of the Empty base during project creation. See [Source Classes](<Source Classes/SceneMap.md>) for the extended scene and Actor contracts.
- **Map viewport and audio cues:** `Source.Configs.Gameplay.Apply()` sets `GameMap.MapViewRect` to `sf.IntRect.new(192, 32, 416, 416)` to leave space for the left HUD, and `Data/Configs/Audio.json` supplies the shop, door, stair, pickup and equipment sound cues.
- **Official plug-in support:** [Official Mota Map Fill](<../../Plug-in Development and Installation/Official Plug-ins/Mota Map Fill.md>) requires the Magic Tower `Player`, `Enemy`, `DoorBase`, `Teleporter` and `MotaBattleAbility` contracts.

## Magic Tower enum modules

Magic Tower adds the handwritten enum modules below under `Scripts/Enums/` (in addition to the base project enums listed in [Enum modules](<../../Lua and Blueprint Scripting/Lua Runtime and Modules.md#enum-modules>)):

| Enum module | Values or purpose |
|---|---|
| `Enums.StairDirection` | `None`, `Up`, `Down` (stored as the same strings) |
| `Enums.BattleResultCode` | `WIN = 1`, `CANNOT_DAMAGE = 2`, `LETHAL_COUNTER_DAMAGE = 3` |
| `Enums.CriticalResultCode` | `VALUE = 1`, `NOT_NEEDED = 2`, `UNKNOWN = 3` |
| `Enums.DamageHintLevel` | `NONE = 0`, `BATTLE = 1`, `MAP = 2` |
| `Enums.ShopMode` | `BUY = "buy"`, `SELL = "sell"` |
| `Enums.MotaEventKey` | `AbilitySystemChanged`, `PlayerChanged`, `ShopRecordsChanged` |
| `Enums.AbilitySystemChangeKind` | `Attribute`, `State` payload kinds |
| `Enums.PlayerChangeKind` | `Inventory`, `Name`, `Map` payload kinds |
| `Enums.MovementLatentOutput` | `STARTED = 0`, `FINISHED = 1` execution output indices |
| `Enums.CombatResolutionCode` | Intermediate [combat resolution results](<Source Classes/Gameplay.md#motabattleability>) |
| `Enums.MovementResultCode` | [Movement-hazard query and commit results](<Source Classes/Gameplay.md#movementspecials-and-movement-danger>) |
| `Enums.PlayerNameValidationError` | [Player name validation errors](<Source Classes/Player.md#lua-runtime-api>) |
