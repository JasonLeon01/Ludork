# Windows, HUD and Shops

This page documents the map windows, HUD shortcuts, shops, dialogue, Floor Teleporter previews, tutorials and player-name window added by the Magic Tower template. For shared window chrome, selection, touch, input, virtual joystick and Config rules inherited from the base project, see [Windows, Menus, Input and Controls](<../../Lua and Blueprint Scripting/Default Gameplay/Windows Menus Input and Controls.md>).

## Map windows and in-game menu

- **Eager vs. lazy construction**: Map entry creates the player HUD (`HUDPlayerAttr`) and Region Title immediately. All optional map windows (Menu, Item, Equip, shops, Shop Records, Save/Load, Config, Enemy Book, Encyclopedia, Floor Teleporter, Player Name and Message) use separate [`LazyWindow` handles](<../../Lua and Blueprint Scripting/Declarative UI/Runtime Contract.md#create-optional-windows-on-first-use>) and construct on first display (Message constructs on the first message or choice). Opening Menu does not instantiate unused sub-windows.
- **In-game menu**: Lists **Items**, **Equipments**, **Files**, **Config** and **Return to Title**. `WindowMenu.new(player, windows, onExit)` runs `onExit` after the closing animation while the scene owns destination routing and assigns one stacking layer to the menu and its sub-windows. Opening **Config** overlays the menu and deactivates the command list; closing returns focus to the menu.
- **Templates and preview placeholders**: Enemy Book and Encyclopedia assets include `#TAB` and `#ITEM` preview children and use [`CharacterView`](<../../Lua and Blueprint Scripting/Global and Core Modules/Core Modules/Engine/Layout and Image Controls.md#characterview>) with authored cell sizes while Controllers measure localised labels and special tags. Enemy Book distinguishes enemies with the same ID whenever their `surfaceProperties` or material overrides differ, and both windows display those values from the Actor snapshot.
- **Live locale refreshes**: `SceneMap` owns one `LocaleChanged` subscription for long-lived map windows. Active dialogue keeps its raw speaker, message/choices, explicit `localeArgs` and snapshots of node-local and instance variables so template localisation and string `localeArgs` rerun in place; Item/Equip details, shops, attribute shops, Enemy Book, `WindowEnemyEncyclopedia`, `WindowFloorTeleporter`, Menu and visible Region Titles refresh in place while preserving selection, mode, focus and previews. Hidden windows refresh on next open; HUD controllers manage their own subscriptions.

### Magic Tower window transitions

In addition to the base transitions in [Window transitions](<../../Lua and Blueprint Scripting/Default Gameplay/Windows Menus Input and Controls.md#window-transitions>), Magic Tower defines the timelines below:

| UI | Timeline behaviour |
|---|---|
| Map Menu | `FadeIn`/`FadeOut`: local X `-192` to `0` and back, plus colour. |
| Item and Equip | Menu animations only (`Enums.WindowTransitionProfile.MENU`). Save/Load supports both `DEFAULT` and `MENU` profiles. |
| Message | `Panel` colour only. |
| Game Over | Colour-only `FadeIn` (`0.5` s) and `FadeOut` (`1` s). Scene switching waits for `FadeOut`, which holds its transparent final frame until disposal. |
| Region Title | `Display` holds colour for `1` s, then fades over `1` s. |

Using an inventory item triggers its callback once the item window hides, and an open menu then closes and restores movement once no blocking window is open.

## Shops and dialogue

- **Item shops**: Load `Enums.ShopMode` (`BUY = "buy"`, `SELL = "sell"`) for `WindowShop:setMode(mode)`. The two-column item list stays focused while **Q**/**E**, **LB**/**RB**, mouse or touch switches tabs (resetting cursor and scroll; transactions preserve valid selections). Cells show icons and owned counts; details show localised name, description, `Price` label and right-aligned price. Selling pays `floor(price / 2)` GOLD and hides zero-price items. Buy-only shops hide tabs and centre remaining panes. Cancel closes the shop, restores movement and blocks map input for one frame.
- **Attribute shops**: Expose snapshots via `getOffers()` and validate purchases via `purchaseAttribute(key)`. A scalar price reference is shared across offers, whereas an array assigns per-offer prices; each purchase increments its price.
- **Dialogue (`WindowMessage`)**: Uses a full-screen Canvas and transparent `FunctionalImage` to consume one click/tap for plain-message confirmation; choice mode (up to four options without a ScrollBox) disables that layer so blank-space clicks cannot pick a choice. `SceneMap` blocks map input only while dialogue is active. Dialogue, tutorial and window APIs return `Engine.AsyncOperation` (see [Lua waiting and results](<Node Functions/Dialogue.md#lua-waiting-and-results>)).
- **Dialogue voice lifetime**: `GlobalFunctions.Dialogue.ShowVoiceMessageByTag` and `ShowVoiceMessage` display the message immediately while preloading the voice audio, starting playback once decoding finishes if the dialogue is still active (replacing a dialogue cancels the previous one). Completing or cancelling the dialogue discards pending playback or stops its active voice; on completion this occurs before `FinishedDialogue` resumes downstream nodes so a subsequent `SetEffect` applies to the next voice. Leaving or destroying the map scene also stops the active global Voice, whereas ordinary message nodes leave unrelated Voice playback untouched.

## Floor Teleporter and static previews

- **Eligibility and single-map mode**: Lists maps in the current region that have recorded telepoints (maps without a region have none). With zero eligible maps, it plays the buzzer and refuses to open even when the player owns the item (without locking movement, taking focus or building previews). With one map, it opens directly on its first telepoint (requiring explicit confirmation; Cancel closes).
- **Multi-map mode**: With multiple maps, it opens the floor list with the current map selected and scrolled into view (or the first entry if absent), toggling the left pane between floor and telepoint lists (telepoints start at entry 1; Cancel returns to floors). Opening resolves the initial mode and selection before rendering its single preview.
- **Scrolling and naming**: Long map and telepoint names use [ListView child scrolling](<../../Lua and Blueprint Scripting/Global and Core Modules/Core Modules/Engine/Layout and Image Controls.md#listview>) inside fixed selection rectangles without shifting the right-side preview. A composite-world manifest appears as one floor with children at world offsets. Uncached map titles load in the background: both the floor list and [visited-shop list](#visited-shops) display the localised map key until the title arrives, then update labels in place without changing rows, selection or scroll position. Labels resolve recorded tags via `LOC` (falling back to localised `POINT` numbers for blank/auto tags, or the raw tag if untranslated).
- **Discovery and stair pairing**: Set each stair Blueprint's `stairDirection` for opposite-direction matching; telepoints record on stair transfers or `Teleporter:goToMap` even before acquiring the Teleporter item (opening the window or approaching stairs does not record). See [Teleporter](<Source Classes/Teleporter.md>) and [Gameplay Configuration and Saves](<Gameplay Configuration and Saves.md#save-data-collections>).
- **Preview rendering**: Previews update on keyboard, mouse or touch focus at fixed scale, clamped to map/manifest bounds and centring axes smaller than the viewport. They render from [static Actor display records](<../../Lua and Blueprint Scripting/Default Gameplay/Runtime Data Configuration and Saves.md#static-actor-display-data>) with material time fixed at `0`, excluding gameplay-script-only visuals.
- **Preview persistence and cache invalidation**: Destroyed tags and their children are filtered out before creating records or textures; added, moved and terrain edits plus declarative `ChildActorComponent` children restore without running callbacks, and ordinary maps honour region hiding. `ConditionalActor` visibility evaluates against live variables without subscriptions (variable edits invalidate cached textures, and reopening clears preview models, textures and class templates).

## Player HUD shortcuts

At full scale, the player HUD mounts its native `WrapBox` `8` logical pixels below the keys, flowing available shortcut buttons left to right without empty slots and wrapping when the row fills:

1. **Enemy Book** (when the player owns `Item.EnemyBook`; uses the item's icon).
2. **Floor Teleporter** (when the player owns `Item.Teleport`; uses the item's icon).
3. **Visited shops** (when `GameInstance` has at least one shop record; uses `Assets/System/shop.png` and obeys [Visited shops](#visited-shops) opening rules, including Teleporter ownership).

At default HUD scale, icons measure `32 × 32` with an `8`-pixel gap; mobile and Web expand each button's [touch area](<../../Lua and Blueprint Scripting/Global and Core Modules/Core Modules/Engine/Runtime Values and Functional Controls.md#touch-capture>) to `40 × 40`. Whenever the visible [virtual joystick](<../../Lua and Blueprint Scripting/Default Gameplay/Windows Menus Input and Controls.md#virtual-joystick>) would overlap the HUD, the status rows tighten and the keys and shortcuts shift upwards, scaling the HUD down as a unit if additional clearance is still needed. The HUD checks for overlap again when the window resizes or the joystick changes visibility. If the joystick is hidden or fits entirely inside the left margin beside the game canvas, the HUD keeps its default layout. Activating a shortcut never takes keyboard focus or replaces hotkeys.

- **Binding and event-driven refreshes**: `Source.Windows.HUDPlayerAttr.new(instance, openMenuCallback?, shortcutCallbacks?)` binds to `GameInstance` (with optional `enemyBook`, `floorTeleporter` and `shopRecords` callbacks wired by `SceneMap`). Call `setInstance(instance)` after loading or switching the primary player. Shortcuts rebuild only initially, on rebind, on `PlayerChanged` inventory events for the current player, and on [shop-record changes](<Gameplay Configuration and Saves.md#save-data-collections>) for the current instance (never polled per frame).
- **HUD event subscriptions**: Subscribes to `Enums.EventKey.LocaleChanged`, `Enums.MotaEventKey.AbilitySystemChanged` and `Enums.MotaEventKey.PlayerChanged`, ignores events whose `owner` is another battler, and updates only changed controls. Payloads use `Enums.AbilitySystemChangeKind` (`Attribute`, `State`) or `Enums.PlayerChangeKind` (`Inventory`, `Name`, `Map`) under `Source.Configs.EventChangePayload`. Owned subscriptions and callbacks release with the HUD.

## Visited shops

- **Opening**: Releasing **V** opens `WindowShopRecords` when shop recording is enabled, the player owns the Teleporter item, at least one shop is recorded and the scene allows opening a window.
- **List display**: Shows records across all regions as single-column rows displaying localised `mapName` (or `worldName`), a space and the localised recorded tag, with in-row scrolling for long text. Reopening resets selection to row 1 and top scroll; language switches update labels without resetting selection or scroll.
- **Recording**: Both item and attribute shops record successful openings when opened from an Actor with a map identity (see [Shop Actors](<Node Functions/Mota.md#shop-actors>) and [Save data collections](<Gameplay Configuration and Saves.md#save-data-collections>)).
- **Remote execution**: Confirming a row closes the list and runs that shop's complete `onCollision` event with the current player as `other` while keeping the player on the current map. The shop Actor constructs independently from its saved map placement (`BPClassVarChanged` and world coordinates) without loading the target map scene, mutating shared class defaults or running `onCreate` — shop graphs must rely on configured fields and live game variables rather than target-map attachment or `onCreate` state. Dialogue, conditions and post-shop logic execute normally.
- **Closing and missing records**: Closing the shop returns directly to map play without reopening the list, and cancelling the list restores movement. A missing map or tag plays the buzzer while leaving the list and saved record intact (delete obsolete entries with `removeShop`). Remote openings never re-record the shop under the player's current map.

## Map introduction

On `Map_01`, moving into the `EmitterShowcase` Actor starts the introductory guides. The Actor stays on the map, and later collisions skip guides already recorded in the current game.

- **Configuration**: `Source.Configs.Tutorial` maps tutorial keys to `{ rect: sf.IntRect, text: string }` using fixed logical screen coordinates (update rectangles if UI layout changes). The `onCollision` graph in `BP_EmitterShowcase` passes the keys to `ShowTutorial` in order using `ForEach`. The scene component displays the requested guides independently of the map name and Actor tag (see [Tutorials](<Node Functions/Mota.md#tutorials>)). `Source.Tutorial` routes the request to the active scene.
- **Presentation**: The spotlight contracts to `rect` over `0.25` seconds while blocking input, dimming the rest of the screen (including HUD and margins) with a `40%`-opaque grey curtain, flashes the border once, and then enables [confirmation](<../../Lua and Blueprint Scripting/Global and Core Modules/Core Modules/Engine/Input and Services.md#inputcapture>). Explanations render in size-12 outlined localised text (refreshing on language change), wrapping to screen width first, anchoring left-aligned at the bottom-middle of `rect`, shifting left to stay inside the right edge, and flipping above top-middle if space below is insufficient.

## Player name window

The NPC beside `Map_01`'s starting point opens `WindowPlayerName` and pauses map input until closed. Use **Tab** / **Shift+Tab** and directional keys to switch between the text input and **Confirm** (which stays visible across all devices).

- **Mouse and touch**: Activate the input or **Confirm** directly; submitting the mobile/Web system input dialog updates the draft without closing the window.
- **Keyboard**: **Enter** / **Space** applies the name when **Confirm** has focus, or starts editing otherwise. **Escape** exits editing first, and a second press discards the draft and closes the window.
- **Gamepad**: **A** starts editing (even while **Confirm** is focused). Holding **X** for one second (`gamepadButton = "X"`, `gamepadLongPress = true` on the button asset, without populating `GamepadHintBar`; see [Button](<../../Lua and Blueprint Scripting/Global and Core Modules/Core Modules/Engine/Runtime Values and Functional Controls.md#button>)) applies the name regardless of focus. **B** (or the return button) exits editing on first press and discards/closes on the second.
- **Validation and HUD**: Invalid names disable **Confirm** (see [Source.MapActors.Player](<Source Classes/Player.md>)). The HUD displays the confirmed name above the player's level, truncated to fit.

## Region-aware map previews

When `GameMap.HideDisconnectedRegions` is enabled, Enemy Book filters out Actors hidden by the player's current region before grouping and deduplicating. Floor Teleporter previews use the selected telepoint as the observer, even on the current floor. Selecting a different destination region or editing terrain invalidates the preview cache. Region hiding is visual only and never modifies telepoint records or destinations (see [Disconnected regions](<../../Lua and Blueprint Scripting/Global and Core Modules/Global APIs/GameMap.md#disconnected-regions>)).
