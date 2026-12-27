# GlobalFunctions Lua API

`GlobalFunctions` exposes native free functions organised into the `Components`, `Manager`, `NodeGraph` and `UI` group tables. All functions on this page are Lua-only static helpers with no `self` receiver and do not create Blueprint nodes (`Scripts/GlobalFunctions_meta.lua` is empty).

Declarations live in `Scripts/stub/GlobalFunctions.d.lua` and `Engine/Source/GlobalFunctions/include/GlobalFunctions`. Each grouped function exists only on its group table. Lua Blueprint function modules under `Scripts/GlobalFunctions` (such as `require("GlobalFunctions.Math")`) load separately and are not members of this native root table.

## Loading

See [Lua Runtime and Modules](<../../Lua Runtime and Modules.md#entry-and-module-order>) for module loading order.

## Components

Look up one component with [`actor:findComponentByName(name)`](<Engine/Gameplay Types.md#component>). Iterate over `actor.components` to read the live components in order. For a preview without a live Actor, inspect the class definitions below.

| Function | Parameters | Returns | Notes |
|---|---|---|---|
| `getComponentDefinitions` | `classType: any`, `includeAttributes: bool = true` | `any[]` | Pass an Actor class for an ordered snapshot of inherited and local definitions, without creating an Actor. Each entry contains `name`, `type` and the configured `attrs` after Blueprint overrides. Pass `false` as the second argument to omit `attrs`. |

In Lua, load `local cjson = require("cjson")`. An omitted member is absent from `attrs`. A member explicitly cleared with a supported null value remains present as `cjson.null`. In a list, use `n` for the length and expect `nil` at a null index. Compiled Blueprint chunks receive `Runtime` as a local variable.

## Manager

Convenience wrappers around the native audio, font, texture and shader resource managers.

| Function | Parameters | Returns | Notes |
|---|---|---|---|
| `getSoundBuffer` | `filePath: string` | `sf.SoundBuffer` | Requires a complete `/Game/Assets/...` logical path. |
| `playSE` | `filename: string`, `filter: Engine.SoundFilter = nil` | `sf.Sound` | Category-relative path. |
| `playVoice` | `filename: string`, `filter: Engine.SoundFilter = nil`, `refActor: sf.Transformable = nil`, `minDistance: float = 64` | `sf.Sound` | Category-relative path. |
| `playMusic` | `musicType: string`, `filename: string`, `filter: Engine.MusicFilter = nil` | `sf.Music` | Category-relative path. |
| `stopSound` | — | — | — |
| `stopVoice` | — | — | — |
| `stopMusic` | `musicType: string` | — | — |
| `loadFont` | `filename: string` | `sf.Font` | Category-relative path. |
| `getFont` | `fontName: string` | `sf.Font` | — |
| `getFontFilename` | `fontName: string` | `string` | — |
| `getFontList` | — | `string[]` | — |
| `getFontFilenameList` | — | `string[]` | — |
| `hasFont` | `fontName: string` | `bool` | — |
| `loadTexture` | `subFolder: string`, `filename: string`, `sRGB: bool = false`, `area: sf.IntRect = nil`, `smooth: bool = false` | `sf.Texture` | Category-relative path. |
| `loadBlock` | `filename: string`, `sRGB: bool = false`, `area: sf.IntRect = nil`, `smooth: bool = false` | `sf.Texture` | Category-relative path. |
| `loadCharacter` | `filename: string`, `sRGB: bool = false`, `area: sf.IntRect = nil`, `smooth: bool = false` | `sf.Texture` | Category-relative path. |
| `loadSystem` | `filename: string`, `sRGB: bool = false`, `area: sf.IntRect = nil`, `smooth: bool = false` | `sf.Texture` | Category-relative path. |
| `loadTileset` | `filename: string`, `sRGB: bool = false`, `area: sf.IntRect = nil`, `smooth: bool = false` | `sf.Texture` | Category-relative path. |
| `loadAutotile` | `filename: string`, `sRGB: bool = false`, `area: sf.IntRect = nil`, `smooth: bool = false` | `sf.Texture` | Category-relative path. |
| `loadFog` | `filename: string`, `sRGB: bool = false`, `area: sf.IntRect = nil`, `smooth: bool = false` | `sf.Texture` | Category-relative path. |
| `loadTransition` | `filename: string`, `sRGB: bool = false`, `area: sf.IntRect = nil`, `smooth: bool = false` | `sf.Texture` | Category-relative path. |
| `loadShader` | `shaderPath: string`, `shaderType: sf.Shader.Type = nil` | `sf.Shader` | Category-relative path. |
| `loadFullShaderWithGeo` | `vertPath: string`, `geoPath: string`, `fragPath: string` | `sf.Shader` | Category-relative paths. |
| `loadGeoShader` | `vertPath: string`, `geoPath: string`, `fragPath: string` | `sf.Shader` | Category-relative paths. |

## NodeGraph

| Function | Parameters | Returns | Notes |
|---|---|---|---|
| `initLatent` | — | — | Initialises latent-node support; runtime infrastructure (`metadata = false`). |

## UI

`HexColor` is overloaded for a hexadecimal string or a packed integer. Both overloads default to `alpha = 255` when the input does not specify an alpha channel.

| Function | Parameters | Returns | Notes |
|---|---|---|---|
| `HexColor` | `value: string`, `alpha: int = 255` | `sf.Color` | String overload. |
| `HexColor` | `value: int`, `alpha: int = 255` | `sf.Color` | Packed integer overload. |
| `GetRosyBrown` | — | `sf.Color` | — |
| `GetCopper` | — | `sf.Color` | — |
| `GetSage` | — | `sf.Color` | — |
| `GetTeal` | — | `sf.Color` | — |
| `GetMutedPurple` | — | `sf.Color` | — |
| `GetTaupe` | — | `sf.Color` | — |
| `GetTerraCotta` | — | `sf.Color` | — |
| `GetOchre` | — | `sf.Color` | — |
| `GetFernGreen` | — | `sf.Color` | — |
| `GetSteelBlue` | — | `sf.Color` | — |
| `GetDimGrey` | — | `sf.Color` | — |
| `GetCharcoal` | — | `sf.Color` | — |

## Limitations

Category helpers accept only category-relative paths and prepend their `/Game/Assets/...` prefix (for example `loadCharacter("actors/Hero.png")` and `playSE("cursor.ogg")`). Stored data and `getSoundBuffer(filePath)` require complete logical paths instead. Loading failures follow the native manager contract.
