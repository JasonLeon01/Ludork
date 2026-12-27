# Source.MapActors.Player

空模板基础工程提供一个极简且静止的 `Source.MapActors.Player` 类，使项目在不引入移动、战斗或背包机制的情况下即可摆放、渲染并持久化玩家 Actor。魔塔模板会将其替换为完整的 Character 与 Battler 实现，参见[魔塔：Source.MapActors.Player](<../../游戏模板/魔塔/源码类/Player.md>)。

**元数据来源**：`Scripts/Source/MapActors/Player_meta.lua`

**继承**：[`Engine.Actor`](<../全局与 Core 模块/Core Modules/Engine/玩法类型.md#actor>)

## 属性

| 字段 | 类型 | 默认值 | 说明 |
|---|---|---|---|
| `ID` | `string` | `"Player"` | 供 `Source.MapGameInstance` 与存档记录使用的稳定玩家键。 |

## Lua 运行时 API

实例方法省略隐式 `self` 接收者（`Source.MapActors.Player`）；静态函数直接在 `Player` 上调用。

| 方法 | 参数 | 返回值 | 说明 |
|---|---|---|---|
| `InitPlayer` | `path: string` | `Source.MapActors.Player` | 静态方法。根据蓝图类路径构造 Player 并记录其类路径。 |
| `FromDict` | `data: SaveData` | `Source.MapActors.Player` | 静态方法。根据保存的 `playerClass`、`tag` 与 `position` 重建 Player。 |
| `asDict` | — | `SaveData` | 为 `Source.MapGameInstance` 序列化 `{ playerClass, tag, position }`。保存队伍时，`SaveCodec` 会在玩家记录中补充可选的 [`childActors` 字段](<../默认玩法/运行时数据、配置与存档.md#子-actor-持久化>)。 |
| `getClassPath` | — | `string` | 返回可重建的蓝图类路径。 |
| `setClassPath` | `path: string` | — | 设置可重建的蓝图类路径。 |
