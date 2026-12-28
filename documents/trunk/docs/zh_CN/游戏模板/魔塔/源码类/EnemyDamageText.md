# Source.MapActors.EnemyDamageText

`EnemyDamageText` 是用于在地图上显示敌人预测伤害读数的子 Actor，当玩家持有指定物品时显示伤害信息。

**元数据来源**：`Scripts/Source/MapActors/EnemyDamageText_meta.lua`

## EnemyDamageText

**继承**：`Engine.Actor`

用 `EnemyDamageText.EnemyDamageHintLevel` 读取共享的提示等级。运行时修改等级请调用 `EnemyDamageText.SetEnemyDamageHintLevel(level)`，参数取自 `Enums.DamageHintLevel`。直接给字段赋值不会通知已启用的提示。可选等级和启动设置见[玩法配置](<../玩法配置与存档.md#共享玩法配置>)。

提示在创建时订阅变化通知，随敌人在大地图中唤醒时恢复订阅。如果提示及其祖先 Actor 所在的图层都可见，提示会立即准备好预测伤害与临界值，即使传送过场暂停了常规更新也能正确显示。如果其中有图层隐藏，提示只记录刷新请求，等这些图层恢复显示后，在首次绘制前刷新。

更换玩家，或背包、战斗属性、父级、显隐、纹理矩形尺寸、渲染倍率或提示等级发生变化时，会在[绘制前刷新](<../../../Lua 与蓝图脚本/全局与 Core 模块/Global APIs/GameMap.md#地图变化通知>)。每个受影响的提示按最新状态刷新一次。单个提示刷新失败时，其他提示会继续刷新，失败的提示会在下次绘制该地图时重试。

子类覆写生命周期事件时，请调用父类实现，以便按时订阅和取消订阅。魔塔的 `MapSession:releaseMap(gameMap)` 会调用 `EnemyDamageUpdates.ReleaseMap(gameMap)` 解除该地图上所有提示的绑定。最后一个提示解绑时，会取消该地图待执行的提示刷新。

### 属性

提示激活时，请给 `requiredItemID` 和 `damageTextOffset` 赋完整的值。将任一字段设为 `nil` 都会报错。

| 字段 | 类型 | 默认值 | 说明 |
|---|---|---|---|
| `tickable` | `bool` | `false` | 默认提示随状态变化刷新。子类若实现了 `onTick`、`onLateTick` 或 `onFixedTick`，须显式设置 `tickable = true` 才能收到相应事件。 |
| `collisionEnabled` | `bool` | `false` | — |
| `requiredItemID` | `string` | `"EnemyBook"` | 选择 `Enums.GeneralData.Item` 中的物品键。赋予新值后，提示会在绘制前重新判断显隐。 |
| `textConfig` | `string` | `"Enemy/DamageReadout"` | 伤害读数所使用的文本配置键。 |
| `damageTextOffset` | `sf.Vector2f` | `sf.Vector2f.new(0, 0)` | 单独修改向量的 `x` 或 `y` 不会发送通知。将偏移设为零向量可恢复挂载位置。 |

### 函数与事件

事件省略隐式接收者 `self`（`Source.MapActors.EnemyDamageText`）。

| 方法 | 参数 | 返回值 | 说明 |
|---|---|---|---|
| `onCreate` | — | — | 开始监听变化，图层可见时立即准备首次提示，否则延后至图层恢复显示后刷新。 |
| `onWorldWake` | `elapsedSeconds: float` | — | 敌人在大地图中唤醒时恢复监听，图层可见时立即刷新，否则延后至图层恢复显示后刷新。 |
| `onWorldSleep` | — | — | 暂停监听变化，直到下次唤醒。 |
| `onDestroy` | — | — | 取消订阅。 |
