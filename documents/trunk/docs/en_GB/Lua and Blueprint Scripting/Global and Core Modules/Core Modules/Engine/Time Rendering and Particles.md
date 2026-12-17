# Engine: Time, Rendering and Particles

This page documents the frame clock (`Clock`), render state helpers (`RenderStates`), CPU sprite and text particles (`Particle`, `ParticleInfo`, `ParticleBase`, `ParticleSystem`, `TextParticle`) and the GPU particle playback and configuration API (`Emitter`, `EmitterConfiguration`, `EmitterTrack`, `EmitterRibbon`, `EmitterSoundTrack`, `EmitterSoundEvent`, `EmitterCurves`, `EmitterDistortion`, `EmitterForceField`, `EmitterSubEmitter`, `EmitterBurst`, `EmitterStatistics`, `EmitterComponent`, `EmitterView`).

Instance method tables omit the implicit `self` receiver, which Blueprint nodes expose as the first target pin (defaulting to the graph owner when unset); constructors and static methods take no receiver.

## Clock

Lightweight elapsed-time clock returning seconds as `float`.

### Functions and events

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `v_reset` | — | `float` | — |
| `v_restart` | — | `float` | — |

## RenderStates

Wrapper for SFML render states.

### Functions and events

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `Default` | — | `Engine.RenderStates` | Static. Pure. |

## Particle

**Inherits:** `Engine.ParticleBase`

CPU sprite particle owned by an `Engine.ParticleSystem`.

### Properties

| Field | Type | Default | Notes |
|---|---|---|---|
| `resourcePath` | `string` | — | — |
| `info` | `Engine.ParticleInfo` | — | — |

### Functions and events

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `onTick` | `deltaTime: float` | — | — |
| `onLateTick` | `deltaTime: float` | — | — |
| `onFixedTick` | `fixedDelta: float` | — | — |
| `destroy` | — | — | — |

## ParticleInfo

Per-particle transform and tint record stored in `Particle.info`.

### Properties

| Field | Type | Default | Notes |
|---|---|---|---|
| `position` | `sf.Vector2f` | — | — |
| `color` | `sf.Color` | — | — |
| `rotation` | `sf.Angle` | — | — |
| `scale` | `sf.Vector2f` | — | — |

## ParticleBase

Base class shared by `Engine.Particle` and `Engine.TextParticle`.

### Functions and events

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `onTick` | `deltaTime: float` | — | — |
| `onLateTick` | `deltaTime: float` | — | — |
| `onFixedTick` | `fixedDelta: float` | — | — |
| `getCountTime` | — | `float` | — |
| `getParent` | — | `Engine.ParticleSystem` | — |

## ParticleSystem

Manages and batches CPU `Particle` and `TextParticle` instances.

### Functions and events

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `addParticle` | `particle: Engine.Particle` | — | — |
| `addText` | `text: Engine.TextParticle` | — | — |
| `clear` | — | — | — |
| `removeParticle` | `particle: Engine.Particle` | — | — |
| `removeText` | `text: Engine.TextParticle` | — | — |
| `removeParticleAt` | `resourcePath: string`, `index: int` | — | — |
| `addUpdateFlag` | `particle: Engine.Particle` | — | — |
| `updateParticlesInfo` | — | — | — |
| `onTick` | `deltaTime: float` | — | — |
| `onLateTick` | `deltaTime: float` | — | — |
| `onFixedTick` | `fixedDelta: float` | — | — |

A system loads each sprite texture on first use and reuses it when more particles use the same path, even after the last particle using that texture is removed.

`clear()` removes all sprite and text particles, detaches owned particles, and releases texture, geometry, UV and pending-update caches; the system accepts new particles afterwards. Calling `clear()` from a particle tick callback is safe (remaining detached particles in that update snapshot are skipped).

