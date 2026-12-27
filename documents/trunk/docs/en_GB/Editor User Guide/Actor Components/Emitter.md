# Emitter Component

Attach a GPU Common Particle effect — such as flames, auras or sparks — directly to an Actor. Author particle tracks, textures and lifetime curves in [Common Particles](<../Common Particles.md>).

Each `Engine.EmitterComponent` has its own playback state, even when two emitters use the same particle resource. For UI layouts use [Engine.EmitterView](<../UI Controls in the Palette.md#engineemitterview>) instead.

## Configuration

1. Create and preview a Common Particle asset under `Data/Particles`.
2. In the [component list](<Overview.md#configuration>), add or select **Emitter Component**.
3. Choose `resource` from the live `Enums.Particle` string enum (extensionless key such as `Combat/Hit`; empty disables the effect).
4. Set `anchor` to a normalised point within the Actor's local bounds (default `[0.5, 0.5]`) and tune `offset`, `rotation` and `scale` relative to the Actor.
5. Leave `beforeActor` set to `false` to draw particle colours immediately after the owner, or set it to `true` to draw them immediately before. Ordinary maps and composite worlds preserve Actor-list and layer order without Y sorting; `sortOrder` orders tracks only within this emitter, and neither setting limits [screen distortion](<../Common Particles.md#screen-distortion>). Emitters on the same side of the Actor draw in component order.
6. Save the Blueprint or map.

For a moving Actor, use a [trail](<../Common Particles.md#ribbons-and-trails>) to trace the transformed origin. Sound events play at the emitter’s current map position when triggered.

**API reference:** [EmitterComponent](<../../Lua and Blueprint Scripting/Global and Core Modules/Core Modules/Engine/Time Rendering and Particles.md#emittercomponent>)
