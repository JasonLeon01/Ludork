# GlobalCore: Scenes and System

This page documents the `SceneBase` lifecycle and timer API together with the static runtime services under `GlobalCore`: `System`, `Display`, `Graphics`, `ScreenEffects`, `Transition`, `SceneManager` and `RuntimeDiagnostics`. `SceneBase` method tables omit the implicit `self` receiver exposed as the first Blueprint target pin; all runtime services below `SceneBase` are static types whose methods take no receiver.

## SceneBase

Base class for gameplay scenes, managing per-frame callbacks, UI managers, animations and timers.

- **Threading model:** On every native platform, the game thread runs each scene frame synchronously in order: `onInput` (when the scene accepts input), `onTick`, any due `onFixedTick` steps, UI updates, scene drawing and presentation, followed by `onLateTick` after presentation returns. WebGL runs the same sequence on the browser main thread.
- **Window close:** Closing the window during runtime or input processing (including from an input or UI callback) ends the current frame before further UI updates, emitter simulation or rendering, stops scene logic and runs `onQuit` through the normal scene exit lifecycle.
- **Mobile suspension:** Android, iOS and HarmonyOS suspend when the window loses focus, pausing scene and UI updates, rendering, runtime callbacks and scene timers while system event processing continues. Resuming in the same process preserves the scene and Lua state and resets the frame and fixed-update clocks so the first resumed frame has zero elapsed gameplay time. Closing follows the normal exit lifecycle.
- **WebGL focus:** Scenes, rendering and timers continue whenever the browser schedules the page, even when the canvas lacks focus or the page is hidden. Losing focus clears held input, and `onInput` is skipped while the canvas is unfocused. Browsers may throttle or freeze background tabs; because focus changes do not reset the clock, a long interval can cause timers to expire together and fixed updates to catch up across subsequent frames.

### Scene timers

`scene:addTimer(interval, task, params, blocking)` returns an `Engine.AsyncOperation`. On expiry, it runs `task` before completing with `true` and resuming the Blueprint `TimeUp` branch.

