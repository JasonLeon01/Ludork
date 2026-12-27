# Source.MapActors.EnemyDamageText

`EnemyDamageText` is the child Actor that displays an Enemy's predicted damage readout on the map when the Player holds the required Item.

**Metadata source:** `Scripts/Source/MapActors/EnemyDamageText_meta.lua`

## EnemyDamageText

**Inherits:** `Engine.Actor`

`EnemyDamageText.EnemyDamageHintLevel` is the shared runtime setting controlled by `enemyDamageHintLevel` in [Gameplay configuration](<../Gameplay Configuration and Saves.md#shared-gameplay-configuration>), which documents its enum values, script default and application timing.

The readout follows its enemy through world streaming. It checks visibility and prepares the predicted damage and critical value before the first frame, even when a transfer pauses normal ticks.

### Properties

| Field | Type | Default | Notes |
|---|---|---|---|
| `tickable` | `bool` | `true` | — |
| `collisionEnabled` | `bool` | `false` | — |
| `requiredItemID` | `string` | `"EnemyBook"` | `Enums.GeneralData.Item` enum selector. |
| `textConfig` | `string` | `"Enemy/DamageReadout"` | Text configuration key for the damage readout. |
| `damageTextOffset` | `sf.Vector2f` | `sf.Vector2f(0, 0)` | Extra offset from the child Actor’s attachment position. A zero offset preserves the component’s `relativePosition`. |

### Functions and events

Events omit the implicit `self` receiver (`Source.MapActors.EnemyDamageText`).

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `onCreate` | — | — | Prepare the initial readout. |
| `onWorldWake` | `elapsedSeconds: float` | — | Refresh the readout as the enemy wakes in a composite world. |
| `onTick` | `deltaTime: float` | — | Check visibility and refresh changed predictions. |
