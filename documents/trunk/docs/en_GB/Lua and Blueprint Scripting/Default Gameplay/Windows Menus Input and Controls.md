# Windows, Menus, Input and Controls

This page covers the base project's window chrome, transitions, selection, touch, input, virtual joystick and Config controls. For Magic Tower's HUD shortcuts, in-game menu, shops, dialogue, Floor Teleporter, tutorials and player-name window, see [Magic Tower: Windows, HUD and Shops](<../../Game Templates/Magic Tower/Windows HUD and Shops.md>). To build custom UI assets and Controllers, see [Declarative UI Authoring Workflow](<../Declarative UI/Authoring Workflow.md>).

## Windows and menus

Default windows follow the [Declarative UI Runtime Contract](<../Declarative UI/Runtime Contract.md>): each screen owns one top-level asset with nested sub-panes, sibling input hosts reuse nested lists and scroll boxes, menus keep stable command keys separate from display text, and overflowing lists use [`Engine.ScrollBox`](<../Global and Core Modules/Core Modules/Engine/Layout and Image Controls.md#scrollbox>).

- **Lazy construction**: The title's Save/Load and Config windows and the base map's Save/Load windows use separate [`LazyWindow` handles](<../Declarative UI/Runtime Contract.md#create-optional-windows-on-first-use>) and construct on first display.
- **Title command window**: The title's `WindowCommand` binds rows in `Parts/Title/CommandWindow` (placed by `Title`) following the [title scene's platform rules](<New Game Title and Scene Flow.md#new-game-title-and-scene-flow>).

### Window transitions

Top-level window transitions interpolate linearly (default `0.2` seconds), while internal panes and tabs switch immediately. Input locks during playback, close callbacks run after `FadeOut` hides the root, and initialisation/disposal hide immediately. Related `FadeOut` transitions may run in parallel.

| UI | Timeline behaviour |
|---|---|
| Default windows and Config | `FadeIn`: centre Scale `0.5` to `1` plus colour; `FadeOut`: colour only. |
| Title command | `FadeIn`: local Y `80` to `0` plus colour. Opening Config or Save/Load leaves it visible. |

Pass `Enums.WindowTransitionProfile.DEFAULT` (`"Default"`) or `.MENU` (`"Menu"`) when opening profile-aware windows such as Save/Load. For Magic Tower's additional menu, dialogue, Game Over and Region Title timelines, see [Magic Tower window transitions](<../../Game Templates/Magic Tower/Windows HUD and Shops.md#magic-tower-window-transitions>).

### Selection, chrome, touch and localisation

- **Selection and scroll**: Focusing a selectable list (on open, pane switch or return to parent) scrolls the active selection into view without moving the mouse cursor. Starting a new open session on Config or other selectable windows resets selectors to `0` (or `nil` if empty) and scrolls to the top; focus switches and in-place refreshes within a session keep the selection.
- **Touch and Web lists**: On mobile and Web, tapping an unselected row selects it without confirming, tapping the selected row confirms it, and dragging scrolls without confirming (applies to title commands, Save/Load slots and all selectable windows; Web also supports mouse selection — see [Web input](<../Global and Core Modules/Core Modules/Engine/Input and Services.md#web-input>)). On the title screen, open Config or Save/Load windows prevent the underlying command window from receiving any part of the same touch gesture.
- **Window return button**: `Parts/Shared/WindowChrome` places a `16 × 16` return button on the top-left border (outside `Content`). `WindowBase` binds it for windows setting `windowOptions.returnButton = true` and implementing `Controller:onReturn()`, playing System `CancelSE` once (other Cancel sources must not duplicate it). Multi-pane windows show it only on the active interactive pane; hidden, inactive or suppressed windows hide it.
- **Gamepad hints and pause mark**: `WindowChrome` also places an `Engine.GamepadHintBar` on the bottom border, displaying up to three `Engine.GamepadHint` entries when a gamepad is connected (`setGamepadHints`, `setGamepadHintEnabled`, `getGamepadHintCount`, `isGamepadConnected`, `setOnGamepadHintTriggered`; see [GamepadHintBar](<../Global and Core Modules/Core Modules/Engine/Interactive and Declarative UI Controls.md#gamepadhintbar>)). `Parts/Shared/WindowPauseMark` defines pause-mark bounds while `WindowBase` drives its animation and visibility.
- **Static vs. dynamic rows**: Static command rows store `localeKey` and dynamic rows store literal `text` (never both), letting language switches refresh controls in place without losing callbacks or cursor state.
- **Live locale refreshes**: Title commands and Save/Load tabs refresh in place on `Enums.EventKey.LocaleChanged` while preserving selection, mode and focus; Config and save-slot controllers manage their own subscriptions.

## Input

Runtime input comes from the C++ input service rather than editor state (embedded Windows play forwards compatible input over the runtime protocol; standalone builds read the native window directly).

- **Hotkeys**: `Source.Configs.HotKey` binds native keys to a `Scene`, a `Filter` and optional `FunctionWhenPressed` / `FunctionWhenReleased` callbacks receiving the scene instance.
- **Keyboard and gamepad actions**: Physical **Enter** and **Space** map to Confirm and **Escape** maps to Cancel (press and release are edge events). Controllers use logical buttons `Engine.JoystickButton.getA()` through `getShare()`, where **A**/**Cross** is Confirm and **B**/**Circle** is Cancel (see [Engine: Input and Services](<../Global and Core Modules/Core Modules/Engine/Input and Services.md>)).
- **Controller directions**: Map movement and menu navigation use the physical controller's left stick and D-pad. See [Default controller directions](<../Global and Core Modules/Core Modules/Engine/Input and Services.md#default-controller-directions>) for the axes, thresholds and diagonal tie-break.
- **Mobile and HarmonyOS gestures**: On Android and HarmonyOS, the system Back button/gesture emits one Cancel/Escape pulse instead of closing or backgrounding the app — separate from HarmonyOS external-keyboard forwarding (which emits SFML scancode edges, resolvable logical-key edges and modifier state) and separate from two-finger touch (a right-click cancellation gesture). Both system Back and two-finger touch reach the focused window's `onReturn()`, though only two-finger touch emits right-mouse input.
- **Window cancellation**: `WindowSelectable` owns default Cancel-key and right-click closing; derived windows pass unhandled input up to it so each edge triggers one `CancelSE` and one close transition.

### Virtual joystick

With [**Enable Virtual Joystick**](<../../Editor User Guide/Run Debug and Package.md#packaging>), the joystick starts hidden. The default map scene shows it on entry and hides it on exit, so the title screen stays clear. While a menu, blocking dialogue or battle overlays the map, the joystick stays visible but cannot move the player.

- **Layout and assets**: Anchored to the lower-left corner of the full window or browser canvas, so its base may sit partly or wholly in the letterbox margin around the game. The base and thumb measure `96` and `36` density-independent units in diameter (CSS pixels on Web, points on iOS, dp on Android and vp on HarmonyOS), inset `16` units from the left and bottom edges; very small windows scale the joystick and its insets together to fit. Projects enabling the joystick must keep `/Game/Assets/System/VirtualJoystickBase.png` (base) and `/Game/Assets/System/VirtualJoystickThumb.png` (thumb).
- **Map movement and priority**: While controlling the map, touch inside the base and drag (or left-drag with a mouse on Web) to walk one cell at a time. The thumb tracks the pointer up to the base rim and holds its direction if dragged further. Movement engages once horizontal or vertical displacement exceeds `10%` of maximum travel; the dominant axis selects up, down, left or right, resolving exact diagonals horizontally. Held keyboard or physical controller directions take priority. Releasing recentres the thumb and lets the current step finish.
- **Gesture ownership and reset**: Taps and long presses starting inside the visible base belong to the joystick even if released over the map, whereas gestures starting elsewhere retain their normal map or UI behaviour when crossing it. The [two-finger Cancel gesture](<../Global and Core Modules/Core Modules/Engine/Input and Services.md#raw-touch-ownership>) continues to work normally. Opening a menu, entering a blocking dialogue or tutorial, transferring maps, cancelling the gesture or losing focus clears the held direction, requiring a fresh press once map control resumes.

**When upgrading an existing project**, update the player and merge the visibility calls from the template’s `Scripts/Source/Scenes/MapSceneBase.lua`. If you override `onEnter` or `onQuit`, call the corresponding base method. For a scene with its own lifecycle, use a helper that checks whether [`VIRTUAL_JOYSTICK_OBJ`](<../Global and Core Modules/Core Modules/Engine/Input and Services.md#virtualjoystick>) is available.

```lua
local function setVirtualJoystickVisible(visible)
    local joystick = VIRTUAL_JOYSTICK_OBJ
    if joystick ~= nil then
        joystick:setVisible(visible)
    end
end
```

Call `setVirtualJoystickVisible(true)` in `onEnter` and `setVirtualJoystickVisible(false)` in `onQuit`.

## Focus and navigation

Define an explicit focus order for keyboard and controller navigation, and ensure disabled or hidden controls never stay focused.

## Configuration controls

- **Config tabs and navigation**: Opens on **Graphics** with row 1 focused. **Q**/**E**, **LB**/**RB**, mouse hover and touch tap switch tabs with `CursorSE`. Each tab keeps its cursor and scroll within an open session and across locale refreshes; reopening resets all tabs. See [Game Settings Reference](<Game Settings Reference.md>) for option meanings.
- **DropBox controls**: Switching tabs collapses an open DropBox silently; Cancel and the return button collapse it first and close Config on the next press. An expanded DropBox overlays rows, scrolls internally when height-limited, captures input until closed and uses preview-then-confirm on mobile/Web touch (see [Interactive and Declarative UI Controls](<../Global and Core Modules/Core Modules/Engine/Interactive and Declarative UI Controls.md>)).
- **Mobile and Web Sliders**: Tapping a Slider sets its value on release. Once dragging passes the drag threshold, horizontal drags belong to the Slider while vertical or tied drags scroll the Config list (when overflowing), keeping gesture ownership locked until release.
- **Save/Load window**: Shares one slot list across Load and Save tabs, preserving cursor, scroll and detail when switching tabs. Reopening defaults to Load on the newest save (or slot `0` if none exists), whereas map hotkey **S** opens in Save mode. Cancel closes the window; title load-only mode hides the tabs and centres the remaining panes.

For low-level UI and input APIs, start with [GlobalFunctions.Container](<../Node Functions/Container.md>). For text localisation keys, see [Game Localisation Workflow](<../../Plug-in Development and Installation/Official Plug-ins/Game Localisation Workflow.md>).
