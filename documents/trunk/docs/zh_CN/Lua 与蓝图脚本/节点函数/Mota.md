# GlobalFunctions.Mota

魔塔模板中的 `GlobalFunctions.Mota` 提供怪物手册、楼层、传送、商店、新手引导、玩家改名与游戏结束场景节点。

**元数据来源**：`Scripts/GlobalFunctions/Mota_meta.lua`

## Mota

### 函数与事件

| 函数 | 参数 | 返回值 | 说明 |
|---|---|---|---|
| `OpenMonsterBook` | — | — | 在当前活动 `SceneMap` 中打开怪物手册窗口。 |
| `OpenFloorTeleporter` | — | — | 在当前活动 `SceneMap` 中打开楼层传送器窗口。 |
| `GetCurrentRegion` | — | `region: string` | 纯函数（Pure）。返回当前活动区域的标识符。 |
| `SetCurrentRegion` | `region: string` | — | 设置当前 `GameInstance` 的活动区域标识符。 |
| `CenterSymmetricTeleport` | — | `int` | 执行分支：`Success`（`0`）、`Failed`（`1`）。尝试在当前地图上执行中心对称传送。 |
| `GoUpstairsSamePos` | — | `int` | 执行分支：`Success`（`0`）、`Failed`（`1`）。在相同地图格坐标上传送至上一楼层。 |
| `GoDownstairsSamePos` | — | `int` | 执行分支：`Success`（`0`）、`Failed`（`1`）。在相同地图格坐标上传送至下一楼层。 |
| `GameOver` | — | — | 触发 Game Over 流程。 |
| `ShowTutorial` | `key: string` | `Engine.AsyncOperation` | 潜伏节点（Latent）。分支：`Finished`（`true`）。显示 `key` 对应的新手引导。 |
| `RecordTelepoint` | `mapPath: string = ""`, `x: int = 0`, `y: int = 0`, `tag: string = ""` | — | 在 `mapPath` 上记录一个楼层传送点落点。 |
| `OpenPlayerName` | — | `Engine.AsyncOperation` | 潜伏节点（Latent）。分支：`Closed`（`true`）。打开玩家改名窗口。 |
| `OpenShop` | `items: string[] = {}`, `canSell: bool = true`, `actor: Engine.Actor = nil` | `Engine.AsyncOperation` | 潜伏节点（Latent）。分支：`Closed`（`true`）。打开物品商店窗口。 |
| `OpenAttrShop` | `actor: Engine.Actor`, `shopName: string = ""`, `shopDescription: string = ""`, `abilities: any = {}`, `price: any = 0`, `priceIncrement: int = 1`, `moneyName: string = "GOLD"` | `Engine.AsyncOperation` | 潜伏节点（Latent）。分支：`Closed`（`true`）。为 `actor` 打开属性商店窗口。 |
| `OpenAttrShopByTag` | `actorTag: string = ""`, `shopName: string = ""`, `shopDescription: string = ""`, `abilities: any = {}`, `price: any = 0`, `priceIncrement: int = 1`, `moneyName: string = "GOLD"` | `Engine.AsyncOperation` | 潜伏节点（Latent）。分支：`Closed`（`true`）。为与 `actorTag` 匹配的 Actor 打开属性商店窗口。 |

### 商店 Actor

`OpenShop(items, canSell, actor?)` 借助可选的 Actor 参数记录商店访问身份。在蓝图中省略该参数时，若当前蓝图所属对象为 Actor，系统会自动使用该 Actor；直接从 Lua 调用时，则需通过第三个参数显式传入商店 Actor 才能记录访问。`OpenAttrShop` 直接使用 `actor` 参数，`OpenAttrShopByTag` 会在当前地图查找匹配的 Actor。不具备地图身份的 Actor 不会创建访问记录。上述节点均以 `Closed` 分支完成；访问记录与远程打开规则见[已访问商店](<../默认玩法/窗口、菜单、输入与控件.md#已访问商店>)。

商店的关闭动画结束后，操作以 `true` 完成。再次打开商店会替换先前的操作。

### OpenMonsterBook

当玩家持有怪物手册且当前场景允许打开浮层窗口时，`OpenMonsterBook()` 会打开当前地图的怪物手册。

### 新手引导

`ShowTutorial(key)` 显示配置好的引导内容，玩家确认后以 `true` 完成。同一键存在尚未完成的请求时，后续请求会共享该操作（即使该键此前已被记录）；否则，已记录过的键会立即完成。不同的键按先后顺序排队展示，传入未知键会报告错误。

当队列头部的请求开始展示时，若对应的本地化文本为空字符串（`""`），系统会跳过展示与记录，并直接经由 `Finished` 分支完成。持久化记录规则见[存档](<../默认玩法/运行时数据、配置与存档.md#存档>)。

引导键及其展示顺序由蓝图决定；`Map_01` 的示例配置见[地图新手引导](<../默认玩法/窗口、菜单、输入与控件.md#地图新手引导>)。

### OpenPlayerName

`OpenPlayerName()` 打开主玩家的改名窗口。无论玩家确认修改还是取消操作，`Closed` 分支都会在关闭动画结束后继续执行。 窗口打开期间的重复请求共享同一操作。
