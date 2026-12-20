# Magic Tower Overview

The **Magic Tower** game template (`GameTemplates/MOTA/` or `GT_MOTA.tar.gz`) builds a complete top-down tower RPG on top of the Empty project base. Select **Magic Tower** under **Game template** when [creating a project](<../../Getting Started/Project Templates.md>).

## What Magic Tower adds

- **Movement and combat:** [`Source.MapActors.MotaActor`](<Source Classes/MotaActor.md>) adds grid-cell stepping, scripted routes and four-way A* pathfinding; [`Source.Battler`](<Source Classes/Battler.md>) and [`Source.Gameplay`](<Source Classes/Gameplay.md>) add turn-based combat, combat specials, movement hazards (`Domain`, `Flank`, `Blockade`) and status effects. See [Actors, Enemies, Items and Equipment](<Actors Enemies Items and Equipment.md>).
- **Windows, HUD and dialogue:** Adds the side HUD (`HUDPlayerAttr`), in-game menu, inventory and equipment windows, item and attribute shops, visited-shop shortcuts, Enemy Book and Encyclopedia, Floor Teleporter with static previews, dialogue (`WindowMessage`), player rename (`WindowPlayerName`) and spotlight tutorials (`WindowTutorial`). See [Windows, HUD and Shops](<Windows HUD and Shops.md>).
- **[Online leaderboard](<../Overview.md#online-leaderboards>):** Talk to the keeper at (8, 10) on the first floor (`Source.MapActors.LeaderboardKeeper`) to submit your current HP, view the top 10 or leave. When server integration is disabled, the keeper is hidden and does not block the tile.
- **Configuration, General Data and saves:** Adds `Data/Configs/Gameplay.json` overrides, the seven [General Data schemas](<General Data Reference/Overview.md>) (`Class`, `Enemy`, `Equip`, `Item`, `Player`, `Special`, `State`), Magic Tower `Source.Data` queries and `CreateGeneralAttributeSet`, party/inventory/equipment/state persistence, and `telepoints`, `triggeredTutorials` and `shops` save collections. See [Gameplay Configuration and Saves](<Gameplay Configuration and Saves.md>).
- **Blueprint libraries and Script Mixins:** Adds five Blueprint node modules under `Scripts/GlobalFunctions/` ([Dialogue](<Node Functions/Dialogue.md>), [Gameplay](<Node Functions/Gameplay.md>), [Mota](<Node Functions/Mota.md>), [Movement](<Node Functions/Movement.md>) and [Player](<Node Functions/Player.md>)), five attachable [Script Mixins](<Game Mixins.md>) (`Bottle`, `Gem`, `Door`, `KeyDoor`, `ConditionDoor`), and step-by-step authoring [Recipes](<Recipes/Consumables.md>).
- **Extended base entry points:** Replaces `Source.MapActors.Player`, `Source.GameInstance`, `Source.Scenes.SceneMap`, `Source.Data`, `Source.Configs.Gameplay`, `Source.GameClear`, `Source.BlueprintRuntime`, `Data/Configs/System.json`, `Data/Configs/Audio.json`, `Data/Maps/Map_01.json` and `.emmyrc.json` as whole files, and stores incremental `Data/Locale/Locale.xlsx`, `Data/Locale/NodeLocale.xlsx` and `Data/Locale/LabelLocale.xlsx` overlays merged on top of the Empty base during project creation. See [Source Classes](<Source Classes/SceneMap.md>) for the extended scene and Actor contracts.
- **Map viewport and audio cues:** `Source.Configs.Gameplay.Apply()` sets `GameMap.MapViewRect` to `sf.IntRect.new(192, 32, 416, 416)` to leave space for the left HUD, and `Data/Configs/Audio.json` supplies the shop, door, stair, pickup and equipment sound cues.
- **Official plug-in support:** [Official Mota Map Fill](<../../Plug-in Development and Installation/Official Plug-ins/Mota Map Fill.md>) requires the Magic Tower `Player`, `Enemy`, `DoorBase`, `Teleporter` and `MotaBattleAbility` contracts.

## h5mota API

On `Map_03`, touching the Actor at (9, 9) asks whether to finish the game. Choosing **No** or cancelling resumes play; choosing **Yes** runs [GameClear](<../../Lua and Blueprint Scripting/Node Functions/Scene.md#scene>) and then calls `BackToTitle`. The prompt appears even when [WebGL integration](<../../Editor User Guide/Run Debug and Package.md#webgl>) is disabled, in which case **Yes** returns directly to the title screen. Neither defeat nor the built-in Ludork Server leaderboard triggers this flow.

When integration is enabled, the player first picks a ranking, and the separate `WindowH5MotaName` window opens with a blank field for a display name or h5mota ID. Selecting **Continue** shows the score summary for final confirmation. Leaving the field blank submits anonymously without changing the character's in-game name; when the player is signed in on h5mota and the signature contains their numeric account ID, the platform associates the score with that account. Keyboard navigation uses **Tab** to cycle through the input field, **Cancel** and **Continue** (**Shift+Tab** reverses the order), **Up** to return to the input, and **Left**/**Right** to select **Cancel** and **Continue**; the return button, right-click and **Esc** cancel the signature.

While the score is being sent, the progress message stays on screen and cannot be dismissed manually. Skipping submission, cancelling the signature or dismissing the result message resumes the Blueprint. If the request times out after 15 seconds, the game reports an uncertain result and does not retry automatically.

If another dialogue takes over, the player dies or the scene exits during settlement, the game cancels the flow without running the `Finished` branch, so the Actor does not return the player to the title screen. Any late network response is ignored and will not overwrite the new dialogue, though the platform may already have received the score.

### Configure the rankings

Each key in `Scripts/Source/Configs/H5MotaBoards.lua` is sent verbatim as `ending`, and its function runs once at the start of settlement to return the integer submitted as `hp`. The template includes only the first entry below; the second shows how to add a custom ranking:

```lua
local boards = {
    H5MOTA_HP = function (scene)
        return scene:getPlayer().attributes.HP
    end,
    ["Gold"] = function (scene)
        return scene:getPlayer().attributes.GOLD
    end
}
return boards
```

Add display translations for these keys on the **H5MotaEndings** sheet of `Data/Locale/Locale.xlsx` and run **Export**; untranslated keys appear as written, and the selection menu sorts entries by key. For example, the default entry displays **HP** in English and **生命榜** in Chinese while submitting `H5MOTA_HP` in both locales—use `["生命榜"]` as the key if you want to submit `生命榜` verbatim. Braces in ranking keys and translations are shown literally rather than interpolated. Register matching endings and difficulties on h5mota so completion counts are tallied properly.

At pack time, the packer reads the literal region table in `Scripts/Source/Configs/RegionDict.lua` to generate `project/floors.min.js`. Duplicate floor paths count once and each composite world counts as a single floor, giving the sample template four floors. For play-time statistics and custom game flows, see [the shared Lua API](<../../Lua and Blueprint Scripting/Default Gameplay/New Game Title and Scene Flow.md#h5mota>).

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
