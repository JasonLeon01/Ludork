# GlobalCore: Resource Managers

This page documents the static native resource managers under `GlobalCore` (`AudioManager`, `FontManager`, `ShaderManager` and `TextureManager`) and the Lua-only `SoundLoadRequest` and `TextureLoadRequest` handles. Manager methods are static and take no receiver; call methods on request handles with `:`.

All generic managers require `/Game/Assets/...` paths with exact case and read transparently from both loose files and `.ldpak` archives, with [user-directory resources taking priority](<../../../../Editor User Guide/Project Settings and Asset Layout.md#runtime-resource-lookup>). Native absolute paths, `Assets/...` paths and category-relative paths are invalid.

Archive compression is transparent: seekable streams decode one block at a time, report original file sizes and byte positions, and verify CRC32 per loaded block as well as on complete file reads.

## AudioManager

Controls audio playback, spatial references, filters, custom audio effects and persistent volume/mute switches for music, sound effects and voice. `set*` methods apply and save the value, whereas `save*` methods only persist it.

`AudioManager.requestSound(filePath)` starts background decoding for later playback on the shared batch worker pool (or returns ready immediately on a cache hit). Poll `request:isReady()` on successive frames: it returns `false` while decoding, returns `true` once PCM audio is available, and raises the load error on failure. Retain the request handle until playback starts to keep the decoded audio resident, including files larger than the cache limit. Concurrent requests for the same path share one decode, while direct calls to `loadSound`, `playSound` and `playVoice` wait for any required decoding before returning.

Sound effects and voices share an 8 MiB cache of decoded PCM. Overlapping sources use separate buffers that subsequent playbacks can reuse once released, and idle copies count against the same cache budget as original sounds. The cache evicts least recently used entries to admit new sounds and clears at the end of the runtime session; each active playback source also retains its audio for its own lifetime. Music streams separately.

### Functions and events

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `loadSound` | `filePath: string` | `sf.SoundBuffer` | Static. Returns a writable copy; editing it affects only that copy. |
| `requestSound` | `filePath: string` | `GlobalCore.SoundLoadRequest` | Static. Lua only (`metadata = false`). Preloads a sound effect or voice. |
| `playSound` | `filePath: string`, `filter: Engine.SoundFilter = nil`, `parent: sf.Transformable = nil` | `sf.Sound` | Static. |
| `setSoundParent` | `sound: sf.Sound`, `parent: sf.Transformable` | — | Static. |
| `playVoice` | `filePath: string`, `filter: Engine.SoundFilter = nil`, `refActor: sf.Transformable = nil`, `minDistance: float = 64` | `sf.Sound` | Static. |
| `setVoiceRefActor` | `voice: sf.Sound`, `refActor: sf.Transformable`, `minDistance: float = 64` | — | Static. |
| `playMusic` | `musicType: string`, `filePath: string`, `filter: Engine.MusicFilter = nil` | `sf.Music` | Static. |
| `stopSound` | — | — | Static. |
| `stopVoice` | — | — | Static. |
| `stopMusic` | `musicType: string` | — | Static. |
| `applySoundVolumes` | — | — | Static. |
| `applyVoiceVolumes` | — | — | Static. |
| `applyMusicVolumes` | — | — | Static. |
| `updateAllSoundPositions` | — | — | Static. |
| `updateAllVoicePositions` | — | — | Static. |
| `setSoundFilter` | `sound: sf.Sound`, `filter: Engine.SoundFilter` | — | Static. |
| `setVoiceFilter` | `voice: sf.Sound`, `filter: Engine.SoundFilter` | — | Static. |
| `setMusicFilter` | `music: sf.Music`, `filter: Engine.MusicFilter` | — | Static. |
| `setEffect` | `audioType: string`, `effect: function \| nil` | — | Static. Lua only (`metadata = false`). |
| `getMemory` | — | `int` | Estimates manager memory in bytes, including the PCM audio retained in the cache. |
| `getMusicOn` | — | `bool` | Static. |
| `setMusicOn` | `value: bool` | — | Static. |
| `saveMusicOn` | `value: bool` | — | Static. |
| `getSoundOn` | — | `bool` | Static. |
| `setSoundOn` | `value: bool` | — | Static. |
| `saveSoundOn` | `value: bool` | — | Static. |
| `getVoiceOn` | — | `bool` | Static. |
| `setVoiceOn` | `value: bool` | — | Static. |
| `saveVoiceOn` | `value: bool` | — | Static. |
| `getMusicVolume` | — | `float` | Static. |
| `setMusicVolume` | `value: float` | — | Static. |
| `saveMusicVolume` | `value: float` | — | Static. |
| `getSoundVolume` | — | `float` | Static. |
| `setSoundVolume` | `value: float` | — | Static. |
| `saveSoundVolume` | `value: float` | — | Static. |
| `getVoiceVolume` | — | `float` | Static. |
| `setVoiceVolume` | `value: float` | — | Static. |
| `saveVoiceVolume` | `value: float` | — | Static. |

`AudioManager.setEffect(audioType, effect)` accepts `"Sound"`, `"Voice"` or `"Music"` and registers a callback for future playback in that category (`nil` clears it; already-playing sources are unaffected):

- **Callback contract:** Signature is `fun(source: sf.SoundSource, control: GlobalCore.AudioEffectControl, sampleRate: integer)` with non-`nil` `source` and `control`. It runs once per new source before playback starts using the playback device's current sample rate, and must install exactly one non-empty processor (missing or duplicate installation fails synchronously).
- **Isolated Lua processor:** Call `control:attachLuaProcessor(source, moduleName, resolverName, effectName, sampleRate)` with three required project-supplied strings (the native layer defines no default module or resolver). Each attachment creates an isolated Lua state, loads `require(moduleName)`, calls `resolverName(effectName)`, and invokes the returned attacher as `(nil, control, sampleRate)` to produce an `sf.SoundSource.EffectProcessor`.
- **Mixer buffers and GC:** The mixer reuses the input and output sample tables. Once the isolated state's heap grows past its collection threshold, the mixer runs at most one incremental garbage-collection step per successfully processed block after copying the output; reuse working buffers across blocks and keep `__gc` finalizers short because they can run on the mixer thread during that step.
- **Control and errors:** The isolated control exposes `isCancelled()`, `beginTail()` and `finishTail()` and cannot attach another processor. Module loading, resolver and processor-creation errors propagate synchronously without falling back to unprocessed audio; later audio-callback errors propagate during Manager updates.
- **Search paths and isolation:** The isolated state inherits the module search path captured when `AudioManager` initialises, so configure extra search paths before loading `GlobalCore`. Main-state closures and objects do not transfer to the audio state. See [default gameplay audio](<../../../Default Gameplay/Resources Audio Video and Effects.md#audio>) for supplied presets, playback lifetime and cancellation rules.

## FontManager

Loads and queries cached `sf.Font` resources. For each font in `Assets.ldpak`, `FontManager` and any text configurations that specify its path share one in-memory copy of the original font bytes. The runtime releases those bytes when the last reference is gone. Loose fonts, including user-data overrides, load from a stream.

### Functions and events

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `load` | `filePath: string` | `sf.Font` | Static. |
| `getFont` | `fontName: string` | `sf.Font` | Static. |
| `getFontFilename` | `fontName: string` | `string` | Static. |
| `getFontList` | — | `string[]` | Static. |
| `getFontFilenameList` | — | `string[]` | Static. |
| `hasFont` | `fontName: string` | `bool` | Static. |
| `getMemory` | — | `int` | Static. Estimates memory use in bytes. Counts each shared archive font buffer once and excludes GPU memory for glyph textures. |

## ShaderManager

Loads pre-prepared shader programs. Finish [shader preparation](<../Engine/Maps and Materials.md#shader-preparation-in-mrb>) before calling these methods, and register any non-default stage combinations in that request; load methods do not translate or compile missing programs during rendering.

### Functions and events

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `load` | `shaderPath: string`, `shaderType: sf.Shader.Type = nil` | `sf.Shader` | Static. |
| `loadFull` | `vertPath: string`, `fragPath: string` | `sf.Shader` | Static. |
| `loadFullShaderWithGeo` | `vertPath: string`, `geoPath: string`, `fragPath: string` | `sf.Shader` | Static. |
| `getMemory` | — | `int` | Static. |

## TextureManager

Loads textures synchronously (`load`) or asynchronously (`request`, `requestAutoTile`). An asynchronous request immediately returns a `TextureLoadRequest`. Background tasks read the asset, decompress archived data and decode the image. For autotiles they also assemble each animation frame's atlas pages from the decoded pixels. The System frame loop uploads the source image and each atlas page to the GPU.

> **Important:** Requesting a texture does not make it drawable immediately. Poll the handle from later updates rather than spinning in a loop that blocks the frame.

### Functions and events

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `load` | `filePath: string`, `sRGB: bool = false`, `area: sf.IntRect = nil`, `smooth: bool = false` | `sf.Texture` | Static. |
| `request` | `filePath: string`, `sRGB: bool = false`, `area: sf.IntRect = nil`, `smooth: bool = false`, `priority: int = 0` | `GlobalCore.TextureLoadRequest` | Static. Lua only (`metadata = false`). |
| `requestAutoTile` | `filePath: string`, `priority: int = 0` | `GlobalCore.TextureLoadRequest` | Static. Lua only (`metadata = false`). Prepares an RPG Maker XP autotile source and all its animation-frame atlas pages. |
| `getPath` | `texture: sf.Texture` | `string \| nil` | Static. Lua only (`metadata = false`). |
| `getMemory` | — | `int` | Static. |

Cache and lookup rules:

- **`getPath(texture)`:** Finds the exact texture instance in the current cache and returns its original resource path without reading files or retaining the texture. Textures created outside the manager or evicted by cache clearing return `nil`. The path does not encode `area`, `sRGB` or `smooth` load options.
- **Cache sharing:** `load` and `request` share the same cache and in-flight work, keyed by exact path, `sRGB`, `area` and `smooth` (priority does not participate). `requestAutoTile` uses a separate cache entry for that path (`sRGB = false`, `smooth = false`, full image), so repeated autotile requests share decoding, upload and atlas preparation without colliding with ordinary texture loads. Repeated requests for the same entry return independent subscription handles.
- **Ready and retry semantics:** Cache hits start Ready immediately. Synchronous `load` can complete a matching pending request without waiting for another frame, allowing use before the System frame loop begins. Failed results are not cached, so subsequent requests retry the load.

### TextureLoadRequest

Both request methods return this handle. It retains its ready texture until cancelled or released without invalidating other holders. The manager keeps weak texture references on ordinary platforms and strong references on iOS until the cache is cleared.

A `requestAutoTile` handle becomes Ready after the full source texture and every animation page have uploaded successfully. Pass the texture returned by `getTexture()` to `TileLayer` so layers and world regions sharing that resource reuse its prepared pages. An image smaller than the `3×4`-cell source layout fails the request.

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `getStatus` | — | `string` | Lua only. Returns read-only constants `TextureLoadRequest.PENDING` (`"pending"`), `READY` (`"ready"`), `FAILED` (`"failed"`) or `CANCELLED` (`"cancelled"`). Never waits or raises stored load errors. |
| `getTexture` | — | `sf.Texture` | Lua only. Returns the ready texture, raises the stored load error on Failed, or raises a state error on Pending/Cancelled. Never waits. |
| `resolve` | — | `sf.Texture` | Lua only. Waits for completion and returns the texture. For an autotile, a background task prepares the pixels and the caller uploads them. Raises the stored error on Failed or a state error on Cancelled. |
| `setPriority` | `priority: int` | — | Lua only. Updates this pending subscription's integer priority (larger runs first; request order breaks ties). Completed, failed and cancelled handles are unchanged. |
| `cancel` | — | — | Lua only. Releases this subscription and marks the handle Cancelled (including after Ready or Failed). Safe to repeat; textures already obtained stay valid. |

These methods and constants are Lua-only and do not create Blueprint nodes. A `TextureLoadRequest` is not an `Engine.AsyncOperation` and cannot be passed to `asyncio.await`. Poll its state from normal updates and call `getTexture()` on Ready or Failed so required-resource errors propagate.

Scheduling, cancellation and budget behaviour:

- **Shared subscriptions:** The highest priority among pending subscriptions governs shared work. Cancelling or releasing one handle leaves other subscribers active; when the last subscriber leaves, queued work cancels and in-flight results are discarded (already-running decodes or uploads are not interrupted). Runtime shutdown cancels outstanding requests and joins decoding workers before closing the graphics context.
- Decoding workers start on demand up to the [process's file-read limit](<../../../../Getting Started/Ludork Lua Advanced.md#cooperative-tasks-and-file-batches>). On native hosts, a worker takes a [background CPU slot](<../../../../Native C++ Development/Build and Module Layout.md#system-composition-threading-and-cellsize>) before selecting the highest-priority eligible texture. At 64 MiB of pixel data awaiting upload, new background decodes pause while in-flight work finishes. Calling `resolve` on a queued autotile gives that job precedence and lets it run once a worker is free, including above the backlog threshold. The backlog includes each full decoded source image, even when `area` selects a smaller region, plus every assembled autotile page still waiting for upload. Each upload removes its own pixels from that count. In-flight decoding and temporary buffers can use additional memory.
- Each System frame uploads at most two textures. A source texture and an individual atlas page each count as one upload. The frame may start the second upload while less than 1 ms has elapsed and the combined uploads fit within 8 MiB. The first upload may exceed 8 MiB, and every upload runs to completion. Uploads pause while a mobile app is suspended.
