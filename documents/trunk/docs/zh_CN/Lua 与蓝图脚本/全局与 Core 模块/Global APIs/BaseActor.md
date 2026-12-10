# Global.BaseActor

使用 `require("Global.BaseActor")` 加载该模块，可派生在地图坐标中无阻碍连续移动的 Lua 地图 Actor。

**元数据来源**：`Scripts/Global/BaseActor_meta.lua`

**继承**：[`Engine.Actor`](<../Core Modules/Engine/玩法类型.md#actor>)

`actor:moveTo(destination)` 接收以地图格为单位的绝对坐标 `sf.Vector2f`（例如横坐标 `2.5` 位于第 `2` 格中点）。在固定更新期间，Actor 会以正数 `speed`（单位为逻辑像素/秒，默认 `64`）沿直线驶向 `destination`，到达时精确落位并刷新地图占格。传入新目的地会替换原有目的地；传入当前坐标则会清除活动目的地并返回 `true`。若移动已禁用或 Actor 已销毁，调用返回 `false`。

`getVelocity()` 返回当前像素速度向量（`sf.Vector2f`），静止或无移动方向时返回 `nil`。`isMoving()` 在存在活动目的地或最近一次固定更新中发生过实际位移时返回 `true`。`stop()` 会使 Actor 停在当前浮点坐标。移动默认处于启用状态：可用 `getMoveEnabled()` 查询，调用 `setMoveEnabled(false)` 会停止并禁用移动。将 Actor 移出地图、切换地图或标记为销毁时，活动目的地会自动清除。

## 蓝图函数

实例方法表格省略作为首个蓝图目标引脚暴露的隐式 `self` 接收者（`Global.BaseActor`）。

| 方法 | 参数 | 返回值 | 说明 |
|---|---|---|---|
| `moveTo` | `destination: sf.Vector2f` | `bool` | 执行分支：`success`（`true`）、`fail`（`false`）。 |
| `getVelocity` | — | `velocity: sf.Vector2f` | 纯函数（Pure）。静止时返回 `nil`。 |
| `isMoving` | — | `isMoving: bool` | 纯函数（Pure）。 |
| `getMoveEnabled` | — | `moveEnabled: bool` | 纯函数（Pure）。 |
| `setMoveEnabled` | `enabled: bool` | — | 执行引脚（`default`）。传入 `false` 同时停止当前移动。 |
| `stop` | — | — | 执行引脚（`default`）。 |
