# GlobalFunctions.Movement

`GlobalFunctions.Movement` 提供用于开关 Actor 移动、指派显式移动路线及启动自动寻路的蓝图节点。

**元数据来源**：`Scripts/GlobalFunctions/Movement_meta.lua`

路线与寻路函数均返回 `Engine.AsyncOperation`：开始移动时发出 `Enums.MovementLatentOutput.STARTED`（`0`），移动完成时返回 `FINISHED`（`1`），对应蓝图中的 `Started` / `Finished` 分支。路线替换与取消规则见 [MotaActor.setRoute](<../源码类/MotaActor.md#路线与操作生命周期>)。

`destination` 使用地图单位（`sf.Vector2f`），两个分量均向下取整得到目标格。目标缺失或并非 `MotaActor`、玩家被禁止移动或场景拦截输入时，潜伏节点会返回立即发出 `Started` 并以 `Finished` 完成的操作。

## Movement

### 函数与事件

| 函数 | 参数 | 返回值 | 说明 |
|---|---|---|---|
| `SetMoveEnabledByTag` | `tag: string`, `enabled: bool = true` | — | 启用或禁用与 `tag` 匹配的 `MotaActor` 的移动能力（未找到或非 `MotaActor` 时无效果）。 |
| `SetMoveRoute` | `actor: Source.MapActors.MotaActor`, `route: sf.Vector2i[] = {}` | `Engine.AsyncOperation` | 潜伏节点（Latent）。分支：`Started`（`0`）、`Finished`（`1`）。`route` 参数启用移动路线编辑器（`MoveRouteVars`）。 |
| `SetAutoPathToDestination` | `actor: Source.MapActors.MotaActor`, `destination: sf.Vector2f = sf.Vector2f(0, 0)` | `Engine.AsyncOperation` | 潜伏节点（Latent）。分支：`Started`（`0`）、`Finished`（`1`）。令 `actor` 自动寻路至 `destination`。 |
| `SetAutoPathToDestinationByTag` | `tag: string`, `destination: sf.Vector2f = sf.Vector2f(0, 0)` | `Engine.AsyncOperation` | 潜伏节点（Latent）。分支：`Started`（`0`）、`Finished`（`1`）。令与 `tag` 匹配的 Actor 自动寻路至 `destination`。 |
