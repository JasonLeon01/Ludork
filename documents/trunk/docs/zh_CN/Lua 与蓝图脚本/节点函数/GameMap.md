# GlobalFunctions.GameMap

`GlobalFunctions.GameMap` 用于在当前地图上查询 Actor 和主玩家，以及控制图层显隐。

**元数据来源**：`Scripts/GlobalFunctions/GameMap_meta.lua`

## GameMap

### 函数与事件

| 函数 | 参数 | 返回值 | 说明 |
|---|---|---|---|
| `GetCurrentGameMap` | — | `map: Global.GameMap.GameMap?` | 纯函数（Pure）。返回当前地图或组合式大地图。无场景、非地图场景、地图尚未加载或已经卸载时返回 `nil`。 |
| `GetActorByTag` | `tag: string` | `actor: Engine.Actor` | 纯函数（Pure）。返回当前活动地图中与 `tag` 匹配的 Actor。 |
| `GetAllActors` | — | `actors: Engine.Actor[]` | 纯函数（Pure）。返回当前活动地图上的全部 Actor。 |
| `GetPlayer` | — | `player: Source.MapActors.Player` | 纯函数（Pure）。返回主玩家 Actor。 |
| `IsLayerVisible` | `layerName: string` | `visible: bool` | 纯函数（Pure）。 |
| `SetLayerVisible` | `layerName: string`, `visible: bool` | — | 执行引脚（`default`）。 |

将 `GetCurrentGameMap` 的 `map` 输出连接到 [GameMap 方法](<../全局与 Core 模块/Global APIs/GameMap.md#gamemap>)的目标引脚，就可以调用 `pickInstanceAtScreenPosition` 等查询。

在普通地图中，从 Actor 事件连接到 `SetLayerVisible`，把 `layerName` 设为 `bridge`、`visible` 设为 `false`，即可隐藏桥所在的图层。传入 `true` 可重新显示。`IsLayerVisible` 读取当前显隐状态。若图层不存在，两个节点都会报错。图层显隐对交互和存档的影响见[运行时图层显隐](<../全局与 Core 模块/Global APIs/GameMap.md#运行时图层显隐>)。
