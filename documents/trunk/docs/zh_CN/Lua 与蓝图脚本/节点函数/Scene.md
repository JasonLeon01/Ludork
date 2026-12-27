# GlobalFunctions.Scene

`GlobalFunctions.Scene` 提供地图切换、计时器、摄像机、地形、生成 Actor 与记录地图变更等节点。

**元数据来源**：`Scripts/GlobalFunctions/Scene_meta.lua`

## Scene

### 函数与事件

| 函数 | 参数 | 返回值 | 说明 |
|---|---|---|---|
| `GotoMap` | `mapPath: string = ""`, `blockTransition: bool = false`, `position: sf.Vector2i` | — | 传送至 `mapPath` 的 `position` 处。`Transfer` 元数据将 `position` 与 `mapPath` 关联。 |
| `GameClear` | — | `Engine.AsyncOperation` | 潜伏节点（Latent）。分支：`Finished`（`true`）。运行项目的通关结算流程，不自动切换场景；未启用 h5mota 接入时，[默认实现](<../../编辑器用户指南/h5mota API 接入.md#自定义-sourcegameclear>)立即完成。 |
| `AddTimer` | `interval: float`, `blocking: bool = false` | `Engine.AsyncOperation` | 潜伏节点（Latent）。分支：`TimeUp`（`true`）。等待 `interval` 秒。 |
| `LockCamera` | — | — | 立即开始[跟随玩家](<../全局与 Core 模块/Core Modules/GlobalCore/摄像机与焦点.md#camera>)。 |
| `UnlockCamera` | — | — | 停止自动跟随，允许手动移动摄像机。 |
| `AttachCamera` | `actor: Engine.Actor` | — | 立即跟随 `actor`，视口限制与 `LockCamera` 相同。 |
| `MoveCamera` | `delta: sf.Vector2f` | — | 按 `delta` 移动视口，范围受整张地图或整个世界的外边界限制。 |
| `CreateActorFromBPPath` | `bpPath: string = ""`, `layerName: string = "default"`, `position: sf.Vector2i`, `tag: string = ""`, `emitCreateEvent: bool = true` | `actor: Engine.Actor` | `bpPath` 启用蓝图类选择器（`BlueprintClassVars`）。在 `layerName` 图层生成 Actor。 |
| `CreateActorFromBPPathWithDefaults` | `bpPath: string = ""`, `defaults: any = {}`, `layerName: string = "default"`, `position: sf.Vector2i`, `tag: string = ""`, `emitCreateEvent: bool = true` | `actor: Engine.Actor` | `bpPath` 启用蓝图类选择器（`BlueprintClassVars`）。使用覆写默认值在 `layerName` 图层生成 Actor。 |
| `DestroyTerrain` | `layerName: string`, `position: sf.Vector2i`, `tileID: any` | — | 销毁 `layerName` 图层 `position` 处的地形图块。 |
| `DestroyTerrainList` | `layerName: string`, `positions: sf.Vector2i[] = {}`, `tileID: any` | — | 销毁 `layerName` 图层在 `positions` 各坐标处的地形图块。 |
| `GetTerrainTile` | `layerName: string`, `position: sf.Vector2i` | `tileID: any` | 纯函数（Pure）。返回 `layerName` 图层 `position` 处的图块 ID。 |
| `GetTerrainTilePositions` | `layerName: string`, `tileID: any` | `positions: sf.Vector2i[]` | 纯函数（Pure）。返回 `layerName` 图层上所有匹配 `tileID` 的坐标列表。 |
| `RecordAddedActor` | `actor: Engine.Actor` | — | 仅当 `actor` 有地图标签且没有父对象时，将其记录为新增根 Actor。 |
| `SelfRecordAdded` | — | — | 对当前蓝图所属的 Actor 执行与 `RecordAddedActor` 相同的检查和记录。 |
| `RecordActorPosition` | `actor: Engine.Actor` | — | 在地图持久化状态中记录 `actor` 的当前位置。 |
| `SelfRecordActorPosition` | — | — | 在地图持久化状态中记录当前蓝图所属 Actor 的当前位置。 |
| `RecordDestroyedActor` | `actor: Engine.Actor` | — | 仅记录 `actor` 已销毁，保留当前实例。 |
| `SelfRecordDestroyed` | — | — | 仅记录当前蓝图所属的 Actor 已销毁，保留当前实例。 |
| `RecordAndDestroyActor` | `actor: Engine.Actor` | — | 将 `actor` 记录为已销毁并立即销毁它。 |
| `SelfRecordAndDestroy` | — | — | 将当前蓝图所属 Actor 记录为已销毁并立即销毁它。 |

上表中的记录节点按地图标签处理普通 Actor。对于[玩家随身的子项](<../默认玩法/运行时数据、配置与存档.md#子-actor-持久化>)，游戏会自动保存偏移，并将销毁记录关联到对应队员。

### GotoMap 的大地图目的地

`GotoMap` 支持普通地图、大地图清单与已摆放的子地图：清单使用世界坐标，子地图使用局部坐标。若目标为未摆放的子地图、数据非法或坐标越界，`GotoMap` 会执行失败。进入大地图时会等待目标视口完整就绪；`blockTransition` 仅跳过视觉遮罩，不跳过目标就绪检查。
