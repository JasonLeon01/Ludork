# Global.GameMap

`Global.GameMap` 声明项目地图层级的 API，涵盖玩家与 Actor 查询、Actor 创建与销毁、通行判定、摄像机绑定、图块地图、地形图块以及地图环境。本页实例方法表格省略隐式 `self` 接收者（`Global.GameMap.GameMap`），蓝图节点将其作为首个目标引脚暴露。

**元数据来源**：`Scripts/Global/GameMap_meta.lua`

## 地图数据与区域构建器

共享地图数据类型声明位于各自对应 stub 的 `Global.GameMap.*` 与 `Global.WorldGameMap.*` 下。这些名称仅用于 Lua 类型注解，不新增构造函数，也不改变地图文件格式。

| 命名空间 | 类型 |
|---|---|
| `Global.GameMap` | `MapDataBase`、`SerializedMapData`、`MapData`、`MapLayerData`、`MapEnvironmentData`、`SerializedMapFogSettings` |
| `Global.GameMap` | `SerializedTileCell`、`SerializedAutoTileCell`、`SerializedTileRow`、`SerializedAutoTileRow` |
| `Global.WorldGameMap` | `WorldMapData`、`WorldRegionData`、`WorldRegionEnvironmentData` |

`SerializedMapData` 描述读入的地图记录，`MapData` 描述规范化后的 Actor 数据与原生环境值。项目模块 `Source.SceneComponents.MapBuilder.MapDataParser` 为普通地图与流式子地图提供相同的解析操作：

