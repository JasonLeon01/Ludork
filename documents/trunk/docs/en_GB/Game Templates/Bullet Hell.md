# Bullet Hell

Choose **Bullet Hell** (`STG`) when [creating a project](<../Getting Started/Project Templates.md>) to start with **Starfall**, a vertical shooter. In each of its two stages, Nightfall and Daybreak, clear two waves, meet the boss, fight it and hear its final lines. The camera locks during each fight. When the upward arrow appears, fly up to reveal the next area. You can dodge in any direction inside the visible area, but the camera never scrolls back.

![Daybreak boss fight with a three-way shot, a ring of small bullets and larger lingering orbs](../../../images/game-templates/starfall.webp)

## Flying and collecting upgrades

Move with **WASD**, the left stick or the directional pad. On a phone or tablet, hold and drag the character or use the lower-left stick. The HUD supplies an analogue stick by default. Enabling **Virtual Joystick** when packaging switches to Ludork's four-direction stick. Press Enter, Space or gamepad A, click or tap to advance dialogue.

Fire is automatic. Approach a gold pickup within 96 logical pixels to draw it in. Twin fires two parallel shots and Spread fires in three directions. Each pickup replaces the current weapon for 60 seconds of play, then single fire resumes. The timer pauses during dialogue and in the save/load window.

Each stage starts with six lives. Contact with an enemy or a hostile projectile costs one life, followed by 1.6 seconds of protection. The large pink orbs remain dangerous after stopping. Clearing Nightfall carries the score and remaining weapon time into Daybreak. Finishing Daybreak or losing the last life shows the result. Confirm to return to the title.

**F5** opens Save and **L** opens Load. A save is a stage checkpoint. Loading starts the saved map at its first wave with full lives, zero score and single fire.

## Editing a stage

Open `Scripts/Source/Configs/Stages.lua`. Each key in `maps` is a path relative to `Data/Maps`, including `.json`. The `waves` array lists formations from the bottom of the map upwards. Each takes one 640 × 480 screen, or 20 × 15 cells of 32 pixels. Adding a wave requires another 15 rows in the map. The two sample maps are 20 × 45. Use impassable tiles for solid obstacles. They block player movement and shots across their pixel area. Keep the starting position and the path to the next screen clear.

Each formation contains one or more spawns. Positions are the enemy's centre in logical pixels from the top left of that screen, with Y increasing downwards. To add a Scout that drops Twin, insert this entry in a regular formation.

```lua
{ enemy = Enemy.Scout, x = 320, y = 116, drop = twin },
```

Omit `drop` for no pickup. Each gun's `lanes` list sets the horizontal muzzle offset in pixels and the shot angle in degrees from straight up. Positive angles point right. The same file sets `powerSeconds` and `lives`.

The last formation must contain exactly one enemy. Its arrival starts `intro` and its defeat starts `outro`. Each line uses `speaker` and `text` keys from `Data/Locale/Locale.xlsx`. Set `nextMap` to the next map's key or omit it to end the game.

## Reusing enemies and volleys

Edit the two [General Data](<../Editor User Guide/General Data and Text Config.md>) tables and run **Export** to regenerate the keys used by Lua and the UI.

| Table | Fields |
|---|---|
| `Enemy` | `sheet` and the zero-based `row` select a two-frame strip of 32 × 32 sprites. `scale` sizes the sprite and hit circle. `hp` counts hits, `points` gives the score on defeat and `sway` sets horizontal travel to either side in pixels. The firing patterns in `volleys` run independently. |
| `Volley` | `texture` and `radius` set the image and hit circle. Every `interval` seconds the enemy fires `count` shots at `speed` pixels per second, separated by `gap` degrees. `aim` centres the pattern on the player when enabled and downwards otherwise. `turn` adds rotation in degrees after each volley. |

For a ring, set `gap` to 360 divided by `count`. A `travel` value of zero keeps bullets moving until they collide or leave the screen. A positive value stops them after that many seconds. They then persist for `hold` seconds. For example, `Trap` travels for 1.25 seconds and stays for 3.2 seconds. Assign it alongside `Spiral` to combine stationary hazards with a rotating ring.

`Source.Scenes.SceneMap` extends the shared map scene. Under `Scripts/Source/Stg`, `Flight.lua` runs encounters, `Movement.lua` handles input and tile collisions, and `Projectiles.lua` uses `Engine.ParticleSystem` for shots, pickups and hit sparks. The Player Blueprint uses the [Common Particle](<../Editor User Guide/Common Particles.md>) effect `Stardust` for its trail. Edit the counters, boss bar and dialogue in `Data/UI/Starfall.json`. Its Controller is `Source.Scenes.SceneMap.HUD.Controller`.
