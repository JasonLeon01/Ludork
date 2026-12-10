# GlobalFunctions.Mota

`GlobalFunctions.Mota` supplies Magic Tower nodes for the handbook, floors, teleportation, shops, tutorials, player naming and the game over scene.

**Metadata source:** `Scripts/GlobalFunctions/Mota_meta.lua`

## Mota

### Functions and events

| Function | Parameters | Returns | Notes |
|---|---|---|---|
| `OpenMonsterBook` | — | — | Opens the monster handbook window on the active `SceneMap`. |
| `OpenFloorTeleporter` | — | — | Opens the floor-teleporter window on the active `SceneMap`. |
| `GetCurrentRegion` | — | `region: string` | Pure. Returns the active region identifier. |
| `SetCurrentRegion` | `region: string` | — | Sets the active region identifier on the current `GameInstance`. |
| `CenterSymmetricTeleport` | — | `int` | Execution branches: `Success` (`0`), `Failed` (`1`). Attempts a centre-symmetric teleport on the current map. |
| `GoUpstairsSamePos` | — | `int` | Execution branches: `Success` (`0`), `Failed` (`1`). Teleports one floor up at the same map tile. |
| `GoDownstairsSamePos` | — | `int` | Execution branches: `Success` (`0`), `Failed` (`1`). Teleports one floor down at the same map tile. |
| `GameOver` | — | — | Triggers the Game Over sequence. |
| `ShowTutorial` | `key: string` | `Engine.AsyncOperation` | Latent. Branch: `Finished` (`true`). Displays the configured tutorial for `key`. |
| `RecordTelepoint` | `mapPath: string = ""`, `x: int = 0`, `y: int = 0`, `tag: string = ""` | — | Records a floor-teleporter destination on `mapPath`. |
| `OpenPlayerName` | — | `Engine.AsyncOperation` | Latent. Branch: `Closed` (`true`). Opens the player rename window. |
| `OpenShop` | `items: string[] = {}`, `canSell: bool = true`, `actor: Engine.Actor = nil` | `Engine.AsyncOperation` | Latent. Branch: `Closed` (`true`). Opens an item shop window. |
| `OpenAttrShop` | `actor: Engine.Actor`, `shopName: string = ""`, `shopDescription: string = ""`, `abilities: any = {}`, `price: any = 0`, `priceIncrement: int = 1`, `moneyName: string = "GOLD"` | `Engine.AsyncOperation` | Latent. Branch: `Closed` (`true`). Opens an attribute shop window for `actor`. |
| `OpenAttrShopByTag` | `actorTag: string = ""`, `shopName: string = ""`, `shopDescription: string = ""`, `abilities: any = {}`, `price: any = 0`, `priceIncrement: int = 1`, `moneyName: string = "GOLD"` | `Engine.AsyncOperation` | Latent. Branch: `Closed` (`true`). Opens an attribute shop window for the Actor matching `actorTag`. |

### Shop Actors

`OpenShop(items, canSell, actor?)` uses its optional Actor to identify a shop visit. When omitted in a Blueprint, it uses the current graph owner if that owner is an Actor. Direct Lua callers supply the shop Actor as the third argument to record the opening. `OpenAttrShop` uses its `actor` argument, and `OpenAttrShopByTag` resolves that Actor on the current map. An Actor without a map identity does not create a record. These nodes complete with `Closed`; see [Visited shops](<../Default Gameplay/Windows Menus Input and Controls.md#visited-shops>) for recording and remote-access behaviour.

Closing a shop completes its operation with `true` after the closing animation. Reopening a shop replaces its operation.

### OpenMonsterBook

`OpenMonsterBook()` opens the current-map monster handbook when the player owns it and the scene allows an overlay to open.

### Tutorials

`ShowTutorial(key)` displays the configured guide and completes with `true` after confirmation. Pending requests for the same key share an operation, even if the key has already been recorded; otherwise, recorded keys complete immediately. Different keys queue in order, and unknown keys raise an error.

When a request reaches the front of the queue, empty localised text (`""`) skips presentation and recording and completes through `Finished`. Recording rules are described under [Saves](<../Default Gameplay/Runtime Data Configuration and Saves.md#saves>).

Blueprints choose tutorial keys and their order; see [Map introduction](<../Default Gameplay/Windows Menus Input and Controls.md#map-introduction>) for the `Map_01` configuration.

### OpenPlayerName

`OpenPlayerName()` opens the rename window of the primary Player. `Closed` resumes after the closing animation, whether the rename is confirmed or cancelled. Repeated requests while the window is open share one operation.
