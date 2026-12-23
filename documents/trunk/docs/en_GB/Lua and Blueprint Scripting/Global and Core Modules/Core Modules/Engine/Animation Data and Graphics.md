# Engine: Animation Data and Graphics

This page documents `Engine` graphics helpers, incremental animation compression (`AnimationCompressionRequest`), animation data records (`AnimationKeyFrame` through `AnimationData`) and rendering primitives (`RectBase`, `TileLayerGraphics`). Instance method tables omit the implicit `self` receiver exposed as the first Blueprint target pin; free functions take no receiver.

## Module graphics functions

| Function | Parameters | Returns | Notes |
|---|---|---|---|
| `BuildPixelGridVertices` | `origin: sf.Vector2f`, `size: sf.Vector2u` | `sf.VertexArray` | Lua only (no Blueprint node). Builds six triangle vertices per pixel using that pixel's centre texture coordinate. Zero-sized input returns an empty triangle array; vertex-count overflow raises an error. |
| `compressAnimation` | `source: Engine.AnimationSourceData \| nil`, `imageFormat: string = "png"` | `Engine.AnimationData` | Renders the animation using the complete asset paths in `source.assets`, encoding frames in parallel on native platforms. A `nil` or empty `source` produces no frames; otherwise the returned sequence includes every frame through the end of the last visual or audio segment. |
| `getAnimationCacheFingerprint` | `sourcePath: string`, `frameAssets: string[]` | `string` | Lua only (no Blueprint node). Returns a SHA-256 hex fingerprint over the resolved definition bytes, the default PNG cache format and the paths and effective contents of the supplied frame images. Pass the definition file path and full `/Game/Assets/...` image paths; path order and duplicates do not change the result. Input read errors propagate to the caller. |

## AnimationCompressionRequest

`Engine.AnimationCompressionRequest` compresses an `Engine.AnimationSourceData` incrementally across frames so loading screens stay responsive. It accepts the same inputs and defaults as `Engine.compressAnimation` and is Lua-only (`metadata = false`, no Blueprint nodes).

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `new` | `source: Engine.AnimationSourceData \| nil`, `imageFormat: string = "png"` | `Engine.AnimationCompressionRequest` | Static. Lua only. Starts a compression request with the same source and format semantics as `compressAnimation`. |
| `step` | `milliseconds: number` | `bool` | Lua only. Call on the game thread with a positive, finite time budget. Advances frame measurement, GPU capture and encoding: native platforms encode in the background, whereas WebGL encodes frames synchronously while time remains (a single GPU capture or WebGL frame encode may exceed the budget). Returns `false` while work remains pending and `true` once ready. |
| `takeResult` | — | `Engine.AnimationData` | Lua only. Consumes and returns the completed `AnimationData` once, closing the request. Raises an error if compression is incomplete or the request is already closed. |
| `cancel` | — | — | Lua only. Cancels pending encoding tasks, discards any partial or completed result and closes the request (safe to call repeatedly). |

Compression failures propagate from `step` or `takeResult`, and subsequent `step` calls on a closed request raise an error.

## AnimationKeyFrame

Defines one keyframe's timestamp and transform values inside an `AnimationSegment`.

### Properties

| Field | Type | Default | Notes |
|---|---|---|---|
| `time` | `float` | `0` | — |
| `position` | `float[]` | — | — |
| `rotation` | `float` | `0` | — |
| `scale` | `float[]` | — | — |

## AnimationSegment

Represents one timed visual or audio segment on an `AnimationTimeline`.

### Properties

| Field | Type | Default | Notes |
|---|---|---|---|
| `type` | `string` | `"frame"` | — |
| `asset` | `int` | `-1` | — |
| `startFrame` | `Engine.AnimationKeyFrame` | — | — |
| `endFrame` | `Engine.AnimationKeyFrame` | — | — |
| `flipX` | `bool` | `false` | — |
| `originalDuration` | `float` | — | — |

## AnimationTimeline

