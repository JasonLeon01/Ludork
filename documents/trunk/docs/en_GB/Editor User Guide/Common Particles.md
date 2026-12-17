# Common Particles

Author GPU particle effects as ordered tracks under `Data/Particles`. Attach them to map Actors via `EmitterComponent`, embed them in UI screens via `Engine.EmitterView` or play one cycle at a fixed world position with [`GameMapBase:playParticleOnce`](<../Lua and Blueprint Scripting/Global and Core Modules/Core Modules/GlobalCore/Map and Fog.md#gamemapbase>).

## Authoring

Create a particle asset via **Game → New Common Particle** or File Explorer, and browse all assets under `Data/Particles` in **Database → Common Particle Overview** (`F6`). Right-click the track list to add a track, or right-click a specific track to select it and enable **Duplicate Track** and **Remove Track** (both are disabled on empty space).

Within one `Emitter`, tracks draw sprites and ribbons in ascending `sortOrder`. Ties retain list order. This setting cannot move a track between other Actors or emitters. `beforeActor` places their colours before or after the owner without reordering Actors or layers. [Screen distortion](#screen-distortion) applies to the whole map view.

![Common particle editor showing a resident-loop effect](../../../images/editor/common-particle-editor.webp)

*Track list on the left, preview and lifetime curve in the centre, and track properties on the right.*

Every non-empty `texture` or `distortion.texture` must use a canonical `/Game/Assets/...` path with a case-insensitive `.png`, `.jpg`, `.jpeg`, `.bmp` or `.gif` extension. Use **Texture Rect** to crop the visible texture. The **Texture** thumbnail shows the entire image; click it to open the original. As you edit X, Y, width and height, a second thumbnail shows the crop before the sprite sheet is divided into frames. Setting both dimensions to zero uses the full image and hides the second thumbnail. An exclamation mark indicates an invalid crop or a missing image.

Choose **Add Time Tag** to mark the current preview time. Click a tag above the progress bar to pause and seek to it. Dragging snaps to steps of `1 / simulationRate` seconds. Double-click a tag or select it and press `F2` to rename it. Right-click a tag to rename or delete it, or press `Delete` on the selected tag.

See [Particle previews](<../PreviewHost/UI Actor Particle and Subtitle Previews.md#particle-previews>) for playback, track isolation and scrubbing. Edits follow the shared [save and Undo rules](<Start Page Workspace and Shortcuts.md#editing-and-saving>).

## Resource identity and schema

Store definitions at `Data/Particles/<key>.json` and reference them by exact-case extensionless key using `/` separators (for example `Combat/Hit`). Texture paths use canonical `/Game/Assets/...` logical paths. Definitions have no version field.

In JSON, `colourMin` and `colourMax` use RGBA components in `0–255`. Gradient stops use multipliers in `0–1`. See the [Emitter configuration API](<../Lua and Blueprint Scripting/Global and Core Modules/Core Modules/Engine/Time Rendering and Particles.md#emittertrack>) for matching runtime types.

```json
{
  "type": "particle",
  "simulationRate": 60,
  "seed": 1,
  "timeTags": [{ "tag": "peak", "time": 0.2 }],
  "tracks": [
    {
      "name": "Glow",
      "mode": "resident",
      "capacity": 64,
      "count": 32,
      "loop": true,
      "shape": "disk",
      "radius": 24,
      "lifetime": [0.8, 1.6],
      "speed": [4, 12],
      "texture": "/Game/Assets/Particles/Glow.png",
      "blend": "add",
      "curves": {
        "alpha": {
          "keys": [
            { "time": 0, "value": 0 },
            { "time": 0.2, "value": 1 },
            { "time": 1, "value": 0 }
          ]
        }
      }
    }
  ]
}
```

The optional top-level `timeTags` array defaults to `[]`. Each `tag` needs a non-blank name. Its `time` is a finite, non-negative number of seconds from the start of the whole effect, independent of individual track delays. Names may repeat. Tags are ordered by time, keeping their original order for ties. Scripts decide how to use the tags.

This example requires `/Game/Assets/Particles/Glow.png` in the project (a sprite without a texture is transparent). Top-level `simulationRate` is an integer in `1–240` (default `60`); `seed` is an integer in `0–16,777,215` (default `1`); `tracks` is an ordered array with unique `name` values. Fixed seeds produce repeatable results on the same runtime and GPU, though floating-point GPU simulation is not guaranteed deterministic across devices.

| Track fields | Defaults and rules |
|---|---|
| `name`, `enabled` | `"Track"`, `true`. Track names identify targets for manual emission. |
| `mode` | `"emission"` or `"resident"` (see [Emission, space and ownership](#emission-space-and-ownership)). |
| `duration`, `delay`, `loop`, `prewarm` | `2`, `0`, `true`, `false` (seconds; `duration > 0`, `delay ≥ 0`). |
| `capacity`, `count` | `1024`, `min(32, capacity)`. Capacity is `1–1,000,000`; resident `count` is `0–capacity`. |
| `rate`, `distanceRate`, `bursts` | `30`, `0`, `[]`. Particles per second, per logical pixel of host travel, and scheduled bursts. |
| `shape`, `extent`, `radius`, `innerRadius` | `"point"`, `[32, 32]`, `16`, `8`. Shapes: `point`, `line` (`extent.x`), `rectangle` (`extent`), `disk`, `ring` (`0 ≤ innerRadius ≤ radius`). |
| `direction`, `spread` | `-90`, `30` degrees (`direction ± spread`; positive Y points down). |
| `lifetime`, `speed` | `[1, 2]` s (`> 0`), `[20, 40]` logical px/s (`[min, max]`). |
| `sizeMin`, `sizeMax` | `[8, 8]`, `[16, 16]` logical px (non-negative per axis). |
| `rotation`, `angularVelocity` | `[0, 360]` degrees, `[0, 0]` degrees/s. |
| `colourMin`, `colourMax` | `[255, 255, 255, 255]` each (RGBA `0–255`). |
| `gravity`, `radialAcceleration`, `tangentialAcceleration`, `damping` | `[0, 0]`, `0`, `0`, `0` (logical px/s²; non-negative `damping` applies exponential velocity decay). |
| `texture`, `textureRect` | `""`, `[0, 0, 0, 0]` (`[x, y, width, height]`; `0` width and height select the full image, otherwise positive and in bounds). |
| `columns`, `rows`, `frameCount`, `frameRate` | `1`, `1`, `1`, `0`. Grid `1–4096`, count `1–(columns × rows)`, non-negative frames/s. |
| `randomStartFrame`, `frameLoop` | `false`, `true`. Frames run left to right, then top to bottom. Without looping, playback stops at the last frame. |
| `frameMode`, `frameBlend` | `"rate"`, `false`. Use `"lifetime"` to fit the sequence to each particle’s life. Enable blending to interpolate between frames. |
| `alignment` | `"free"` uses `rotation` and `angularVelocity`. `"velocityX"` or `"velocityY"` aligns the sprite’s X or Y axis to motion. |
| `stretchFactor`, `maxStretch` | `0`, `0`. Both must be non-negative. The factor is in seconds and the limit is in logical pixels. |
| `space`, `scaleMode`, `sortOrder` | `"local"`, `"hierarchy"`, `0`. The signed integer order affects drawing within this emitter only. |
| `blend` | `"alpha"` by default. Also accepts `"add"`, `"premultiplied"`, `"multiply"` and `"screen"`. |
| `forceFields` | `[]`. Up to eight fields per track, including up to two noise fields. |
| `offset`, `rotationOffset`, `scale` | `[0, 0]`, `0` degrees, `[1, 1]` (track transform relative to host). |
| `colourMode`, `curves` | `"channels"`, `{}`. Lifetime curves and gradients use each particle’s normalised age. |
| `colourParameter`, `sizeParameter`, `emissionParameter` | Optional [parameter names](#named-parameters), each defaulting to `""`. |
| `distortion` | Optional [screen distortion](#screen-distortion), disabled by default. |
| `subEmitter` | Omit for independent playback. A [child track](#child-tracks) responds to events from a source track. |
| `ribbon` | Omit for sprites. Choose [an arc or a trail](#ribbons-and-trails) to draw a continuous strip. |

- **Bursts:** Each entry is `{ "time": 0, "count": 16, "cycles": 1, "interval": 0 }` with `time` in `[0, duration)`, `count` in `0–1,000,000`, `cycles` in `1–10,000`, and `interval ≥ 0` seconds (strictly positive when `cycles > 1`). All numbers must be finite and `[min, max]` pairs ordered.

### Sprite motion and blending

Choose `velocityY` for a vertical spark or raindrop and `velocityX` for a horizontal sprite. Both follow the actual motion, including sway and changes of speed. They ignore the initial rotation and angular velocity, but `curves.rotation` still adds an offset in degrees. A stationary particle keeps the last direction, starting with its emission direction. Local particles follow the current host transform. World particles keep their birth transform even when the host turns.

After the size curves apply, alignment adds `speed × stretchFactor` along the selected axis without widening the sprite. At 150 px/s, a factor of `0.08` adds 12 px. A positive `maxStretch` caps just that extra length. The editor warns if stretching is enabled with `maxStretch = 0` because there is no cap.

In `rate` mode, `frameRate = 0` holds the initial frame. In `lifetime` mode, `frameRate` has no effect. With a random start, each particle plays the remaining frames if looping is off, or a complete cycle if looping is on. For smoke that fades after a single pass, set `frameLoop` to `false`. With looping and `frameBlend` enabled, the last frame blends back into the first. Interpolation uses premultiplied colours to avoid dark fringes on transparent edges.

Use `alpha` for ordinary transparent images and `add` for additive light. For a premultiplied atlas or an image combining glow and occlusion, use `premultiplied`. Its RGB already includes opacity and can exceed alpha, so the shader preserves the extra light. `multiply` darkens existing pixels and preserves destination alpha. `screen` brightens them. Both act on content already drawn to the current target, such as controls in the same Canvas.

### Ribbons and trails

Right-click the track list and choose **Add Arc Ribbon** for a sweeping blade or **Add Trail** for the wake of a moving Actor. **Render type** can also convert an independent track; switching back to **Sprite** removes the `ribbon` settings (use Undo to restore them).

Each track draws one continuous strip. Layer multiple tracks to give a blade an outer glow or a wider band of [distortion](#screen-distortion), and use a separate sprite track for sparks. Ribbons support `delay`, `duration` and `loop` in emission mode, but cannot prewarm, use resident mode or act as either parent or child in a sub-emitter pair. Sprite emission rates, bursts and force fields have no effect on ribbons.

| `ribbon` field | Default and behaviour |
|---|---|
| `type` | `"arc"` by default, or `"trail"` for a moving host. |
| `radius`, `startAngle`, `endAngle` | Arc only. Radius `32` logical pixels (must be positive); angles `-65` and `65` degrees (swap them to reverse the sweep). |
| `minDistance`, `maxInterval`, `breakDistance` | Trail only. Samples every `2` pixels of travel or `0.05` s, starting a new section on jumps over `128` pixels. Distances must be non-negative (`0` disables automatic jump breaks) and the interval must be positive. |
| `width`, `tailTime`, `maxPoints` | Width `12` logical pixels and retention time `0.12` s (both positive). Retains up to `64` samples (integer `2–4096`), evicting the oldest first. |
| `softness`, `innerColour`, `outerColour` | Softens `0.2` of the half-width at each edge (`0–0.5`). Both edge tints default to white RGBA `[255, 255, 255, 255]`. |
| `uvMode`, `repeatLength` | `"stretch"` maps the image across each visible section; `"repeat"` tiles it every `32` logical pixels (must be positive). Without a texture, the strip renders with its colours and soft edges. |
| `distortionWidth` | Positive width multiplier for the distortion pass only (default `1`). |

**Time a hit.** The arc passes through the track origin halfway between `startAngle` and `endAngle`, with that midpoint angle defining the attack direction and the circle centre sitting one radius behind the hit. Aim with `rotationOffset` and position the hit with `offset`. `curves.progress` maps elapsed cycle time divided by `duration` to progress from `0` to `1` (linear by default): to hit at 1/15 s in a 0.2 s swing, set progress to `0.5` at normalised time `1/3`. The arc samples a baked 256-point curve—preserving reversals and flat segments even within a single simulation step—and subdivides each segment to at most 5° (including host rotation) within the `maxPoints` budget.

**Trace a path.** A trail records the transformed track origin in world space (or Canvas coordinates for UI) and interpolates host motion across simulation steps. `breakDistance` measures movement of the sampled origin, including `offset`; with `scaleMode = "local"`, host scale is stripped before applying `offset`. Hiding or reattaching the host breaks the line, and scripts can start a new section manually before a jump with `emitter:breakTrail("Wake")` while earlier sections fade independently.

**Resume after a pause.** On the first simulation step after `resume()`, a trail starts a new section if its sampled origin moved during the pause, and a world-space arc does the same if its host transform changed. Earlier sections fade naturally; unchanged hosts continue their current section, while local arcs simply follow the host.

**Taper the tail.** `curves.width` (default `1`), colour and `curves.distortion` evaluate against each point’s age divided by `tailTime`—taper width and alpha towards zero at age `1` for a clean finish. Random colour modes share one random fraction per continuous section, `colourParameter` tints the strip, and `sizeParameter` scales width (plus radius on arcs). When a non-looping sweep finishes or `stop(false)` is called, sampling stops while existing points fade; `stop(true)` and replacing the configuration clear the history immediately.

With `followRotation` enabled, directional distortion follows the strip tangent and radial distortion pushes outwards across the width, while noise and displacement textures map along the strip. In Magic Tower, `SwordSlash` sets `distortionWidth = 1.8` on its `Refraction` track to distort a band up to 21.6 pixels wide around a 12-pixel blade.

### Sound tracks

Choose **Add Sound Track**, then **Add sound at playhead** to pick project audio files. Edit the trigger time or replace a clip inline (each row displays the clip duration), right-click a row to reorder, duplicate or delete it, or click **Go to** to pause at that event.

The optional top-level `soundTracks` array sits alongside `tracks`, with non-empty names unique across both lists and `enabled` defaulting to `true`. Any enabled sound track containing events requires at least one enabled independent visual track (sprite, arc or trail; distortion-only tracks qualify, child tracks do not). Empty assets, empty sound tracks and configurations with all tracks disabled remain valid. The example below uses a clip from Magic Tower:

```json
{
  "type": "particle",
  "name": "SlashCue",
  "tracks": [
    {
      "name": "Swing",
      "duration": 0.2,
      "loop": false,
      "ribbon": { "type": "arc" },
      "curves": {
        "progress": {
          "keys": [
            { "time": 0, "value": 0 },
            { "time": 0.33333333, "value": 0.5 },
            { "time": 1, "value": 1 }
          ]
        }
      }
    }
  ],
  "soundTracks": [
    {
      "name": "SlashSound",
      "events": [
        { "time": 0, "asset": "/Game/Assets/Sounds/SwordSlash.wav" }
      ]
    }
  ]
}
```

Each event specifies a non-negative `time` in seconds from emitter start (default `0`) and a project audio `asset` path. `loopPeriod` defaults to `0` for one pass per start; a repeating period must be at least `0.001` s and strictly greater than every event time. `playParticleOnce` always plays a single pass.

On each emitter update, both the game and the preview keep up to 16 sound triggers across all tracks, including repeats. If an update exceeds 16 triggers, only the latest occurrence of each authored event on each track is kept (separate events referencing the same file remain distinct); if more than 16 still remain, the latest 16 win, breaking ties by earlier authored order. Selected clips play in chronological order, then track and event order for ties. Dropped triggers are never replayed later, and the loop period is unaffected.

`setSpeed` scales trigger timing without changing pitch, and emission multipliers have no effect on sound counts. Pausing, hiding the host, prewarming and draining suppress new triggers, and resuming never replays past events. Triggering stops once visual playback ends, while clips already playing finish naturally without delaying combat. Actor and one-shot map effects play spatially at the emitter’s current map position, whereas UI sounds are non-spatial; both follow the game’s audio settings.

### Screen distortion

To build a shockwave, enable **Screen Distortion** on a track, choose `radial` and tick **Distortion only**. Expand the ring with matching `curves.sizeX` and `curves.sizeY` keys, and fade its strength independently with `curves.distortion`—the `Shockwave` track in Magic Tower’s `Sparks` effect uses this setup.

| `distortion` field | Default and effect |
|---|---|
| `enabled`, `distortionOnly` | Both `false`. When enabled, a track can warp the map and still draw its sprite or ribbon; set `distortionOnly` to `true` to hide the visible colour pass. |
| `type` | `"directional"` (default) shifts pixels along the X axis with soft edges; `"radial"` creates an expanding ring; `"noise"` animates ripples; `"texture"` reads a displacement map. |
| `strength`, `axisScale` | `4` logical pixels and `[1, 1]`. Before rotation, positive X shifts pixels right and positive Y shifts them down; positive radial strength pushes pixels outwards, and negative strength reverses the offset. `axisScale` multiplies the X and Y components separately. |
| `followRotation` | `true`. Aligns the displacement direction with the sprite’s orientation (including velocity alignment) or ribbon tangent. |
| `noiseScale`, `noiseSpeed` | `2` (spatial frequency, must be positive) and `1` (rate of change in simulation time). |
| `texture` | `""`. Required for enabled `"texture"` distortion using a separate `/Game/Assets/...` image; the other modes work even without a visible texture. |

In a displacement map, red and green encode horizontal and vertical offsets (`128` is neutral) and alpha weights the effect. On a sprite track, the full image is divided using the sprite sheet grid and shares the current frame index and frame blending; the visible sprite’s `textureRect` does not crop the displacement map.

The scalar `curves.distortion` defaults to `1` over normalised particle age and accepts either an inline curve or an extensionless `Data/Curves` key. Whenever a track has a `distortion` object, `curves.distortion` is resolved and validated even if `enabled` is `false`; enabling distortion bakes the curve and, in `texture` mode, loads the displacement map.

Particle and host opacity scale the displacement strength, and overlapping tracks sum across the map view up to 32 logical pixels per direction. Distortion warps the map, Actors, attached particle colours, fog and weather; one-shot particle colours, damage numbers and UI draw afterwards and remain sharp. `EmitterView` skips distortion, so a `distortionOnly` track is invisible in UI.

### Lifetime colour

`curves` accepts inline [curves](<Animations and Curves.md>) or extensionless `Data/Curves` keys. Scalar `curve` and four-component `vector4Curve` data use `defaultValue`, `preInfinity`, `postInfinity` and `keys` with `time`, `value`, `interpolation`, `arriveTangent` and `leaveTangent`. Key times range from `0` to `1`. The GPU uses 256 samples per channel, so results approximate the source. `speed`, `sizeX` and `sizeY` multiply their initial values (default `1`). `rotation` adds degrees (default `0`).

The colour selector sets `colourMode`. Changing it keeps all three sets of source data in the saved asset. The reference scanner includes inactive settings. Preview and runtime resolve and sample only the selected set.

| Mode | Entries in `curves` |
|---|---|
| Channel Curves `channels` | `red`, `green`, `blue` and `alpha` are scalar multipliers, each defaulting to `1`. Switching the selected channel to two curves copies its first curve into `redMax`, `greenMax`, `blueMax` or `alphaMax`. Switching back removes that second entry and can be undone. |
| Gradient `gradient` | `gradient` is a `vector4Curve` with RGBA values. Add, drag or delete colour stops and edit each stop’s time and colour. |
| Random Between Two Gradients `randomGradient` | `gradientMin` and `gradientMax` are separate `vector4Curve` colour ramps. |

Each particle picks a single random fraction at birth. At every age the same fraction mixes the two sampled gradients or the two curves of each paired channel. A channel without a second curve uses its first value alone. To vary only opacity over time, pair `alpha` with `alphaMax` and leave RGB unpaired. The resulting RGBA multiplies the birth colour and the host tint.

### Force fields and drag

Add, duplicate, disable or remove entries in `forceFields`. Each has `type` (default `"attraction"`) and `enabled` (default `true`). Disabled entries still count towards the eight-field limit and the combined limit of two `noise` and `curl` entries. Noise costs GPU work for each active particle on every simulation step.

| `type` | Settings and defaults |
|---|---|
| `attraction`, `vortex` | `centre = [0, 0]`, `strength = 0` px/s², `radius = 0` px (unlimited), `falloff = 1`. Negative strength repels or reverses rotation. Radius and falloff exponent must be non-negative. A zero exponent keeps strength constant inside the radius. |
| `noise`, `curl` | `strength = 0` px/s², `noiseScale = 64` px (positive), `noiseSpeed = 1`. `noise` produces smooth disturbances. `curl` creates circulating motion. Both use simulation time. |
| `sine` | `direction = 0` and `phase = 0` in degrees, `amplitude = 0` px and `frequency = 1` Hz (both non-negative), `randomPhase = false`. Produces bounded sway. |

For attraction and vortices, `targetSpace = "emitter"` uses a local centre. In world simulation each particle keeps its own birth reference. Choose `"world"` for a shared point in map pixels or in the parent Canvas’s logical coordinates. A local track converts that point through the current inverse transform and skips this field if the transform is singular. To follow a moving point, set `targetParameter` (default `""`) and update the [named target](<../Lua and Blueprint Scripting/Global and Core Modules/Core Modules/Engine/Time Rendering and Particles.md#emitterforcefield>) in script.

`curves.drag` adds resistance to the constant `damping`. Both default to `0` per second. A particle of age `age` and lifetime `lifetime` uses `t = age / lifetime`, independent of the track clock. In a step of `dt` seconds the velocity multiplier is `exp(-(damping + max(0, drag(t))) * dt)`.

### Named parameters

Bind a parameter by entering a name on a track or field. Names are case-sensitive and local to one `Emitter`. An empty string leaves the setting unbound. All uses of one name must have the same type. For example, assigning `Intensity` to both size and emission lets one number control both.

| Binding | Default | Effect |
|---|---|---|
| `colourParameter` | White `sf.Color` | Multiplies the particle colour and host tint, including alpha. |
| `sizeParameter` | `1` | Scales both sprite dimensions, the extra stretch and its cap. With `maxStretch = 12` and a multiplier of `2`, the cap is 24 logical pixels. A zero cap stays unlimited. |
| `emissionParameter` | `1` | Multiplies automatic time and distance emission and scheduled burst counts on independent emission tracks. On child or resident tracks this field creates no binding, even when saved in JSON. |
| `targetParameter` | Each field’s `centre` | Supplies an `sf.Vector2f` in the attraction or vortex field’s target space. |
| `distortion.strengthParameter` (`""`) | `1` | Binds a non-negative strength multiplier when distortion is enabled. `0` stops the displacement while the particle keeps moving. |

Colour and size also affect particles already on screen without changing their motion. Float multipliers must be finite and non-negative. On a non-looping track with just one positive burst within its duration, a positive multiplier rounds the scaled count to the nearest integer (halves round up), with a minimum of one particle. Looping tracks and tracks with several bursts carry fractional burst counts separately from continuous emission. Setting emission to `0` skips automatic births without a catch-up burst. It leaves manual `emit`, resident counts, children per event and playback speed unchanged. See [Emitter](<../Lua and Blueprint Scripting/Global and Core Modules/Core Modules/Engine/Time Rendering and Particles.md#emitter>) for script access.

## Emission, space and ownership

### Lifecycle modes

- **`emission`:** An independent track combines time emission, host-distance emission, bursts and `emit(trackName, count)`. With `loop = true`, cycles repeat across `duration`; disabling `loop` stops automatic emission after `duration` while live particles finish. GPU slots operate as a ring buffer that overwrites the oldest slots once `capacity` fills — capacity is a simulation budget, not a survival guarantee.
- **`resident`:** Spawns `count` particles after `delay`. With `loop = true`, each particle recycles through its own lifetime without further emission; with `loop = false`, the initial set expires once. Time/distance emission, bursts and manual `emit` do not apply. Atlas frame animation runs independently of track mode.
- **`prewarm`:** Applies only to looping tracks. Before playback starts, the GPU simulates full cycles covering maximum particle lifetime with the host stationary, capped at `120` fixed steps per frame. Public playback time stays `0` while warming; restarting replays prewarm.

### Child tracks

To leave an ember where each spark dies, create an `emission` track, enable `subEmitter` and select the spark track. In `Sparks` from the Magic Tower template, the child uses this setting.

```json
{ "subEmitter": { "sourceTrack": "Burst", "event": "death", "count": 1 } }
```

The JSON requires a different track’s exact name in `sourceTrack` and either `"birth"` or `"death"` in `event`. `count` defaults to `1` and accepts integers from `1` to `8`. The source may be an emission or resident track. Children cannot be sources. Disabling the source disables its children. Renaming the source in the editor updates its children. Confirming removal of a source deletes the listed children too.

A birth uses the position after the first simulation step, including when a new particle overwrites a full slot. A death uses the last live position before natural expiry. A looping resident’s recycling produces both events. The child inherits only the position and uses its own motion, colour, lifetime and `local` or `world` space. It follows source prewarming and cannot emit independently, use manual `emit` or prewarm on its own. `stop(false)` stops emission and recycling on the source. Live particles can still trigger `death` when they expire, and their children finish playing. `stop(true)` clears all particles immediately without triggering `death`.

Each source slot reserves `count` child slots. Child capacity is `source capacity × count` and cannot exceed 1,000,000. Triggering the same slot again replaces its previous children, even if still alive. The editor shows the resulting capacity and GPU state size at 192 bytes per slot for both buffers.

### Coordinate space and scale

- **`space`:** `local` transforms live particles with the host; `world` leaves spawned particles at their birth coordinates and transform (map coordinates for Actors; parent Canvas logical coordinates for `EmitterView`, independent of the map View). Canvas scale applies once during UI composition, and reparenting an `EmitterView` onto another Canvas resets its particles.
- **`scaleMode`:** `hierarchy` applies host and track scale to spawn shape, motion and particle size; `local` strips host scale and keeps track scale; `shape` applies combined scale only to the spawn shape while keeping particle size and motion unscaled.

### Host ownership and pause rules

Attach particles to Actors via [Emitter Component](<Actor Components/Emitter.md>) or to UI via [Engine.EmitterView](<UI Controls in the Palette.md#engineemitterview>) (where `ControlBase` and parent own layout/clipping and `getEmitter()` returns the playback object). See [Emitter, EmitterComponent and EmitterView APIs](<../Lua and Blueprint Scripting/Global and Core Modules/Core Modules/Engine/Time Rendering and Particles.md#emitter>) for playback controls and statistics.

Particles pause automatically when their Actor is invisible or dormant, or their UI control is hidden or unmounted, and resume when shown again (host movement while hidden emits no distance particles; manually paused emitters stay paused). Destroying the owner clears its particles; live particles are excluded from map persistence.

## Requirements and scope

> **Important:** Common Particles require a compatible GPU (OpenGL ES 3 on mobile). Unsupported GPUs raise an error with no CPU fallback.

Collision and separate trails for individual sprite particles are unsupported.
