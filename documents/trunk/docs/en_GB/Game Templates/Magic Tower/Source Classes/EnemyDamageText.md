# Source.MapActors.EnemyDamageText

`EnemyDamageText` is the child Actor that displays an Enemy's predicted damage readout on the map when the Player holds the required Item.

**Metadata source:** `Scripts/Source/MapActors/EnemyDamageText_meta.lua`

## EnemyDamageText

**Inherits:** `Engine.Actor`

Read the shared level from `EnemyDamageText.EnemyDamageHintLevel`. To change it at runtime, call `EnemyDamageText.SetEnemyDamageHintLevel(level)` with a value from `Enums.DamageHintLevel`. Assigning the field directly does not notify active readouts. See [Gameplay configuration](<../Gameplay Configuration and Saves.md#shared-gameplay-configuration>) for the available levels and startup settings.

The readout subscribes to changes when it is created and when the enemy wakes. If its layer and the layers of its ancestors are visible, it prepares predicted damage and the critical value immediately, even if a transfer pauses normal updates. Otherwise it defers the refresh until just before the first draw after those layers become visible again.

Changes to the Player, inventory, combat attributes, parent, visibility, texture rectangle size, render scale or hint level trigger a [refresh before drawing](<../../../Lua and Blueprint Scripting/Global and Core Modules/Global APIs/GameMap.md#map-change-notifications>). Each affected readout refreshes once using the latest values. If one refresh fails, the others continue and the map retries that readout on the next draw.

When overriding lifecycle events, call the parent implementation to keep subscriptions in sync. Magic Tower’s `MapSession:releaseMap(gameMap)` calls `EnemyDamageUpdates.ReleaseMap(gameMap)` to detach the map’s readouts. Detaching the last readout cancels the pending refresh for that map.

### Properties

While the readout is active, assign complete values to `requiredItemID` and `damageTextOffset`. Assigning `nil` to either field raises an error.

| Field | Type | Default | Notes |
|---|---|---|---|
| `tickable` | `bool` | `false` | The readout updates on changes. A subclass that implements `onTick`, `onLateTick` or `onFixedTick` must explicitly set `tickable = true` to receive those events. |
| `collisionEnabled` | `bool` | `false` | — |
| `requiredItemID` | `string` | `"EnemyBook"` | Choose an `Enums.GeneralData.Item` key. Assigning a new key updates the visibility check before drawing. |
| `textConfig` | `string` | `"Enemy/DamageReadout"` | Text configuration key for the damage readout. |
| `damageTextOffset` | `sf.Vector2f` | `sf.Vector2f.new(0, 0)` | Changing `x` or `y` in place does not send a notification. Assigning zero offset restores the attachment position. |

### Functions and events

Events omit the implicit `self` receiver (`Source.MapActors.EnemyDamageText`).

| Method | Parameters | Returns | Notes |
|---|---|---|---|
| `onCreate` | — | — | Subscribe to changes and prepare the initial readout immediately when its layers are visible, or defer until they become visible. |
| `onWorldWake` | `elapsedSeconds: float` | — | Resume subscriptions and refresh immediately when its layers are visible, or defer until they become visible, as the enemy wakes in a composite world. |
| `onWorldSleep` | — | — | Suspend change notifications until the next wake. |
| `onDestroy` | — | — | Release subscriptions. |