Holds an ordered list of `AnimationSegment` entries forming one timeline track.

### Properties

| Field | Type | Default | Notes |
|---|---|---|---|
| `timeSegments` | `Engine.AnimationSegment[]` | — | — |

## AnimationTimeTag

Marks a named time in seconds from the start of a frame animation or common particle effect.

### Properties

| Field | Type | Default | Notes |
|---|---|---|---|
| `tag` | `string` | — | — |
| `time` | `float` | `0` | — |

## AnimationSourceData

Uncompressed authored animation record consumed by `Engine.compressAnimation` and `Engine.AnimationCompressionRequest`. Non-empty `assets` entries and the resulting `AnimationSoundEntry.asset` values use complete `/Game/Assets/...` paths with exact case.

### Properties

| Field | Type | Default | Notes |
|---|---|---|---|
| `type` | `string` | — | — |
| `name` | `string` | — | — |
| `frameRate` | `int` | `0` | — |
| `frameCount` | `int` | `0` | — |
| `visualFrameCount` | `int` | — | — |
| `duration` | `float` | — | — |
| `visualDuration` | `float` | — | — |
| `timeTags` | `Engine.AnimationTimeTag[]` | — | — |
| `timeLines` | `Engine.AnimationTimeline[]` | — | — |
| `assets` | `string[]` | — | — |

## AnimationSoundEntry

Describes a frame-bound sound cue embedded in compressed `AnimationData`.

### Properties

| Field | Type | Default | Notes |
|---|---|---|---|
| `asset` | `string` | — | Complete `/Game/Assets/...` path. |
| `startFrame` | `int` | `0` | — |
| `endFrame` | `int` | `0` | — |
| `originalDuration` | `float` | — | — |
| `stopAtEndFrame` | `bool` | — | — |

## AnimationData

Compressed runtime animation record played by `Engine.AnimSprite` and `GlobalCore.Animation`.

### Properties

| Field | Type | Default | Notes |
|---|---|---|---|
| `type` | `string` | `"compressedAnimation"` | — |
| `name` | `string` | — | — |
| `frameRate` | `int` | `30` | — |
| `frameCount` | `int` | `0` | — |
| `visualFrameCount` | `int` | — | — |
| `duration` | `float` | — | — |
| `visualDuration` | `float` | — | — |
| `timeTags` | `Engine.AnimationTimeTag[]` | — | — |
| `frameEncoding` | `string` | `"base64"` | The default wraps each image file in Base64. Use `"binary"` for the raw image bytes returned by `C_CompressAnimation`. |
| `frames` | `any[]` | — | Each entry is an image string in the selected encoding or an `sf.Image` object. |
| `sounds` | `Engine.AnimationSoundEntry[]` | — | — |

## RectBase

Base rendering helper for nine-slice bordered rectangles drawn with a window skin.

### Functions and events

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `render` | `dst: sf.RenderTexture`, `edge: sf.RenderTexture`, `edgeSprite: sf.Sprite`, `backSprite: sf.Sprite`, `cachedCorners: sf.Texture[]`, `cachedEdges: sf.Texture[]`, `renderStates: sf.RenderStates` | — | — |

## TileLayerGraphics

Base graphical and cell-query interface for map tile layers, inherited by `Engine.TileLayer`.

### Functions and events

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `setTileColor` | `x: int`, `y: int`, `color: sf.Color` | — | — |
| `resetTileColor` | `x: int`, `y: int` | — | — |
| `floodFillTransparent` | `startX: int`, `startY: int`, `color: sf.Color` | `sf.Vector2i[]` | — |
| `get` | `position: sf.Vector2i` | `int` | Pure. |
| `getAutoTileAt` | `position: sf.Vector2i` | `Engine.AutoTile` | Pure. |
| `isPassable` | `position: sf.Vector2i` | `bool` | Pure. |
| `getMaterial` | `position: sf.Vector2i` | `string?` | Pure. |
| `updateAutoTileAnimation` | `deltaTime: float`, `frameInterval: float` | — | — |