If the callback raises a Lua runtime error, the engine logs the Lua stack trace, cancels the operation and releases its input block; waiters follow the [operation cancellation rules](<../Engine/Events and Module Root.md#asyncoperation>), and other timers due in the same update continue.

The Lua-only `scene:cancelTimers()` cancels unfinished timers and clears their input blocks. Calling it from a timer callback also cancels the current operation and skips remaining callbacks. Scene exit or destruction cancels timers automatically.

### Functions and events

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `getUIManager` | — | `GlobalCore.UIManager` | Pure. |
| `addTimer` | `interval: float = nil`, `task: function = nil`, `params: any[] = {}`, `blocking: bool = false` | `Engine.AsyncOperation` | Latent. Branch: `TimeUp` (`true`). |
| `isInputBlocked` | — | `blocked: bool` | Pure. |
| `addAnim` | `anim: GlobalCore.Animation` | — | Exec (`default`). |
| `getAnims` | — | `anims: GlobalCore.Animation[]` | Pure. |
| `removeAnim` | `anim: GlobalCore.Animation` | — | Exec (`default`). |
| `clearAnims` | — | — | Exec (`default`). |
| `addCommonTip` | `text: string` | — | Exec (`default`). |
| `onEnter` | — | — | — |
| `onQuit` | — | — | — |
| `onCreate` | — | — | — |
| `onInput` | — | — | — |
| `onTick` | `deltaTime: float` | — | — |
| `onLateTick` | `deltaTime: float` | — | — |
| `onFixedTick` | `fixedDelta: float` | — | — |
| `onDestroy` | — | — | — |

All runtime services below are static types under `GlobalCore`. The [game configuration](<../../../Default Gameplay/Runtime Data Configuration and Saves.md#configuration>) uses the same keys and defaults on every platform; each service owns its values and apply/save behaviour.

## System

`GlobalCore.System` owns configuration startup, the main loop, runtime lifecycle and language settings. `System.run()` enters the loop from Lua and is excluded from Blueprint metadata.

`System`, `Display`, `Graphics` and `AudioManager` settings share one configuration file. Setters update the active runtime value immediately and queue a save, while `save*` methods update only the in-memory configuration for the next launch. After 250 ms without further changes, the runtime writes the latest settings together and atomically replaces the INI or macOS plist file (including IndexedDB synchronisation on WebGL). Normal shutdown and configuration reinitialisation flush pending changes; an abrupt exit can lose unwritten updates. Write failures log the file path and retry on the next change or final flush (reinitialisation propagates a flush failure).

### Functions and events

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `init` | `data: ludork::standard::ConfigParser`, `dataFilePath: string` | — | Static. |
| `getLanguage` | — | `string` | Static. |
| `setLanguage` | `value: string` | — | Static. |
| `saveLanguage` | `value: string` | — | Static. |
| `isDebugMode` | — | `bool` | Static. Pure. |
| `exit` | — | — | Static. |

## Display

`GlobalCore.Display` owns the window, logical size, display scale, input method and presentation settings. `Display.initializeDisplay(title, gameSize, iconPath, cursorPath)` prepares the display from Lua and is excluded from Blueprint metadata.

### Display scale semantics

- **Configured vs effective scale:** `getConfiguredScale()` returns the configured preference (including `0` for Fullscreen, the default). `getScale()` returns the positive effective scale used by rendering and input after Maximum Render Scale is applied. Non-finite or negative values normalise to `1`.
- **Apply and save methods:** `setScale` applies and saves the value; `applyScale` only applies it; `saveScale` only saves it.
- **Desktop windows:** On desktop, `0` selects borderless fullscreen without changing display mode, while positive values set a fixed standalone window size (border drag resizing is disabled) with aspect-ratio-preserving centred black bars when needed.
- **macOS backing scale:** Configured window scale is measured in Cocoa client points, whereas the effective render scale returned by `getScale()` and `Engine.GetScale()` derives from actual drawable pixels (including Retina backing scale) capped by Maximum Render Scale. Backing-scale changes rebuild render targets and refresh text without resizing the logical window.
- **Configurability (`isDisplayScaleConfigurable()`):** Returns `true` for standalone desktop windows (including HarmonyOS 2-in-1) and HarmonyOS tablets in free-window mode, and `false` for embedded hosts, ordinary mobile devices and WebGL.
- **WebGL:** Page CSS and browser device-pixel ratio (DPR) control the canvas size; configured scale (including `0`) never resizes the canvas or requests fullscreen, while Maximum Render Scale caps internal render resolution.
- **HarmonyOS 2-in-1 and free-window tablets:** HarmonyOS 2-in-1 follows the desktop protocol (default `0`). On HarmonyOS phones and tablets, the ArkTS host listens to `freeWindowModeChange` and reapplies configured scale when free-window mode turns on or returns to the foreground: positive values request a `round(gameSize * scale)` pixel client area (adding decorations for outer Stage size), `0` requests maximised or fullscreen, drag resizing stays disabled, and rendering letterboxes with centred black bars if system limits apply.
- **Maximum windowed scale (`getMaximumWindowedScale(gameSize)`):** Returns the largest scale fitting the available window dimensions — the current window's decorated work area (or primary display when no window exists) on desktop and HarmonyOS 2-in-1, or a host-supplied maximum on configurable mobile hosts (refreshed when HarmonyOS free-window mode is enabled or resumed). Returns `nil` for embedded hosts, non-configurable mobile hosts, zero logical dimensions or unknown available sizes.

### Anti-aliasing semantics

The requested multisample anti-aliasing (MSAA) level defaults to `8`; invalid values fall back to the SFML default. `setAntiAliasingLevel` saves the value without recreating the current context, and native platforms negotiate a supported level at the next display initialisation.

The main WebGL canvas disables MSAA, depth and stencil buffers; offscreen render targets keep their own settings.

### Frame rate semantics

`getFrameRate()` returns the configured target (default `60`). `setFrameRate` applies and saves the value; `saveFrameRate` only saves it. Unlimited (`0`) removes the software cap, though Vertical Sync can still limit presentation.

With Vertical Sync enabled on visible pages, WebGL paces frames with `requestAnimationFrame` on both desktop and touch devices, aiming for the configured target up to the browser's refresh rate. At 144 Hz, a 60 FPS target typically spaces frames two or three refresh intervals apart. If a slow frame spans multiple scheduled intervals, the game resumes from the current refresh without presenting extra catch-up frames. Browsers may throttle hidden pages. With Vertical Sync disabled, WebGL applies a software cap for positive targets.

On native mobile displays, Vertical Sync alone paces presentation when enabled with a target of `60` or higher.

Each complete scene frame calls `onTick` once, so a slow frame also delays the next `onTick`. Fixed updates (`onFixedTick`) consume accumulated game time at up to `5` steps per frame, using a step of `1/framerate` second for a positive target or `1/60` second in Unlimited mode.

### iOS graphics context

iOS startup selects Metal; see [MRB rendering](<../../../../Native C++ Development/Build and Module Layout.md#mrb-rendering>).

### Functions and events

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `getScale` | — | `float` | Static. |
| `getConfiguredScale` | — | `float` | Static. |
| `getMaximumWindowedScale` | `gameSize: sf.Vector2u` | `float \| nil` | Static. Pure. |
| `setScale` | `value: float` | — | Static. |
| `applyScale` | `value: float` | — | Static. |
| `saveScale` | `value: float` | — | Static. |
| `isDisplayScaleConfigurable` | — | `bool` | Static. Pure. |
| `getFrameRate` | — | `int` | Static. |
| `setFrameRate` | `value: int` | — | Static. |
| `saveFrameRate` | `value: int` | — | Static. |
| `getAntiAliasingLevel` | — | `int` | Static. |
| `setAntiAliasingLevel` | `value: int` | — | Static. |
| `saveAntiAliasingLevel` | `value: int` | — | Static. |
| `getVerticalSync` | — | `bool` | Static. |
| `setVerticalSync` | `value: bool` | — | Static. |
| `saveVerticalSync` | `value: bool` | — | Static. |
| `getGameSize` | — | `sf.Vector2u` | Static. Pure. |
| `setInputMethodDisabled` | `disabled: bool` | — | Static. |

## Graphics

`GlobalCore.Graphics` owns the render canvas, views, drawing, ordered full-screen shader chain and frame submission.

> **Important:** Graphics canvas textures use premultiplied alpha. Custom full-screen shaders must output premultiplied or opaque colours.

### Maximum render scale semantics

`getMaximumRenderScale()` returns the cap on the effective physical-pixel render scale: `0` is unlimited, the default is `2`, and invalid values fall back to `2`. `setMaximumRenderScale` applies between frames without resizing the window and saves; `saveMaximumRenderScale` only saves.

For example, for a `640×480` game at configured scale `1.5` on a Retina 2× display, the window is `960×720` Cocoa points: an unlimited cap renders at `1920×1440` (effective scale `3`), whereas a cap of `2` renders at `1280×960` in the same window.

### Lighting render scale semantics

`getLightingRenderScale()` returns `0.5`, `0.75` or `1` (default `1`, also used for invalid values). `setLightingRenderScale` applies and saves, resizing direct-light, transmission and static light cache targets on the next map frame; `saveLightingRenderScale` only saves. The occupancy grid stays at cell resolution.

### Functions and events

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `getMaximumRenderScale` | — | `float` | Static. |
| `setMaximumRenderScale` | `value: float` | — | Static. |
| `saveMaximumRenderScale` | `value: float` | — | Static. |
| `getLightingRenderScale` | — | `float` | Static. |
| `setLightingRenderScale` | `value: float` | — | Static. |
| `saveLightingRenderScale` | `value: float` | — | Static. |
| `setWindowMapView` | `rect: sf.IntRect` | — | Static. |
| `setWindowDefaultView` | — | — | Static. |
| `getCanvas` | — | `sf.RenderTexture` | Static. Pure. |
| `draw` | `drawable: sf.Drawable`, `shader: sf.Shader = nil` | — | Static. |
| `addGraphicsShader` | `shader: sf.Shader`, `uniforms: any = nil` | — | Static. |
| `removeGraphicsShader` | `shader: sf.Shader` | — | Static. |
| `removeAllGraphicsShaders` | — | — | Static. |
| `removeGraphicsShaderAt` | `index: int` | — | Static. |

## ScreenEffects

`GlobalCore.ScreenEffects` owns screen flash, screen shake and screen tone effects along with their active and completion queries.

### Functions and events

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `flashScreen` | `color: sf.Color = nil`, `duration: float = 0.5` | — | Static. |
| `stopFlash` | — | — | Static. |
| `isFlashing` | — | `bool` | Static. Pure. |
| `changeScreenTone` | `red: float = 0`, `green: float = 0`, `blue: float = 0`, `gray: float = 0`, `duration: float = 0` | — | Static. |
| `clearScreenTone` | `duration: float = 0` | — | Static. |
| `stopScreenTone` | — | — | Static. |
| `isScreenToneActive` | — | `bool` | Static. Pure. |
| `startShake` | `power: float = 4`, `speed: float = 10`, `duration: float = 0.5` | — | Static. |
| `stopShake` | — | — | Static. |
| `isShaking` | — | `bool` | Static. Pure. |
| `isScreenToneTransitionComplete` | — | `bool` | Static. Pure. |

## Transition

`GlobalCore.Transition` owns transition requests and frozen backgrounds. `requestTransition` accepts an empty optional value or a complete `/Game/Assets/Transitions/...` logical path without adding a prefix. For a named mask, reading and decoding start as soon as the request is submitted; the outgoing frame stays visible until the mask is ready, and the transition duration starts with its first composed frame.

- **Completion timing:** `setTransition`, `freezeTransitionBackground` and `requestTransition` return an `Engine.AsyncOperation` completing with `true`. Freeze requests complete once the outgoing frame is captured; transitions complete after the final frame is submitted. For Blueprint `Frozen` / `Finished` branches, use the [Transition nodes](<../../../Node Functions/Transition.md>).
- **Cancellation:** Starting a new request of the same kind cancels any previous unfinished operation. `cancelTransitionBackgroundFreeze()` cancels a pending freeze and releases an explicit freeze, while a transition still waiting for its mask retains its captured outgoing frame. Calling `cancelPendingTransition()` cancels that unapplied request without stopping an already-running transition, which resumes from its previous progress. Native `onCancelled` callbacks see the updated state and can submit a replacement; each call returns its own operation, even if a callback has already replaced it. Reset and shutdown cancel outstanding transitions and freezes, and any replacement submitted by a cancellation callback during shutdown receives a cancelled operation.

### Functions and events

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `setTransition` | `transitionResource: sf.Texture = nil`, `transitionTime: float = 1` | `Engine.AsyncOperation` | Static. |
| `freezeTransitionBackground` | — | `Engine.AsyncOperation` | Static. |
| `isTransitionBackgroundFrozen` | — | `bool` | Static. Pure. |
| `isTransitionBackgroundFreezePending` | — | `bool` | Static. Pure. |
| `cancelTransitionBackgroundFreeze` | — | — | Static. |
| `requestTransition` | `transitionName: string = nil`, `transitionTime: float = 1` | `Engine.AsyncOperation` | Static. |
| `cancelPendingTransition` | — | — | Static. |
| `isTransitionPending` | — | `bool` | Static. Pure. |
| `isInTransition` | — | `bool` | Static. Pure. |

## SceneManager

`GlobalCore.SceneManager` owns the current scene, scene stack and queued scene transitions, deferring destruction of outgoing scenes. Request application exit through `System.exit()`.

### Functions and events

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `getScene` | — | `SceneRuntime` | Static. Pure. |
| `requireScene` | — | `SceneRuntime` | Static. Pure. |
| `getSceneList` | — | `SceneRuntime[]` | Static. Pure. |
| `setScene` | `scene: SceneRuntime` | — | Static. |
| `pushScene` | `scene: SceneRuntime` | — | Static. |
| `popScene` | — | — | Static. |

## RuntimeDiagnostics

The static methods of `GlobalCore.RuntimeDiagnostics` are available in Lua in every build, even when the runtime has no performance sampler. They have no Blueprint nodes (`metadata = false`).

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `isPerformanceProfilerEnabled` | — | `bool` | Returns `true` during sampling and `false` when sampling is stopped or unavailable. |
| `recordWorldStreamingPerformance` | `queueDepth: int`, `reading: int`, `prepared: int`, `active: int`, `dormant: int`, `cacheBytes: int`, `publishMilliseconds: float`, `visibleTileChunks: int`, `activeActors: int` | — | Records a [world-streaming snapshot](<../../../../Editor User Guide/Start Page Workspace and Shortcuts.md#world-streaming-samples>) for the current logic tick. Does nothing when sampling is off. |

Each native `mainFrames` entry also records `textureUpload` and `textureStreaming`. The former measures the time spent activating the graphics context and uploading source textures and autotile pages in that frame, in milliseconds. The latter contains the following fields.

| Field | Description |
|---|---|
| `cacheHits`, `mergedRequests` | Session totals for requests served from ready textures and requests joined to in-flight work. |
| `decodedCount`, `uploadedCount`, `failedCount` | Session totals for source image decodes, source texture uploads and resource preparation failures. Shared work counts once per load rather than per subscriber; started work can still increment these after cancellation. |
| `cancelledCount` | Pending subscriptions cancelled before the resource reaches Ready, including during autotile atlas preparation. Releasing a handle after Ready does not increment this count. |
| `decodeMilliseconds`, `uploadMilliseconds`, `uploadedBytes` | Cumulative time spent reading images, decoding them and assembling autotile pages on the CPU (ms), time spent uploading sources and pages (ms), and estimated uploaded bytes for source textures alone. |
| `pendingRequests`, `decodingRequests`, `readyRequests` | Current counts of requests queued for CPU work, performing that work, or awaiting upload of the source texture or an autotile page. |
| `readyBytes`, `peakReadyBytes` | Current and peak bytes of decoded source images and assembled pages awaiting upload. These counters exclude decoder scratch memory and GPU allocations. |

For how the decoded backlog and per-frame upload budgets govern resource readiness, see [TextureManager scheduling limits](<Resource Managers.md#textureloadrequest>).

For related services: weather and panorama live in `WeatherController` and `PanoramaController`, per-map fog lives on each `GameMap` (`getFogSettings()` / `setFogSettings(settings)` — see [Map and Fog](<Map and Fog.md>)), and audio switches and volumes belong to [AudioManager](<Resource Managers.md#audiomanager>).
