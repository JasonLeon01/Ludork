# Source.MapActors.MotaActor

默认玩法中的可选模块 `require("Source.MapActors.MotaActor")` 在 [`Global.BaseActor`](<../../../Lua 与蓝图脚本/全局与 Core 模块/Global APIs/BaseActor.md>) 基础上扩展了按格步进、脚本移动路线与四方向 A* 寻路。

**元数据来源**：`Scripts/Source/MapActors/MotaActor_meta.lua`

**继承**：[`Global.BaseActor`](<../../../Lua 与蓝图脚本/全局与 Core 模块/Global APIs/BaseActor.md>)

`getMapPosition()` 重写了 `Engine.Actor` 的同名方法，返回各分量向下取整到格边界的 `sf.Vector2f`。`getStepOriginCell()` 在步进途中返回当前步的出发格，静止时返回所在格。

`moveTo(destination)` 将目标坐标向下取整到地图格，计算四方向 A* 路线并排队执行，返回是否找到可行路径（移动禁用、Actor 已销毁或未归属地图时返回 `false`）。在 Lua 中需要等待路线完成时，可使用 `local operation, found = actor:setRouteTo(destination)`。若调用时正在步进途中，Actor 会先走完当前步，再从该步终点沿新路线继续。蓝图侧可通过 `GlobalFunctions.Movement.SetAutoPathToDestination` 使用此能力。

`MapMove(offset)` 接收 `sf.Vector2i`，将每个分量规约到 `-1`、`0` 或 `1` 并尝试走一步。成功开始步进时返回 `true`；若移动已禁用、未归属地图、正在步进途中、规约后偏移为 `(0, 0)`，或目标格越界、不可通行，则返回 `false`。目标格不可通行时，会先向移动中的 Actor 派发 `onCollision`，再依次向仍可见且未销毁的阻挡 Actor 派发 `onCollision`。

涉及[精灵实例](<../../../Lua 与蓝图脚本/全局与 Core 模块/Core Modules/Engine/玩法类型.md#instancedspritecomponent>)时，受阻按尝试进入的目标格判定，抵达则按当前占格判定。移动者先收到原有的 Actor 列表。随后按宿主分组，移动者和对应宿主依次收到该组的 `onInstanceCollision` 或 `onInstanceOverlap`，最后派发该宿主原有的事件。在移动者回调中删除的实例会从后续实例通知中剔除。点击寻路的瞬间移动沿用相同的重叠事件顺序。

仅限 Lua 的 `findPathResult(start, goal, excludedAnchors?, map?)` 在指定地图（默认取 Actor 所在地图）上执行四方向 A* 寻路。`start` 与 `goal` 均可为 `sf.Vector2i` 或 `sf.Vector2f`，小数分量向下取整；可选参数 `excludedAnchors` 指定搜索不得进入的整数锚点格（`sf.Vector2i[]`）。返回表包含三组 `sf.Vector2i[]` 数组：`offsets` 为每步相对偏移，`points` 为起点之后经过的绝对格坐标，`route` 为包含起点的完整路径。目标不可达、坐标越界或地图未就绪时三组均为空；地图已就绪且起点与终点相同时，仅 `route` 包含该格。搜索遵循移动 Actor 的占格范围、地图方向通行规则及寻路途经阻挡规则。

## 蓝图函数

实例方法表格省略作为首个蓝图目标引脚暴露的隐式 `self` 接收者（`Source.MapActors.MotaActor`）。`moveTo`、`getVelocity`、`isMoving`、`getMoveEnabled`、`setMoveEnabled` 与 `stop` 继承自 [`Global.BaseActor`](<../../../Lua 与蓝图脚本/全局与 Core 模块/Global APIs/BaseActor.md>)，其中重写的方法遵循上述格子步进语义。

| 方法 | 参数 | 返回值 | 说明 |
|---|---|---|---|
| `getMapPosition` | — | `pos: sf.Vector2f` | 纯函数（Pure）。各分量向下取整至格边界。 |
| `MapMove` | `offset: sf.Vector2i` | `bool` | 执行分支：`success`（`true`）、`fail`（`false`）。 |
| `getStepOriginCell` | — | `cell: sf.Vector2i` | 纯函数（Pure）。 |
| `isInRoute` | — | `isInRoute: bool` | 纯函数（Pure）。 |
| `setRoute` | `route: sf.Vector2i[] = {}` | `Engine.AsyncOperation` | 执行引脚（`default`）。编辑器元数据：`MoveRouteVars = { "route" }`。 |
| `getRoute` | — | `route: sf.Vector2i[]` | 纯函数（Pure）。路线被清除后返回 `nil`。 |

## 路线与操作生命周期

`actor:setRoute(route)` 返回 `Engine.AsyncOperation`：路线启动时发出 `0`，路线与当前步进全部结束后以 `1` 完成（若 Actor 已销毁则返回已取消的操作）。省略 `route` 时默认传入 `{}`；显式传入 `nil` 会清除已存储的路线，使 `getRoute()` 返回 `nil`。若队列中的某一步执行失败，除非回调启动了新路线，否则剩余路线会被清空。`setRoute` 蓝图节点会立即沿 `default` 引脚继续执行；需要 `Started` / `Finished` 分支请使用[移动节点函数](<../节点函数/Movement.md>)。

- **取消条件**：启动新路线、调用 `stop()`、禁用移动、销毁 Actor 或切换地图均会取消尚未完成的路线操作。
- **中断步进**：`stop()` 与 `setMoveEnabled(false)` 会吸附至最近的地图格。如果落点与出发格不同，移动者会先清空移动状态、更新占格，再执行一次重叠事件流程，最后调用 `_onArrivedAtMapCell()`。停在出发格、停止未启动的路线或重复调用 `stop()` 均不触发到达通知。
- **重入回调**：若回调销毁或隐藏移动中的 Actor、切换其地图或将其移离到达格，正常与中断到达流程均立即停止分发旧格通知（正常移动同时丢弃剩余帧时间）。`stop()` 会在取消回调执行前清理旧移动状态，因此回调中启动的新路线会被保留。

`getRoute()` 返回剩余相对步进偏移的副本，路线被清除（如调用 `stop()` 或 `setRoute(nil)`）后返回 `nil`。`isInRoute()` 表示路线是否仍处于活动状态，`isMoving()` 也会计入待执行的路线步进。子类可重写 `_getContinueMoveOffset()` 实现按住输入连续步进，并重写 `_onArrivedAtMapCell()` 响应每格到达回调。
