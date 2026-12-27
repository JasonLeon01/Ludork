# Bullet Hell

Choose **Bullet Hell** (`STG`) when [creating a project](<../Getting Started/Project Templates.md>) to start with **Starfall**, a two-stage vertical shooter. Each stage, Nightfall and Daybreak, runs through two enemy waves followed by a boss fight framed by opening and closing dialogue. The camera stays locked during each fight; once a wave is clear and the upward arrow appears, fly up to scroll into the next area. You can dodge freely within the visible screen, but the camera never scrolls back.

## Flying and collecting upgrades

Move with **WASD**, a gamepad's left stick or its directional pad. On touch devices (mobile and touch browsers), hold and drag the character directly or use the lower-left analogue stick supplied by the HUD. Packaging with [**Enable Virtual Joystick**](<../Editor User Guide/Run Debug and Package.md#packaging>) hides the HUD stick and uses Ludork's [built-in four-direction stick](<../Lua and Blueprint Scripting/Default Gameplay/Windows Menus Input and Controls.md#virtual-joystick>) in the map scene. Press **Enter**, **Space** or gamepad **A** — or click or tap — to advance dialogue and confirm the result screen.

On WebGL, losing focus stops player movement while automatic fire, enemies and projectiles keep running, so you can still lose lives in a background tab; open the Save/Load window to pause combat before switching away.

Fire is automatic. Approaching within 96 logical pixels of a falling gold pickup draws it in, granting either two parallel shots (`twin`) or a three-way spread (`fan`). Each pickup replaces the current weapon for 60 seconds of active play before single fire resumes. The clock beside the hearts shows the remaining duration, its gold ring shrinking as the hand sweeps clockwise; it pauses during dialogue and in the Save/Load window, resets on each pickup and disappears when the upgrade expires.

Each stage begins with six filled hearts — one per life — which turn into outlines as lives are lost. Contact with an enemy or a hostile projectile costs one life and grants 1.6 seconds of invulnerability. Unlike ordinary bullets, the large pink orbs stay active and hazardous even after stopping. Clearing Nightfall carries your score, active weapon and remaining upgrade time into Daybreak, while restoring all lives. Losing your last life — or finishing Daybreak when server integration is disabled — shows the result screen; confirm to return to the title.

When the [online leaderboard](<Overview.md#online-leaderboards>) is enabled, the title menu adds **Leaderboard** immediately below **Continue**, and clearing the final stage (Daybreak) opens the leaderboard window to ask whether to submit your cumulative score before returning to the title (skipping submission is selected by default). Losing your last life never offers to submit a score.

**F5** opens Save and **L** opens Load. A save acts as a stage checkpoint: loading restarts the saved map from its first wave with full lives, zero score and single fire.

## Editing a stage

Open `Scripts/Source/Configs/Stages.lua`. Each key in `maps` is a path relative to `Data/Maps`, including `.json`. The `waves` array lists formations from the bottom of the map upwards; each formation spans one 640 × 480 screen (20 × 15 cells of 32 pixels), so a map's height must be exactly 15 rows per wave. The two sample maps have three formations each and measure 20 × 45 cells. Impassable tiles act as solid obstacles that block player movement and both player and enemy projectiles across their pixel area; keep the starting position and the path into the next screen clear.

For [sprite instances](<../Lua and Blueprint Scripting/Global and Core Modules/Core Modules/Engine/Gameplay Types.md#instancedspritecomponent>), movement tests the cells covered by a 14 × 14 logical pixel square centred on the player. The default Player has `collisionEnabled = false` and can fly through instances. Enable collision on both the Player and the host to block movement. `onInstanceCollision` fires when the player starts pushing against an instance, and `onInstanceOverlap` fires on entry. Holding contact does not repeat the event. Projectiles keep their own collision rules.

If an instance callback teleports the Player, the current movement step stops and the next update starts at the new position. Hiding, destroying, replacing or removing the Player from the map also stops the remaining steps for that Player. No further contacts are dispatched at the old position.

Every regular formation holds one or more spawns, with `x` and `y` giving the enemy's centre in logical pixels from that screen's top-left corner (Y increases downwards). To add a `Scout` that drops `twin`, insert this entry:

```lua
{ enemy = Enemy.Scout, x = 320, y = 116, drop = twin },
```

Set `drop` to `twin` or `fan`, or omit it for no pickup. Each weapon's `lanes` list defines `{ offset, angle }` entries for horizontal muzzle offset in pixels and shot angle in degrees from straight up (positive angles point right); upgrade weapons also set `bonus` to their pickup texture. The same file exports `powerSeconds` and `lives` to configure upgrade duration and starting lives, and the HUD heart row and clock read those values automatically.

The final formation must contain exactly one enemy, which acts as the boss: arriving triggers `intro` and defeating it triggers `outro`. Each dialogue line uses `speaker` and `text` keys from `Data/Locale/Locale.xlsx`. Set `nextMap` to the next stage's key in `maps`, or omit it to end the game after `outro`.

## Reusing enemies and volleys

Edit the `Enemy` and `Volley` [General Data](<../Editor User Guide/General Data and Text Config.md>) tables, then run **Export** to regenerate the `Enums.GeneralData.*` keys used by Lua.

| Table | Fields |
|---|---|
| `Enemy` | `sheet` and the zero-based `row` select a two-frame strip of 32 × 32 sprites. `scale` scales both the sprite and hit circle. `hp` sets hits to defeat, `points` sets the score reward and `sway` sets horizontal travel to either side of the spawn point in pixels. Firing patterns listed in `volleys` run independently. |
| `Volley` | `texture` and `radius` set the bullet image and collision radius in pixels. Every `interval` seconds the enemy fires `count` shots at `speed` pixels per second, separated by `gap` degrees. `aim` centres the pattern on the player when enabled and straight downwards otherwise, and `turn` adds rotation in degrees after each volley. |

For a full ring, set `gap` to `360 / count`. Keep `interval` positive and ensure either `speed` or `travel` is positive so shots always expire. Setting `travel` to `0` keeps bullets moving until they hit an obstacle, the player or the screen edge; a positive `travel` stops them after that many seconds and leaves them active for `hold` seconds (projectiles with `hold > 0` remain after touching the player). For example, `Trap` travels for 1.25 seconds and lingers for 3.2 seconds; assigning it alongside `Spiral` combines stationary hazards with a rotating ring.

## Scripts, effects and HUD

`Source.Scenes.SceneMap` extends `Source.Scenes.MapSceneBase` (`Scripts/Source/Scenes/SceneMap.lua`). Under `Scripts/Source/Stg`, `Flight.lua` runs wave progression, encounters and dialogue, `Movement.lua` handles input and tile collisions, and `Projectiles.lua` drives shots, pickups and hit sparks through `Engine.ParticleSystem`. The Player Blueprint (`Data/Blueprints/Players/BP_Player.json`) uses the [Common Particle](<../Editor User Guide/Common Particles.md>) effect `Stardust` for its trail. `Flight.lua` looks up the emitter by the component name `Stardust` to adjust `Intensity`. If you rename it, change the lookup in the script too.

While a weapon upgrade is active, `Flight.lua` sets the trail’s shared `Intensity` parameter to `1.3` for both emission and size. It applies the current bonus on map entry and resets the multiplier to `1` when the bonus expires.

Edit the hearts, upgrade clock, score, boss health bar, advance prompt and dialogue panel in `Data/UI/Starfall.json` (and the touch analogue stick in `Data/UI/VirtualJoystick.json`), then run **Export** to update the generated UI Views. The HUD's Controller is `Source.Scenes.SceneMap.HUD.Controller`. The leaderboard window and its entry rows live in `Data/UI/WindowLeaderboard.json` and `Data/UI/Parts/WindowLeaderboard/Entry.json`, driven by `Source.Windows.WindowLeaderboard`.
