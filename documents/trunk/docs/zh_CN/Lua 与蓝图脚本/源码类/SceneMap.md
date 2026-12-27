# Source.Scenes.SceneMap

在空模板基础工程中，`Source.Scenes.SceneMap` 直接继承自 `Source.Scenes.MapSceneBase`（`Scripts/Source/Scenes/MapSceneBase.lua`），负责加载普通地图与组合式大地图、绑定当前 Player 与 `GameInstance`，并提供存档（`S`）与读档（`L`）窗口。玩法模板可扩展或替换 `SceneMap` 以加入自定义操作与界面，参见[魔塔：Source.Scenes.SceneMap](<../../游戏模板/魔塔/源码类/SceneMap.md>)。[弹幕射击](<../../游戏模板/弹幕射击.md#脚本粒子与-hud>)扩展该基类以驱动波次推进、弹幕模拟与 HUD。

**元数据来源**：`Scripts/Source/Scenes/MapSceneBase_meta.lua`、`Scripts/Source/Scenes/SceneMap_meta.lua`

**继承**：`Source.Scenes.MapSceneBase` → [`GlobalCore.SceneBase`](<../全局与 Core 模块/Core Modules/GlobalCore/场景与系统.md#scenebase>)

## 场景服务

`MapSceneBase` 持有 `inst`（`Source.GameInstance`，继承 `Source.MapGameInstance`）与 `player`，暴露 `getGameInstance()`、`getPlayer()` 与 `getGameMap()`，并协调以下共享模块：

| 模块 | 职责 |
|---|---|
| `Source.Scenes.SceneMap.MapSession` | 当前地图、地图路径、`Source.SceneComponents.MapBuilder`、排队传送以及地图/大地图持久化命令。 |
| `Source.Scenes.SceneMap.SaveWindows` | 存读档按需窗口句柄（`openSaveUI`、`openLoadUI`）与延迟存读档请求。 |
| `Source.Scenes.SceneMap.Environment` | 地图 BGM/BGS、音频过滤器、远景设置、返回场景恢复与大地图环境光过渡。 |

若[虚拟摇杆](<../默认玩法/窗口、菜单、输入与控件.md#虚拟摇杆>)可用，`MapSceneBase:onEnter()` 会显示摇杆，`MapSceneBase:onQuit()` 会隐藏摇杆。重写这两个方法时，请调用对应的基类方法。

## 函数

实例方法省略隐式 `self` 接收者（`Source.Scenes.MapSceneBase` / `Source.Scenes.SceneMap`），蓝图节点将其作为首个目标引脚暴露。

| 方法 | 参数 | 返回值 | 说明 |
|---|---|---|---|
| `getGameMap` | — | `gameMap: Global.GameMap` | Pure。返回当前加载的 `GameMap` 或兼容的 `WorldGameMap`。 |
| `peekGameMap` | — | `Global.GameMap \| nil` | 仅供 Lua 使用。返回已加载的地图，不可用时返回 `nil`。要求地图必须已加载时使用 `getGameMap()`。 |
| `applyLoadedGame` | `inst: Source.GameInstance` | — | 根据 `inst` 重新绑定玩家与窗口，并强制重载地图。 |
| `recordAddedActor` | `actor: Engine.Actor` | — | 仅记录有地图标签的新增根 Actor。已挂接的子项会跳过。 |
| `recordActorPosition` | `actor: Engine.Actor`, `position: sf.Vector2i = nil` | — | 记录 Actor 当前坐标，或在传入 `position` 时记录指定坐标。对于[玩家随身的子项](<../默认玩法/运行时数据、配置与存档.md#子-actor-持久化>)，即使传入格坐标，存档也会使用实际相对偏移。 |
| `recordDestroyedActor` | `actor: Engine.Actor` | — | 只记录销毁状态，场上的 Actor 继续运行。 |

## 场景栈与大地图行为

- **地图替换与场景退出**：取消待处理的传送与场景计时器，并丢弃延迟的存读档请求。压入其他场景会停止地图 BGM/BGS 并清除天气与远景；`SceneManager.popScene()` 返回时会恢复地图配置的音频与远景，不重载地图也不重复执行 Actor `onCreate`。
- **组合式大地图**：`gotoMapAndPos(mapPath, pos, blockTransition?)` 支持 `_world.json` 清单的世界坐标或已摆放子地图的局部坐标，并将清单路径记为主玩家当前地图。对普通地图标签，`recordDestroyedActorTag` 会屏蔽驻留的 Actor 树，且不会加载尚未载入的区域。对[玩家随身子项](<../默认玩法/运行时数据、配置与存档.md#子-actor-持久化>)，它只为当前队员写入销毁记录，保留场上的子项及其后代。