- `ValidateMapData(data)` 按[地图图层顺序规则](<../../../编辑器用户指南/图块集、自动图块与地图.md#图块集与自动图块>)校验 `Global.GameMap.SerializedMapData` 记录。数据无效时抛出错误，且不修改传入记录。
- `NormaliseActorData(actorData)` 返回新的 `Global.Data.ActorData` 记录，保留 `bp` 与 `tag`，并将 `position` 转换为原生无符号格子坐标（`sf.Vector2u`）。位置或其中某个坐标缺失时默认为零。

普通地图的 `NormaliseMap` 会依次执行这两项操作。流式区域在构建启动时校验地图数据，随后按增量构建逐步规范化每个预置 Actor，而不在初始化阶段一次性处理全部 Actor。

大地图默认构建器将 JSON 或 LDC 地形读为原生 8×8 数据块，应用当前存档的地形修改后，按需构建 32×32 几何区块。Actor 记录及其他地图元数据分批交给 Lua 逻辑线程。自定义区域工厂仍接收完整的 `SerializedMapData` 表。

大地图门面接收 `WorldMapData` 与按以下签名注入的区域工厂：

```lua
---@param region Global.WorldGameMap.WorldRegionData
---@param data Global.GameMap.SerializedMapData
---@param priorityRect Global.WorldGeometry.CellRect | nil
---@return Global.WorldGameMap.RegionBuildState
```

`RegionBuildState` 暴露构建进度、区域载荷以及 `step`、`prepareActors`、`prepareRect`、`areActorsReady`、`isCellReady` 和 `isRectReady` 方法。`Global` 通过该接口消费构建器，无需导入项目侧构建器实现。`Source.SceneComponents.MapBuilder.WorldRegionBuildState.State` 继承该接口，并扩展类型为 `Source.SceneComponents.WorldLayerBuildState` 数组的 `layerBuildStates` 字段。项目 Actor 描述符、持久化记录、图层构建状态与楼层预览缓存均留在 `Source` 中。

区域构建器还须实现资源生命周期契约：

| 成员 | 契约 |
|---|---|
| `waitingForResources` | 上一次构建步骤因请求资源仍处于挂起状态而返回时为 `true`。后续步骤可继续重试；等待不会将区域标记为就绪。 |
| `waitingForGeometry` | 上一步正在等待已请求的区块。后台流送将在后续逻辑更新中继续轮询。 |
| `setResourcePriority(priority)` | 更新当前挂起订阅以及后续发现依赖的优先级。大地图对 Active 或显式强制加载区域传入 `1`，对 Prepared 区域传入 `0`。 |
| `resolvePendingResources()` | 在显式清空流程中同步完成已发现的待加载资源。此操作不推进图层构建、Actor 或发布，它们仍由正常构建步骤推进。 |
| `cancel()` | 释放资源订阅并关闭构建协程。取消发布、淘汰区域或销毁大地图时可重复调用；已取消的构建器不能再次推进。 |

地图与区域构建期间的纹理加载遵循以下规则：

- **普通地图**：先跨所有图层汇集去重后的图块集与自动图块纹理，分别通过 `TextureManager.request` 与 `TextureManager.requestAutoTile` 统一发起请求，再在构建图层前等待解析完成。
- **流式区域**：在扫描依赖时按发现顺序分别通过 `TextureManager.request` 与 `TextureManager.requestAutoTile` 请求图块集与自动图块纹理，包括存档地形修改引入的自动图块（运行时地形编辑同样通过 `requestAutoTile` 解析自动图块）。默认构建器先收集各图层依赖再构建图层，复用重复请求，并在纹理就绪后才读取自动图块帧数。地图预置、运行时新增和跨区迁入的 Actor 也通过同一队列请求蓝图类的默认纹理及实例覆盖纹理。请求、图集准备、错误与内存语义由 [TextureManager](<../Core Modules/GlobalCore/资源管理器.md#texturemanager>) 负责。
- **后台流送预算**：遇到资源等待时结束当前构建步骤，同一逻辑更新内等待中的区域最多尝试一次，以保证其他区域保留预算。必需纹理加载失败会直接向上传播，不会生成不完整图层。
- **同步清空**：`ensureRegionLoadedAt` 与显式视口准备在推进构建器的同步流程中解析待加载资源，而后台准备沿用常规时间预算。

## GameMap

**继承**：`GlobalCore.GameMapBase`

`getGameMap` 的输出可连接到声明为 `GlobalCore.GameMapBase` 的参数，例如 `Camera.setMap`。`setTerrainTile` 与 `setTerrainTiles` 会修改地形，因此在蓝图中带有执行引脚，并通过结果引脚返回改动情况。

### 属性

| 属性 | 类型 | 默认值 | 说明 |
|---|---|---|---|
| `HideDisconnectedRegions` | `bool` | `false` | — |
| `DefaultCoverAlpha` | `int` | — | — |
| `MapViewRect` | `sf.IntRect` | `nil` | 未设置时使用整个逻辑屏幕。 |

### 组合式大地图门面

对于大地图清单，`WorldGameMap` 对外提供世界坐标，底层由原生稀疏区域索引为已摆放子地图提供通行性、Dir4、材质与地形数据。空洞区域可通行，查询操作不会加载远处子地图。若脚本直接将 Actor 移至尚未就绪的子地图格，Actor 会在该子地图流送期间休眠，待目标格就绪后重新归入该区域；常规碰撞移动仍要求目标格已就绪。

- `getTilemap()` 返回稀疏底层存储，而非扁平化后的大地图。
- `getActorByTag` 不执行 I/O，仅在 Active 或曾经激活过的驻留根节点中查找。
- 给已在大地图中注册的 Actor 挂接子 Actor 后，调用地图的 `spawnActor` 为子 Actor 注册图层。子 Actor 随整棵树的根节点一起休眠和唤醒。重新激活时，它保留自己的图层，与父节点同层时绘制在父节点之后。`ChildActorComponent` 会自动完成注册。即使记录的[子 Actor 位置](<../../默认玩法/运行时数据、配置与存档.md#子-actor-持久化>)落在另一个区域，根 Actor 仍归属原区域。
- `getGameplayCellRect()` 返回复制后的格子矩形而不触发区域加载：普通地图返回完整边界，大地图返回 Active 边界（Active 区域尚未建立时退回可见边界）。
- `prepareViewportAt` 统一排队加载目标摄像机邻域内的未加载子地图，复用进行中的读取请求，完成所需 Actor 与区域的发布，并在绘制目的地后返回。外围摆放区域继续异步流送；必需子地图、Actor 或发布环节失败时，错误会向上传播。

### 渲染与雾效

普通地图、组合式大地图与楼层预览都将地图内容交由共用的原生 `MapRenderer` 绘制。游戏适配层保留 Actor 回调、粒子、Billboard、图层特效以及普通地图的玩家遮挡。大地图按全局图层顺序绘制各区域，Actor 光源与图块遮光共享世界坐标，因此光照可跨越摆放边界。

Actor 的 `Engine.LightComponent` 提供点光源。环境光由 `getAmbientLight` 与 `setAmbientLight` 控制。

每个 `GameMap` 各自持有一个独立的雾控制器。运行时 Lua 方法 `getFogSettings()` 返回 `Engine.MapFogSettings` 的副本，`setFogSettings(settings)` 替换当前地图的雾配置。`getRegionFogSettings(path)` 返回大地图子区域的雾配置，无驻留配置时返回 `nil`。

> **注意**：直接修改 `getFogSettings()` 返回的配置副本不会影响地图。修改完成后请将其传给 `setFogSettings(settings)`。

### 地图变化通知

在 Lua 中用 `local keys = require("Enums.MapEventKey")` 加载事件键。执行 `local token = Engine.subscribe(keys.ActorVisualChanged, handler)` 后，每次发生相关变化时都会同步调用 `handler(actor)`。无需继续监听时，调用 `Engine.unsubscribe(token)` 取消订阅。

| 事件键 | 回调参数 | 触发时机 |
|---|---|---|
| `ActorVisualChanged` | Actor | Actor 加入、离开或更换地图，或在地图上更换父级、改变自身显隐标记、销毁状态或纹理矩形尺寸。普通移动或仅改变帧矩形起点不会触发。 |
| `AbilitySystemRevisionChanged` | 能力系统组件的所有者 | 已绑定所有者的能力系统组件版本发生变化。 |
| `RenderScaleChanged` | `nil` | 实际渲染倍率发生变化。 |
| `TileLayerShown` | `nil` | 图层从隐藏变为显示，或 `addLayer` 替换了同名图层。收到通知后应重新检查目标图层当前是否可见。 |
| `PlayerChanged`（`MapPlayerChanged`） | 地图 | `setPlayer` 改变了地图绑定的玩家。 |

在 Lua 中调用 `map:requestRenderUpdate(callback)` 可合并多次变化。同一张地图在下次通过相机或离屏绘制地图内容前调用一次 `callback(map)`，重复提交同一个函数只执行一次。不同回调的执行顺序未指定。回调期间提交的请求留到下一次绘制。

将同一个函数传给 `map:cancelRenderUpdate(callback)` 可取消待执行的请求。本次绘制已取出的整批回调不受影响。

### Actor 可见性

`getAllActors` 与标签查询会包含隐藏实例。位置查询、范围查询、碰撞、重叠（Overlap）与寻路均排除因自身或祖先 `visible` 标记为 `false` 而隐藏的 Actor，渲染也会排除它们附带的光源与遮光效果。

Game 项目会将隐藏 Actor 从敌人列表与移动危险判定中过滤掉。可见性变更后，下一次查询前即会刷新危险缓存，无需等待 Tick。

### 运行时图层显隐

普通地图的图层默认可见。调用 `map:setLayerVisible("bridge", false)` 隐藏 `bridge` 图层，传入 `true` 可重新显示。用 `map:isLayerVisible("bridge")` 查询当前显隐状态。若图层不存在，这两个方法都会报错。

隐藏图层后，该层不参与绘制，移动时也不检查该层地形。地图暂停更新该层的 Actor，也不会触发它们的 `onCollision` 或 `onOverlap` 事件。位置查询、范围查询、碰撞、重叠与寻路都会跳过它们。仍可按标签或通过 `getAllActors()` 找到这些实例。

隐藏图层会保留 Actor 实例及各自的 `visible` 标记。重新显示图层时不会再次执行 `onCreate`。例如，桥上原本就隐藏的宝箱在桥重新出现后仍然隐藏。

修改仅对当前地图实例生效。若要在切换楼层或读档后恢复桥的状态，可将状态保存在游戏变量中。在始终可见的图层上放置一个 Actor，让它在 `onCreate` 中读取该变量并传给 [SetLayerVisible](<../../节点函数/GameMap.md#gamemap>)。

### 非连通区域隐藏

`GameMap.HideDisconnectedRegions` 为普通有限地图启用原生区域隐藏。可通过[魔塔玩法配置中的 `hideDisconnectedRegions`](<../../../游戏模板/魔塔/玩法配置与存档.md#共享玩法配置>) 配置启动默认值，或在构造地图前设置此模块默认值；已有地图可调用 `setHideDisconnectedRegions(enabled)` 控制。`GameMap` 对 `sparseWorldConfig` 跳过该默认开关；若直接对稀疏大地图调用原生设置方法并传入 `true`，将抛出错误。

图块连通性与替换遵循以下规则：

- **连通性**：仅依据图块通行性按四方向连通划分区域，每格由最上层可见且包含图块内容的图层决定通行性。地图边缘限定连通范围，门与其他 Actor 不划分区域。
- **填充来源**按墙格选取。若两个墙格共用一条边，且在所有可见图层上的普通图块和自动图块都相同，它们就能用于填充隐藏区域。若地图只有一个区域，或整张地图都找不到这样的一对墙格，则所有墙格都可用于填充。
- **可通行格**在观察者所在区域内保持可见。其他区域的可通行格复制最近可用墙格的各层图块，保留源格纹理、自动图块形态和动画。距离按横向和纵向步数之和（曼哈顿距离）计算。等距时先选靠上的格子，同一行再选靠左的格子。
- **独立墙饰**是未被选为填充来源的墙格，如商店两侧的装饰。每处墙饰归属于与它共边最多的可通行区域。从其他区域观察时，墙饰也由最近的可用墙格覆盖。若共边数相同，则比较各区域紧邻该墙饰的地面格与其他独立墙饰的共边数，较多的一方优先。若仍相同或没有相邻地面格，墙饰在所有区域都可见。
- **缺失观察者**：当观察者无效时（无玩家、坐标越界或观察格不可通行），所有可通行格与全部 Actor 均隐藏，仅墙格保持可见。预览模式会显式提供观察格。

Actor 可见性遵循以下几何规则：

- **可通行锚点**：锚点位于可通行格上的 Actor 跟随其锚点格所属区域显示或隐藏。
- **不可通行锚点**：将 Actor 的局部图像矩形依次应用位置、平移、原点、旋转与缩放变换，所得四边形必须与可见区域内的可通行格产生正面积交集才显示（仅相切于边界不算覆盖）。完全位于墙内或面积为零的图像保持隐藏。借此规则，墙上火把可随画面伸入的房间一并显隐。
- **层级与范围**：判定基于几何矩形而非逐像素透明度；跨越多个区域的图像只要与可见区域重叠即完整绘制。每个祖先都须各自通过该规则及自身 `visible` 标记检查，父级隐藏则所有后代一并隐藏。

进入区域时显示，离开后再次隐藏，探索状态不写入存档。渲染会抑制隐藏区域内的 Actor 及其后代、附属粒子与光源以及隐藏格上的伤害文字，且不改变 Actor 的 `visible` 标记、地形数据、碰撞、寻路或事件。怪物手册在分组前通过 `isActorVisibleOnMap(actor)` 进行过滤。

编辑地形、改变图层显隐或移动观察者后，下一次可见性查询就会反映变化，无需等待绘制。查询 Actor 所在格时会调用其覆写的 `getMapPosition()`。详见 [GameMapBase](<../Core Modules/GlobalCore/地图与雾效.md#gamemapbase>)。

### 函数与事件

地图将 `findPath(start, goal, actor, excludedAnchors?)` 委托给 Actor 的 Lua 方法 `findPathResult(start, goal, excludedAnchors, self)`，并返回其每步偏移量。Lua 可使用 `map:findPathResult(start, goal, actor, excludedAnchors?)` 获取完整结果。未提供 `findPathResult` 的 Actor 返回空路径。

自定义 Lua 寻路器可调用 `map:preparePathTransitionQuery(actor, start, goal)`，取得同步判断相邻格能否通行的函数 `(fromX, fromY, toX, toY) -> boolean`。它会检查地形、方向通行限制和 Actor 占格。在 `WorldGameMap` 中，起点或终点尚未就绪时返回 `nil`。

自动寻路在途中会绕开关闭碰撞且实现了 `onOverlap` 的 Actor。如果宿主只实现了 `onInstanceOverlap`，则只绕开实例占用的格子。起点和终点不受这条绕行规则限制，因此可以主动走到触发物所在格。

要定位同一 Actor 下的某个精灵，可以使用[精灵实例查询](<../Core Modules/GlobalCore/地图与雾效.md#精灵实例查询>)。将鼠标或触摸点的显示像素坐标传给 `screenToWorldPosition` 或 `pickInstanceAtScreenPosition`。两者都会处理显示缩放、地图视口偏移和摄像机变换。坐标在视口外或地图没有摄像机时，两者都返回 `nil`。

在地图场景中，下面的代码会把鼠标下方最上层的实例染成黄色。

```lua
local Engine = require("Engine")
local Maps = require("GlobalFunctions.GameMap")

local map = Maps.GetCurrentGameMap()
if map ~= nil then
    local hit = map:pickInstanceAtScreenPosition(Engine.Input.getMousePosition())
    if hit ~= nil and hit.component ~= nil then
        hit.component:setInstanceColor(hit.instanceId, sf.Color.Yellow)
    end
end
```

| 方法 | 参数 | 返回值 | 说明 |
|---|---|---|---|
| `getPlayer` | — | `player: Engine.Actor` | 纯函数（Pure）。 |
| `setPlayer` | `player: Engine.Actor` | — | 执行引脚（`default`）。 |
| `getAllActors` | — | `actors: Engine.Actor[]` | 纯函数（Pure）。 |
| `getActorsByPosition` | `position: sf.Vector2i` | `actors: Engine.Actor[]` | 纯函数（Pure）。 |
| `getActorByLayerAndPosition` | `layer: string`, `position: sf.Vector2i` | `actor: Engine.Actor` | 纯函数（Pure）。 |
| `getActorsByRange` | `position: sf.Vector2i`, `radius: int` | `actors: Engine.Actor[]` | 纯函数（Pure）。 |
| `getActorByTag` | `tag: string` | `actor: Engine.Actor` | 纯函数（Pure）。 |
| `isPassable` | `actor: Engine.Actor`, `targetPosition: sf.Vector2i` | `passable: bool` | 纯函数（Pure）。 |
| `spawnActor` | `actor: Engine.Actor`, `layer: string`, `emitCreateEvent: bool = true` | — | 执行引脚（`default`）。 |
| `createActor` | `actorClass: Engine.Actor`, `layer: string`, `kwargs: any`, `emitCreateEvent: bool = true` | `actor: Engine.Actor` | 执行引脚（`default`）。 |
| `destroyActor` | `actor: Engine.Actor` | — | 执行引脚（`default`）。 |
| `screenToWorldPosition` | `position: sf.Vector2i` | `point: sf.Vector2f?` | 纯函数（Pure）。返回世界像素坐标。 |
| `pickInstanceAtScreenPosition` | `position: sf.Vector2i` | `hit: Engine.InstancedSpriteHit?` | 纯函数（Pure）。未命中时返回 `nil`。 |
| `getCamera` | — | `camera: GlobalCore.Camera` | 纯函数（Pure）。 |
| `setCamera` | `camera: GlobalCore.Camera` | — | 执行引脚（`default`）。 |
| `getTilemap` | — | `tilemap: Engine.Tilemap` | 纯函数（Pure）。 |
| `isLayerVisible` | `layerName: string` | `visible: bool` | 纯函数（Pure）。 |
| `setLayerVisible` | `layerName: string`, `visible: bool` | — | 执行引脚（`default`）。 |
| `getTerrainTile` | `layerName: string`, `position: sf.Vector2i` | `tileID: any` | 纯函数（Pure）。 |
| `getTerrainTilePositions` | `layerName: string`, `tileID: any` | `positions: sf.Vector2i[]` | 纯函数（Pure）。 |
| `setTerrainTile` | `layerName: string`, `position: sf.Vector2i`, `tileID: any` | `success: bool` | 执行引脚（`default`）。 |
| `setTerrainTiles` | `layerName: string`, `positions: sf.Vector2i[]`, `tileID: any` | `positions: sf.Vector2i[]` | 执行引脚（`default`）。 |
| `getAmbientLight` | — | `ambientLight: sf.Color` | 纯函数（Pure）。 |
| `setAmbientLight` | `ambientLight: sf.Color` | — | 执行引脚（`default`）。 |
| `getSize` | — | `size: sf.Vector2u` | 纯函数（Pure）。 |
| `getTopMaterial` | `pos: sf.Vector2i` | `topMaterial: string?` | 纯函数（Pure）。 |
| `findPath` | `start: sf.Vector2i`, `goal: sf.Vector2i`, `actor: Engine.Actor`, `excludedAnchors: sf.Vector2i[] = {}` | `path: sf.Vector2i[]` | 纯函数（Pure）。 |
| `isPathfindingPassable` | `actor: Engine.Actor`, `targetPosition: sf.Vector2i` | `passable: bool` | 纯函数（Pure）。 |
| `hasPathBlockingOverlapActor` | `actor: Engine.Actor`, `targetPosition: sf.Vector2i` | `hasActor: bool` | 纯函数（Pure）。 |
| `getScene` | — | `scene: GlobalCore.SceneBase` | 纯函数（Pure）。 |
| `addCommonTip` | `text: string` | — | 执行引脚（`default`）。 |
| `addDamageText` | `text: string`, `position: sf.Vector2f` | — | 执行引脚（`default`）。 |
