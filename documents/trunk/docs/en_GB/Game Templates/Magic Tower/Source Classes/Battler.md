# Source.Battler

`Battler` is the Lua gameplay base class of `Enemy` and `Player`. Each concrete subclass constructs a generated Attribute Set from General Data and owns an Ability System Component for attributes, abilities, effects and tags.

**Metadata source:** `Scripts/Source/Battler_meta.lua`

## Runtime state

| Field | Type | Default | Notes |
|---|---|---|---|
| `attributes` | `GlobalCore.AttributeSet` | — | Live generated Attribute Set; concrete subclasses narrow this to Enemy or Player. |
| `_abilitySystemComponent` | `GlobalCore.AbilitySystemComponent` | — | Private owner of attributes, abilities, effects and tags. |

## Runtime API

Instance methods omit the implicit `self` receiver (`Source.Battler`).

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `init` | `attributes: GlobalCore.AttributeSet` | — | Requires an Attribute Set and creates its Ability System Component. |
| `getAbilitySystemComponent` | — | `GlobalCore.AbilitySystemComponent` | Returns the live Ability System Component. |
| `getAttr` | `name: string`, `base?: bool = false` | `number` | Returns numeric Current, or Base when `base` is `true`. |
| `setAttr` | `name: string`, `value: number` | — | Sets numeric Base through the Ability System and recalculates Current. |
| `addAttr` | `name: string`, `delta: number` | — | Adds `delta` to numeric Base; negative values subtract. |
| `playAttackAnimationAt` | `scene: Source.Scenes.MapSceneBase`, `targetPosition: sf.Vector2f` | `animation: GlobalCore.Animation?`, `duration: number`, `damageTime: number` | Starts `animationKey` and `particleKey` together at the centre of the target cell. Returns the frame animation (or `nil`), the attack duration and the damage text delay, both in seconds. Two empty keys return `nil, 0, 0`. |

`duration` is the longer of the frame animation's visual duration and the [particle emission time](<../../../Lua and Blueprint Scripting/Global and Core Modules/Core Modules/GlobalCore/Map and Fog.md#gamemapbase>). `damageTime` is the earliest `dmg` tag from either effect in `[0, duration]`, or `0` if neither has a matching tag in that interval. For `Wizard`, the `WaterRing` tag at `0.26` seconds takes precedence over the `waterspread` tag at about `0.367` seconds.

An attacking Actor passes its cell centre as `sourcePosition`. Both `SwordSlash` and `Sparks` last `0.2` s for combat timing, trigger their [sound track](<../../../Editor User Guide/Common Particles.md#sound-tracks>) at time `0` and place `dmg` at 1/15 s:

- **`Skeleton` (`SwordSlash`):** Dark red `Blade` and `Glow` arcs sweep through the target while `Refraction` distorts the map behind them, with the metallic strike in `SwordSlash.wav` aligned to `dmg`.
- **Player (`Sparks`):** `Shockwave` sends one expanding ring through the map behind the sparks, and each `Burst` particle spawns one short-lived `Embers` particle on natural expiry. Disable `HitSound` in `Sparks` to mute `SparksHit.wav`. See [one-shot parameters](<../../../Lua and Blueprint Scripting/Global and Core Modules/Core Modules/GlobalCore/Map and Fog.md#gamemapbase>) for a tint and intensity example.

Use `getAttr`, `setAttr` and `addAttr` for individual numeric attributes. `addAttr` reads Base, so active modifiers stay separate. These methods enforce native validation: unknown attributes, non-finite values and generated `int` or `float` schema mismatches fail. Read other fields directly from `attributes`, and use the Ability System for batch writes, persistence, Effects and listeners.