For UI particles, use [Canvas.getParticleSystem](<Runtime Values and Functional Controls.md#cpu-particles-in-a-canvas>) (Canvas drives updates and rendering, whereas standalone systems need an explicit host). Common GPU particle assets and `EmitterView` use the separate GPU playback pipeline below.

## TextParticle

**Inherits:** `Engine.ParticleBase`

CPU floating-text particle constructed with `TextParticle.new(parent, moveFunction, countTime, text, config, logicalCoordinates = false)`. `moveFunction(deltaTime, countTime, particle)` receives the `Engine.TextParticle` and may update its text or transform and pass it to `parent:removeText(particle)` even after the original Lua wrapper is garbage-collected, as long as the particle system owns it.

### Functions and events

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `getConfig` | — | `Engine.PlainTextConfig` | Pure. |
| `setString` | `text: string` | — | — |
| `getString` | — | `string` | Pure. |
| `setColour` | `colour: sf.Color` | — | — |
| `getColour` | — | `sf.Color` | Pure. |
| `getLocalBounds` | — | `sf.FloatRect` | Pure. |
| `getGlobalBounds` | — | `sf.FloatRect` | Pure. |
| `draw` | `target: sf.RenderTarget`, `states: sf.RenderStates` | — | — |

## Emitter

`Engine.Emitter` drives GPU particle playback for a [Common Particle](<../../../../Editor User Guide/Common Particles.md>) asset independently of `ParticleSystem`. Actor components and UI views own instances; constructing an `Emitter` alone does not attach it to a scene.

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `new` | `resourceKey: string = ""` | `Engine.Emitter` | Static. Optional extensionless key under `Data/Particles`; non-empty keys load and start immediately. |
| `load` | `resourceKey: string` | — | Validates and replaces the resource, clears prior GPU state and restarts. |
| `setConfiguration` | `configuration: Engine.EmitterConfiguration` | — | Lua/native only (`metadata = false`). Validates tracks, curves and time tags, bakes curve samples, replaces configuration and restarts playback. |
| `getConfiguration` | — | `Engine.EmitterConfiguration` | Lua/native only (`metadata = false`). Returns an independent snapshot (`EmitterConfiguration` by value in C++, field table in Lua); apply edits via `setConfiguration`. |
| `getAllTimeTags` | — | `Engine.AnimationTimeTag[]` | Pure. Returns a copy of the effect's time tags in chronological order, preserving the order of simultaneous tags. |
| `play` | — | — | Starts from the beginning when stopped or paused; leaves an already playing instance running. |
| `pause` | — | — | Pauses simulation while preserving live particles. |
| `resume` | — | — | Resumes the timeline without emitting for distance travelled during the pause. Movement can start a new [world-space ribbon section](<../../../../Editor User Guide/Common Particles.md#ribbons-and-trails>). |
| `restart` | — | — | Clears playback state, resets time to `0` and replays configured prewarm. |
| `stop` | `clear: bool = true` | — | With `true`, clears all particles and ribbon history immediately without death events. With `false`, stops source emission, recycling and new ribbon sampling while existing particles can still trigger `death` on expiry and existing ribbon samples fade out. Both modes stop triggering new sound events. |
| `emit` | `trackName: string`, `count: int` | — | Queues a non-negative manual count up to the track capacity and starts playback. Unknown tracks, ribbons, resident tracks and child tracks raise an error. |
| `breakTrail` | `trackName: string` | — | Starts a fresh trail section at the next sample and leaves earlier sections to fade. An unknown name, sprite or arc raises an error. |
| `setSpeed` | `speed: float` | — | Sets finite playback multiplier in `[0, 100]` (`0` freezes timeline advancement). |
| `getSpeed` | — | `float` | — |
| `setColour` | `colour: sf.Color` | — | Multiplies rendered RGBA by `colour` (`EmitterView` supplies UI presentation colour on draw). |
| `setColourParameter` | `name: string`, `value: sf.Color` | — | Overrides the named tint. |
| `resetColourParameter` | `name: string` | — | Restores white. |
| `setFloatParameter` | `name: string`, `value: float` | — | Overrides a size, automatic emission or distortion strength multiplier. |
| `resetFloatParameter` | `name: string` | — | Restores `1`. |
| `setVector2Parameter` | `name: string`, `value: sf.Vector2f` | — | Sets a [force-field target](#emitterforcefield) for the next simulation step. Coordinates must be finite. |
| `resetVector2Parameter` | `name: string` | — | Removes the override so each field uses its own `centre`. |
| `resetParameters` | — | — | Clears all named overrides on this emitter, including vectors. |
| `getTime` | — | `float` | Returns simulated seconds. |
| `isPlaying` | — | `bool` | Returns playback flag (a hidden host may keep `true` while scene scheduling is frozen). |
| `getCapacity` | — | `int` | Returns the total enabled sprite capacity, including child tracks. Ribbon samples have a separate budget. |
| `setProfiling` | `enabled: bool` | — | Lua/native only. Enables or disables asynchronous GPU timing. |
| `getStatistics` | — | `Engine.EmitterStatistics` | Lua/native only. Returns a statistics snapshot where unavailable optional values are `nil`, not `0`. |

To edit a scalar field on an active emitter's configuration in Lua, read a snapshot, modify it and write it back:

```lua
local configuration = emitter:getConfiguration()
configuration.seed = 42
emitter:setConfiguration(configuration)
```

The names bound to [track and field parameters](<../../../../Editor User Guide/Common Particles.md#named-parameters>) are case-sensitive. Setters and resets by name reject unknown names and mismatched types. Float values must be finite and non-negative. Updates preserve playback time and live particles, without rebaking curves. Overrides belong to the instance and survive pause, resume and restart. `load` and `setConfiguration` clear them.

- **Native host API:** C++ hosts use `tick(float deltaTime, std::vector<std::string>* sounds = nullptr, TrailMotion motion = nullptr)`, `draw(sf::RenderTarget&, sf::RenderStates = {}, const std::optional<std::string>& onlyTrack = std::nullopt)`, `setHostTransform(const sf::Transform&)`, `resetHostMotion()`, `shutdown() noexcept` and static `collectGarbage() noexcept` (`deltaTime` must be finite and non-negative). Pass a `sounds` vector to `tick` to collect up to 16 audio paths per emitter per call in [playback order](<../../../../Editor User Guide/Common Particles.md#sound-tracks>) (or `nullptr` to skip collection), and an optional `TrailMotion` callback (`sf::Vector2f (*)(double)`) to supply preview positions at simulation times in seconds. For parameter overrides, `setParameters(const ludork::runtime::graphics::EmitterParameters&)` accepts a map of names to `float`, `sf::Color` or `sf::Vector2f` values, reverting omitted names to their defaults. `draw` can restrict rendering to a single named track while keeping simulation intact.
- **Distortion pass:** For a native camera, call `ludork::runtime::graphics::GpuDistortionPass::begin(pixelSize, logicalSize)` once per view, then submit each emitter via `drawDistortion(pass, view, opacity, onlyTrack)` (`opacity` defaults to `1`, `onlyTrack` to `std::nullopt`) before compositing. Call `finish(sceneTexture)` on the completed colour texture to obtain the compositing shader (a null pointer means no displacement for that view), or `resolve(sceneTexture)` to composite into an internal target when a subsequent shader or CPU readback needs a texture.
- **Scene scheduling:** `EmitterScheduler` calls `beginFrame()`, `registerEmitter(shared_ptr<Emitter>, transform, bool spatial = true)` for active hosts (weak, deduplicated; re-entry resets distance history), and `advance(deltaTime, SoundPlayer playSound = nullptr)` once per scene frame. `shutdown()` stops known instances and collects retired graphics resources with an active context. Runtime scripts should control emitters through their owning Component or View rather than ticking them twice.

## EmitterConfiguration

Copyable configuration record (`metadata = false`, omitted from Blueprint metadata). C++ passes the struct by value (`setConfiguration(const EmitterConfiguration&)` / `getConfiguration() const`); Lua getters return ordinary field tables, and `setConfiguration` accepts either a native value or a Lua table.

| Property | Type | Default | Description |
|---|---|---|---|
| `name` | `string` | `""` | Authored configuration name. |
| `simulationRate` | `int` | `60` | Integer simulation rate in `1–240`. |
| `seed` | `int` | `1` | Integer PRNG seed in `0–16,777,215`. |
| `tracks` | `Engine.EmitterTrack[]` | `{}` | Ordered tracks with unique names. |
| `soundTracks` | `Engine.EmitterSoundTrack[]` | `{}` | [Sound events](#emittersoundtrack) timed from emitter start. Names must be unique across both arrays. |
| `timeTags` | `Engine.AnimationTimeTag[]` | `{}` | [Time tags](<Animation Data and Graphics.md#animationtimetag>) for the entire effect. Each name must contain a non-whitespace character and each time must be finite and non-negative. |

The root `type` field (`"particle"`) belongs only to the JSON resource. Loading resolves curve keys and keeps only the selected colour mode’s data. `getConfiguration()` returns values without resource references or runtime parameter overrides. Its track order follows the source array regardless of `sortOrder`.

## EmitterTrack

**Inherits:** `Engine.EmitterTrackParameters`

Extends `Engine.EmitterTrackParameters` (`ludork::runtime::graphics::EmitterTrackParameters` in C++) with `curves: Engine.EmitterCurves`. Timing, forces, texture-sheet settings and transforms keep the names, units and limits documented in [Common Particles](<../../../../Editor User Guide/Common Particles.md#resource-identity-and-schema>), with these typed representation differences:

| Resource JSON | Typed property |
|---|---|
| `mode: "emission"` / `"resident"` | `resident: false` / `true` |
| `space: "local"` / `"world"` | `world: false` / `true` |
| `blend` (`alpha`, `add`, `premultiplied`, `multiply`, `screen`) | `Engine.EmitterBlendMode`: `Alpha = 0`, `Add = 1`, `Premultiplied = 2`, `Multiply = 3`, `Screen = 4` |
| `alignment` (`free`, `velocityX`, `velocityY`) | `Engine.EmitterAlignment`: `Free = 0`, `VelocityX = 1`, `VelocityY = 2` |
| `frameMode` (`rate`, `lifetime`) | `Engine.EmitterFrameMode`: `Rate = 0`, `Lifetime = 1` |
| `colourMode` (`channels`, `gradient`, `randomGradient`) | `Engine.EmitterColourMode`: `Channels = 0`, `Gradient = 1`, `RandomGradient = 2` |
| `forceFields` | `Engine.EmitterForceField[]` |
| `distortion` | Optional [Engine.EmitterDistortion](#emitterdistortion). |
| `ribbon` | Optional [Engine.EmitterRibbon](#emitterribbon). |
| `subEmitter` | Optional [Engine.EmitterSubEmitter](#emittersubemitter). |
| `shape: "point"`, `"line"`, `"rectangle"`, `"disk"`, `"ring"` | `Engine.EmitterShape`: `Point = 0`, `Line = 1`, `Rectangle = 2`, `Disk = 3`, `Ring = 4` |
| `scaleMode: "hierarchy"`, `"local"`, `"shape"` | `Engine.EmitterScaleMode`: `Hierarchy = 0`, `Local = 1`, `Shape = 2` |
| `colourMin`, `colourMax`: four RGBA values in `[0, 255]` | Four floats in `[0, 1]` (each JSON channel divided by `255`); both default to `{ 1, 1, 1, 1 }`. |
| Two-component vectors and min/max ranges | `sf.Vector2f` (range minimum is `x`, maximum is `y`). |
| `textureRect: [x, y, width, height]` | `sf.IntRect` with `position` and `size`. |
| `bursts` array | `Engine.EmitterBurst[]` |
| Inline curves or curve resource keys | Resolved values in [Engine.EmitterCurves](#emittercurves). |

In Lua, use the native enum members such as `Engine.EmitterBlendMode.Screen` or the generated modules such as `Enums.Engine.EmitterBlendMode`, `Enums.Engine.EmitterShape` and `Enums.Engine.EmitterScaleMode`. All enum fields default to their first member. Other typed defaults include `resident = world = false` and `count = 32`.

Lowering `capacity` below `32` requires setting a valid `count` explicitly; the JSON loader separately defaults an omitted `count` to `min(32, capacity)`. Validation runs when applying the complete configuration: numeric ranges must be finite and ordered, colours normalised and enum integers valid.

## EmitterRibbon

Set `track.ribbon` to a record with the [ribbon settings](<../../../../Editor User Guide/Common Particles.md#ribbons-and-trails>). Use `Engine.EmitterRibbonType` for `type` (`Arc = 0`, `Trail = 1`) and `Engine.EmitterRibbonUvMode` for `uvMode` (`Stretch = 0`, `Repeat = 1`). `innerColour` and `outerColour` each take four floats in `[0, 1]` and default to white. Omit `ribbon` for sprites.

## EmitterSoundTrack

Each [sound track](<../../../../Editor User Guide/Common Particles.md#sound-tracks>) has a required `name` (string), `enabled` (boolean, default `true`), `loopPeriod` (seconds, default `0`) and `events` (`Engine.EmitterSoundEvent[]`). An enabled track with events requires an enabled visual track without `subEmitter`.

## EmitterSoundEvent

Set `asset` to a project audio path and `time` to a non-negative number of seconds (default `0`). With a positive loop period, `time` must fall strictly before the period ends.

## EmitterCurves

The [colour and lifetime settings](<../../../../Editor User Guide/Common Particles.md#lifetime-colour>) are sampled over each particle’s normalised age in `[0, 1]`. C++ uses `Curve::CurveData` for scalar channels and `Vector4CurveData` for gradients.

- `speed`, `sizeX`, `sizeY`, `distortion`, `red`, `green`, `blue` and `alpha` are `Engine.CurveData` multipliers (default `1`).
- `rotation` and `drag` both use `Engine.CurveData` (default `0`). The first adds degrees and the second adds damping per second.
- `redMax`, `greenMax`, `blueMax` and `alphaMax` are optional `Engine.CurveData` values. Omit a property or use `nil` for a single curve.
- `gradient`, `gradientMin` and `gradientMax` are `Engine.Vector4CurveData` with RGBA multipliers, defaulting to `{1, 1, 1, 1}` in `EmitterCurves`.
- Ribbons use `width` (`Engine.CurveData`, default `1`) over each sample’s normalised age. Arcs also use `progress` (`Engine.CurveData`, default linear `0` to `1`) over the normalised sweep time.

## EmitterDistortion

`track.distortion` accepts the [screen distortion settings](<../../../../Editor User Guide/Common Particles.md#screen-distortion>). Omit it or leave `enabled` set to `false` to disable distortion; whenever the field is present, `curves.distortion` must still be a valid value or reference (default `1`). `axisScale` takes an `sf.Vector2f`, and `type` uses `Engine.EmitterDistortionType` (`Directional = 0`, `Radial = 1`, `Noise = 2`, `Texture = 3`).

## EmitterForceField

Each entry of `track.forceFields` has the [force-field settings and limits](<../../../../Editor User Guide/Common Particles.md#force-fields-and-drag>). `centre` is an `sf.Vector2f`. `type` uses `Engine.EmitterForceFieldType` (`Attraction = 0`, `Vortex = 1`, `Noise = 2`, `Curl = 3`, `Sine = 4`). `targetSpace` uses `Engine.EmitterTargetSpace` (`Emitter = 0`, `World = 1`).

To make particles follow a moving player, set `targetSpace` to `world` and `targetParameter` to `"Target"` on an attraction or vortex field. In the update callback, pass the current map position in logical pixels.

```lua
local emitter = actor.emitterComp:getEmitter()
emitter:setVector2Parameter("Target", playerPosition)
```

For UI, obtain the emitter with `emitterView:getEmitter()` and use the parent Canvas’s logical coordinates. All matching fields on the emitter share the same value.

## EmitterSubEmitter

When `subEmitter` is `nil`, the track is independent. For a [child track](<../../../../Editor User Guide/Common Particles.md#child-tracks>), set `sourceTrack` to the source name (`string`), `event` to `Engine.EmitterEvent.Birth` (`0`) or `Engine.EmitterEvent.Death` (`1`), and `count` to the number of children per event (integer, default `1`). `getCapacity()` includes the derived child capacity.

## EmitterBurst

Fixed value record defining scheduled burst emissions:

| Property | Type | Default | Description |
|---|---|---|---|
| `time` | `float` | `0` | First burst time in seconds within `[0, duration)`. |
| `count` | `int` | `0` | Particles per burst (`0–1,000,000`). |
| `cycles` | `int` | `1` | Number of burst cycles (`1–10,000`). |
| `interval` | `float` | `0` | Seconds between cycles (must be positive when `cycles > 1`). |

## EmitterStatistics

Snapshot returned by `Emitter:getStatistics()` (`ludork::runtime::graphics::EmitterStatistics` by value in C++, ordinary field table in Lua). Unavailable renderer, count or timing fields stay `nil` rather than `""` or `0`, and repeated polling may return the same completed sample.

| Property | Type (C++ / Lua) | Description |
|---|---|---|
| `capacity` | `int` / `integer` | Total enabled sprite capacity, including child tracks. |
| `ribbonPointCount`, `ribbonCapacity` | `int` / `integer` | Retained history samples and total `maxPoints` budget for enabled ribbons. Both are zero without ribbons. |
| `time` | `double` / `number` | Always present; playback time in seconds. |
| `renderer` | `std::optional<std::string>` / `string \| nil` | Renderer identity when available. |
| `aliveCount` | `std::optional<std::int64_t>` / `integer \| nil` | Delayed GPU live count at `sampledTime`. |
| `sampledTime` | `std::optional<double>` / `number \| nil` | Simulation time of the live-count sample. |
| `gpuSimulationMs`, `gpuDrawMs` | `std::optional<double>` / `number \| nil` | Latest available asynchronous GPU timings in milliseconds. |
| `simulationSample`, `drawSample` | `std::optional<std::int64_t>` / `integer \| nil` | Timing sample IDs; deduplicate each channel and pair matching IDs before summing simulation and draw time. |

## EmitterComponent

**Inherits:** `Engine.Component`

Attached to `Actor.emitterComp` to play a GPU particle effect anchored to an Actor (accepts only an `Actor` owner via the standard Component attachment protocol). For editor configuration, see [Emitter Component](<../../../../Editor User Guide/Actor Components/Emitter.md>).

| Property | Type | Default | Description |
|---|---|---|---|
| `resource` | `string` | `""` | `{ enum = "Enums.Particle", valueType = "string" }`; extensionless key under `Data/Particles` selected from the live project catalogue. Empty disables the effect. |
| `anchor` | `sf.Vector2f` | `[0.5, 0.5]` | Normalised point in the Actor's local bounds. |
| `offset` | `sf.Vector2f` | `[0, 0]` | Additional local offset in logical pixels. |
| `rotation` | `float` | `0` | Local rotation in degrees. |
| `scale` | `sf.Vector2f` | `[1, 1]` | Local scale. |
| `beforeActor` | `bool` | `false` | Draws particle colours immediately before the Actor when `true` or immediately after when `false`. Does not limit map-wide distortion. |

Ownership and lifecycle rules:

- `getEmitter()` lazily returns its `Engine.Emitter`; changing or clearing `resource` releases the previous instance. Runtime particle state is not serialised.
- Replacing `actor.emitterComp` or assigning `nil` clears the previous component's playback immediately, even if the Actor is dormant or another reference retains the old component or emitter. Normal map spawning invokes `onAttach(actor)`; components installed after spawning must also be attached through the Component protocol to join scene playback.
- Map rendering keeps normal Actor-list and layer order. Invisible and dormant Actors freeze playback without changing its pause flag; destruction, region eviction, map replacement and scene shutdown clear and release playback. The component holds a weak Actor reference and owns only its playback instance.

## EmitterView

**Inherits:** `Engine.ControlBase`

Childless visual UI control for playing a GPU particle effect inside a `Canvas` or `ListView`, following standard Slot layout, parent ordering and clipping. The UI draws only the colour pass. Enabled distortion tracks with `distortionOnly = true` contribute no visible sprite or ribbon. Sound events use non-spatial playback.

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `new` | `particle: string = ""`, `size: sf.Vector2f = sf.Vector2f.new(100, 100)`, `anchor: sf.Vector2f = sf.Vector2f.new(0.5, 0.5)`, `autoPlay: bool = true` | `Engine.EmitterView` | Static. `size` sets layout bounds in UI logical pixels; `anchor` locates the emitter within them. |
| `getEmitter` | — | `Engine.Emitter` | Returns the shared `Emitter` playback object. |
| `getParticle` | — | `string` | — |
| `setParticle` | `key: string` | — | Changes the particle resource key and clears the previous effect. |
| `getSize` | — | `sf.Vector2f` | — |
| `setSize` | `size: sf.Vector2f` | — | — |
| `getAnchor` | — | `sf.Vector2f` | — |
| `setAnchor` | `anchor: sf.Vector2f` | — | — |
| `getAutoPlay` | — | `bool` | — |
| `setAutoPlay` | `value: bool` | — | Sets automatic playback policy used on resource load or Canvas change; does not start or pause immediately. |
| `dispose` | — | — | Idempotently releases playback and stops future participation. |

Its `world` particle domain is the containing Canvas's logical space (separate from the map View), and UI composition applies global scaling once. Moving to another Canvas resets the effect; hiding or unmounting freezes and retains particles while preserving manual pause on restore. Generated UI Views expose authored particle nodes via typed references (for example `view.sparkNode:getEmitter():pause()`).
