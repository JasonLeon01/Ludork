# Resources, Audio, Video and Effects

This page covers Default Gameplay's logical resource paths, animation caches, map audio and DSP effects, 2D materials, procedural fog, panoramas, composite-world environments and FFmpeg video playback.

## Resource paths

Stored assets use exact-case `/Game/Assets/...` paths with `/` separators and file extensions. Generic resource managers require this full path, whereas category helpers such as `loadCharacter("actors/Hero.png")` and `playSE("cursor.ogg")` accept category-relative paths and prepend their own prefix.

The runtime reads both loose files and `.ldpak` archives through the same logical paths, including streaming and seeking for music and video. Standard Lua filesystem APIs and LuaSF file constructors do not resolve paths inside archives.

## Animation caches

Animation sources live in `Data/Animations`. `Engine.getAnimationCacheRoot()` resolves and creates `Cache/Animations` under `Engine.getUserDataPath()` for both loose and archived data, following the [application user-data location](<../../Editor User Guide/Project Settings and Asset Layout.md#game-configuration>) in every launch mode.

`SceneInit` reads definitions in file batches and uses `Source.Utils.AnimationCache` to discover the images referenced by frame segments. It builds missing or stale `.anim.json` or `.anim.ldc` caches beneath the same relative path as each definition, after which `Global.Data.LoadAnimations()` loads the prepared caches; a missing required frame image halts initialisation. Caches are disposable and omitted from templates and player packages.

Native builds detect staleness by comparing the cache timestamp against the definition and its frame images. WebGL instead uses `Source.Utils.WebAnimationCache` to match the current [input fingerprint](<../Global and Core Modules/Core Modules/Engine/Animation Data and Graphics.md#module-graphics-functions>) against `Cache/Animations/AnimationInputs.json`: the package supplies precomputed content hashes for bundled inputs, while user-data image overrides are hashed from their actual contents so replacing an image at the same path invalidates the cache even with an unchanged timestamp. A missing cache file or a missing, mismatched or unreadable fingerprint record triggers a rebuild.

[Animation compression](<../Global and Core Modules/Core Modules/Engine/Animation Data and Graphics.md#animationcompressionrequest>) advances incrementally across frames. Native builds write completed caches with `Engine.saveData`; WebGL rechecks inputs before publishing each completed cache atomically and updates `AnimationInputs.json` atomically only after the batch completes, preventing an interrupted rebuild from marking an incomplete cache as current. `.anim.ldc` stores binary animation data directly without intermediate JSON; delete legacy compressed-JSON caches so startup regenerates them from source.

## Audio

Music, sound effects and voices each have separate enable switches and volumes in the [game configuration](<../../Editor User Guide/Project Settings and Asset Layout.md#game-configuration>). Play gameplay audio through the [GlobalFunctions Manager helpers](<../Global and Core Modules/Core Modules/GlobalFunctions.md#manager>).

At startup, `AudioManager.requestSound` preloads each sound referenced by an `Audio.json` setting with `type = "file"`, `base = "Sounds"` and a non-empty path. Magic Tower supplies the shop, door, stair, pickup and equipment cues.

### Map BGM and BGS (`Global.Audio.MapAudio`)

`Global.Audio.MapAudio` manages map BGM/BGS playback and filters using `Global.Audio.MapAudioState` for source reuse and fades. Custom scenes construct an instance with `MapAudio.new()`, trigger tracks via `playMapAudio(mapData, transitionSeconds?)`, advance fades in `onTick(deltaTime)` and halt playback with `stopMapAudio()`.

User music enable and volume settings apply immediately during fades, and updating a track's filter volume preserves fade progress. Requesting the already-playing file reuses its source, reapplies the filter and cancels any active fade. See [Script operations and lifetime](<../Source Classes/SceneMap.md#script-operations-and-lifetime>) for scene-stack returns.

### Lua DSP audio effects

`Source.Utils.AudioEffects` defines the case-sensitive DSP presets used by the gameplay Manager and Blueprint audio nodes:

| Preset | Default parameters |
|---|---|
| `Echo` | `0.3` s delay, `0.5` decay |
| `Distortion` | `2.0` drive, `0.7` threshold |
| `Underwater` | `0.7` depth, `0.3` bubble |
| `BehindWall` | `900` Hz cutoff, `0.35` transmission |

- **Selecting a preset**: `GlobalFunctions.Audio.SetEffect(audioType, effect)` resolves `effect` via `AudioEffects.Get` and stores the attacher independently for `Sound`, `Voice` or `Music` (both parameters appear as drop-downs in metadata). Selecting an effect does not instantiate a processor or alter playing sources; each subsequent source invokes the attacher in an isolated audio Lua state with a fresh processor. Pass the literal string `"nil"` to clear future playback; any other unknown name raises an error immediately.
- **Registry ownership**: `Source.Utils.AudioEffects` is the sole preset registry — adding or renaming presets also requires updating `SetEffect`'s metadata drop-down. The project attacher passes `"Source.Utils.AudioEffects"`, `"Get"` and the preset name to [`AudioEffectControl.attachLuaProcessor`](<../Global and Core Modules/Core Modules/GlobalCore/Resource Managers.md#audiomanager>); replacing the registry module requires updating that call. Effect selection is separate from `SoundFilter` and `MusicFilter`.
- **Sample rate, hot reload and tail draining**: Non-empty presets capture the active playback device's sample rate on source creation (active sources keep their coefficients across device rerouting; start a new Manager playback to adopt the new rate or pick up [hot-reloaded](<../Lua Runtime and Modules.md#lua-hot-reload>) audio code). Presets do not chain or mix. `Echo` drains its buffered tail after natural end of stream, whereas an explicit Manager stop, dialogue skip or shutdown discards the tail. Direct `sf.SoundSource:setEffectProcessor` calls bypass Manager isolation, EOS handling and cancellation.
- **Dialogue voice lifetime**: `GlobalFunctions.Dialogue.ShowVoiceMessageByTag` and `ShowVoiceMessage` display the message immediately while preloading the voice audio, starting playback once decoding finishes if the dialogue is still active (replacing a dialogue cancels the previous one). Completing or cancelling the dialogue discards pending playback or stops its active voice; on completion this occurs before `FinishedDialogue` resumes downstream nodes so a subsequent `SetEffect` applies to the next voice. Leaving or destroying the map scene also stops the active global Voice, whereas ordinary message nodes leave unrelated Voice playback untouched.

## Shaders, fog and transitions

### 2D materials and shaders

Actors and tile layers render through Ludork's 2D material system. `SceneInit` generates material shaders and runtime metadata in the user data directory before gameplay, followed by a separate [platform shader cache](<../../Native C++ Development/Build and Module Layout.md#mrb-rendering>) preparation stage; see [Runtime generation](<../../Editor User Guide/Materials.md#runtime-generation>) for cache validation and ownership.

- **Material combinations**: Startup prepares all individual materials and scans saved maps for tile/layer combinations. If runtime scripts construct maps or swap layer materials into new combinations, register them in [Game → Material Combinations](<../../Editor User Guide/Materials.md#material-combinations>) before preparation. Actor and UI material switches and parameter edits need no extra entry.
- **Sharing and evaluation**: Material resources and compiled programs are shared while per-instance parameters stay independent. Character effects are standard `Data/Materials` graphs (for example, hue shifts use a HueShift node and parameter). Alpha, light blocking and vertex displacement evaluate from the same graph, so a dissolved silhouette updates its shadow mask automatically. Emission composites within each surface without illuminating neighbours or bypassing foreground occlusion.
- **Built-in pipelines and platform support**: Built-in weather and fog use cross-platform shader pipelines whose load and compile errors propagate. Once a streamed viewport is ready, the world map renders directly into the Camera without an extra offscreen prewarm pass, including the first frame on world entry or transfer. HarmonyOS compiles programs on first normal draw once render state and uniforms are bound. Shader availability depends on the target runtime GPU — a working editor preview does not guarantee target hardware support.
- **Particles**: Attach GPU [Common Particle](<../../Editor User Guide/Common Particles.md>) emitters to Actor Components and UI; Default Gameplay's code-driven particles work alongside them.

### Enemy defeat shatter effect

Default Gameplay's project-wide defeat shatter effect is toggled by `Enemy.DefeatShatterEffectEnabled` in [Shared Gameplay configuration](<Runtime Data Configuration and Saves.md#shared-gameplay-configuration>) rather than per Enemy Blueprint. Its shader snapshots the enemy and scatters world-space logical-pixel fragments radially outwards over ~`0.65` seconds. Because the enemy is already recorded and destroyed, the effect is visual only and never blocks movement, collision or light. When disabled or when `sf.Shader.isAvailable()` is `false`, defeated enemies disappear immediately.

### Procedural fog and panoramas

- **GPU fog**: Generated procedurally from world coordinates, absolute time and a deterministic seed using four noise layers (no fog texture). Density controls coverage, colour alpha scales patch opacity without adding a flat veil, and smaller scales create finer patches (including for black fog). Map data stores `enabled`, `colour`, `density`, `scale`, `velocity`, `turbulence` and `seed` (see [FogController](<../Global and Core Modules/Core Modules/GlobalCore/Map and Fog.md#fogcontroller>)). Fog composites after materials and lighting, before foreground weather and particles, responds to scene light, and resets per map session.
- **Map panorama**: Optional canonical `/Game/Assets/...` string on `panorama` (missing, `nil` or blank disables it). The texture Cover-scales to `GameMap.MapViewRect` preserving aspect ratio and crops overflow by the Camera origin as a fraction of `(mapPixels - viewPixels)` per axis (`0.5` when an axis cannot scroll). Transparent tiles and canvas margins show the panorama tinted by ambient light only, while point lights apply to opaque tiles. A missing panorama texture fails loading.

### Composite-world environment

- **Fog and panorama**: A world manifest may set global fog (covering the whole world, including holes) and a global panorama (scrolling across total world bounds). Child fog clips to its placement, samples the same world coordinates and time, composites after global fog in stable placement order (blending continuously across matching neighbours), and disappears on child eviction until reload. A child's `panorama` applies only when loaded as a standalone map.
- **Audio and ambient light**: World manifests cannot define BGM, BGS, audio filters or ambient light — these follow the child map under the player, with `0.5`-second fades for audio and subsequent ambient-light transitions. Holes have no map audio and use white ambient light while keeping world fog and panorama active.
- **World lighting**: Lights operate in world coordinates, so Actor `LightComponent` lights illuminate and cast shadows across child boundaries. Tile light masks clip to their placements, and holes contribute neither surfaces nor blockers. See [PreviewHost: Map and World Previews](<../../PreviewHost/Map and World Previews.md>) for editor preview controls.

## Video

Video playback requires an FFmpeg-enabled project or template. Store videos under `Assets/Videos` and reference them as `/Game/Assets/Videos/...` (loose files and `Assets.ldpak` entries share the same seekable playback contract). On native hosts, video frames and AAC audio stream on background worker threads while presentation stays on the game thread; setting `mute` to `true` skips audio decoding and paces playback from the video clock. Video frames and subtitles track consumed audio samples, pausing together if the audio buffer runs dry and resuming once samples return; if audio ends first, the video clock continues through the final frame's presentation interval. Focus loss pauses playback on Android, iOS, HarmonyOS and WebGL. See [FFmpeg option](<../../Getting Started/Project Templates.md#ffmpeg-option>) for build and packaging details.

- **Android**: Supports MOV, H.264/AAC, `swscale` and `swresample`; excludes network streams, JNI, MediaCodec and hardware acceleration.
- **WebGL**: Uses the same FFmpeg software decoder, resource paths, mute, skip and subtitles without relying on browser HTML codecs. Audio obeys [browser startup policy](<../../Editor User Guide/Run Debug and Package.md#webgl>), and audio/video decoding runs incrementally on the main thread (so smooth resolution depends on the device).

The previous frame remains on screen until the first video frame is ready; once playing, the window redraws only when the video frame, subtitles, focus or window layout change. The window continues handling close, focus and skip input without dispatching gameplay action mappings or latent/asynchronous callbacks. When `skipable` is `true`, players can skip with Enter, Space, gamepad A, a left mouse click or a screen tap. Once playback returns, action mappings resume and the next normal input update resumes ready Blueprint latent nodes and polls asynchronous operations; the specific key or button used to skip stays consumed until released, while other controls respond immediately. Time spent playing the video is excluded from scene frame deltas, timers and fixed updates.

Play videos with `GlobalFunctions.Video.PlayVideo(videoFileName, mute?, skipable?, subtitleFileName?)`, where the optional fourth argument is a project-relative `Data/Subtitles/...json` path (omitted or `""` plays without subtitles):

```lua
local Video = require("GlobalFunctions.Video")
Video.PlayVideo("/Game/Assets/Videos/intro.mp4", false, true, "Data/Subtitles/intro.json")
```

[Subtitle files](<../../Editor User Guide/Video Subtitles.md>) define `type: "subtitle"` and a `sections` array with start/end times (seconds) plus either a shared string array or a language-keyed dictionary. Dictionary entries select the active game language, falling back to `en_GB` only if the key is absent (an explicit empty array suppresses subtitles). Subtitles track the video clock and render centred at the bottom of the viewport in white with a black outline using the default font.
