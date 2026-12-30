# 用 MCP 连接 AI 工具

模型上下文协议（MCP）让 AI 客户端直接调用已安装的 Ludork 编辑器。每个本地连接通过标准输入输出（`stdio`）访问一个项目。项目已打开时，客户端能看到你在编辑器里的工作内容，包括尚未保存的修改。

## 连接项目

新建 Standalone 或 C++ 源码项目时，可勾选**安装 AI 开发指南与 MCP 配置**。默认不勾选。启用后，项目中会新增开发指南 `AGENTS.md`、指向该文件的软链接 `CLAUDE.md`、`AgentPrompts/` 下的任务提示词，以及 Codex 和 Claude Code 的只读连接配置。如果所在磁盘或当前账户不允许创建软链接，Ludork 会保留项目，并给出稍后补建链接的命令。

对于已有项目，在对应的客户端配置文件中添加下方条目，保留已有的其他服务器。将示例中的两个绝对路径换成实际路径。macOS 使用应用包内的可执行文件，Windows 使用安装目录顶层的 `Ludork.exe`。编辑器生成的两份配置包含本机路径，已加入 Git 忽略列表。移动编辑器或项目后，请更新路径并重新连接。

**Codex** 使用 `.codex/config.toml`。

```toml
[mcp_servers.ludork]
command = "/Applications/Ludork.app/Contents/MacOS/Ludork"
args = ["--mcp", "--project", "/Users/me/Games/Tower/Main.proj"]
```

**Claude Code** 使用 `.mcp.json`。

```json
{
  "mcpServers": {
    "ludork": {
      "type": "stdio",
      "command": "C:/Tools/Ludork/Ludork.exe",
      "args": ["--mcp", "--project", "C:/Games/Tower/Main.proj"]
    }
  }
}
```

在客户端允许使用本地服务器后，可以试着说：“读取当前项目的 Title 界面，列出其中的控件，保持项目不变。”调用 `ludork_capabilities` 可查询版本、权限、资源分类和工具，无需打开窗口。首次调用项目工具时，客户端会启动或连接桌面编辑器，按需打开 `Main.proj`。用 `ludork_project_status` 确认当前项目。

## 选择权限

默认连接可以检查项目、校验数据、搜索代码和文档、读取近期日志和查看蓝图暂停时的变量值。仅向可信客户端开放访问。需要更多操作时，在 `args` 末尾添加参数，例如 `"--allow", "edit,run"`，然后重新连接。

| 参数 | 作用 |
|---|---|
| `--allow edit` | 修改资源、撤销和重做、管理文件、保存全项目修改。 |
| `--allow run` | 编译、导出、打包 WebGL、导出 Xcode 工程、运行或停止游戏、监视性能，以及控制蓝图调试器。这些操作可能执行项目代码和插件钩子。 |
| `--allow edit,delete` | 另可预检并确认删除文件。`delete` 必须与 `edit` 一起使用。 |
| `--import-root <绝对目录>` | 配合 `edit` 允许从该目录导入媒体。可重复指定多个来源目录。 |
| `--allow-plugin <id>` | 允许使用指定插件注册的工具。按清单中的 ID 原样填写，每个插件单独指定一次。各工具仍需相应的操作权限。 |

C++ 源码项目在打开时若缺少必要的生成文件，自动准备需要 `run` 权限。遇到 `preparation_required` 时，可先在 Ludork 中打开项目完成准备，或授权后重新连接。更换编译器仍需在编辑器中确认。

默认不开放插件工具。例如，在 `args` 中添加 `"--allow-plugin", "Example.UiTools"` 并重新连接，就可以使用该插件的只读工具。再添加 `"--allow", "edit"` 可开放编辑工具，这也会启用内置编辑工具以及其他已授权插件的编辑工具。插件代码以编辑器进程的权限运行，请仅授权可信插件。

首次调用项目工具前，`tools/list` 仅列出内置工具。通过 `ludork_project_status` 连接项目后，Ludork 会加入已加载的全局插件和当前项目插件中获准使用的工具，列表有变化时会通知客户端。如果客户端仍显示旧列表，可在同一连接上再次调用 `ludork_capabilities`，对照 `allowedPlugins` 中的已授权 ID 与 `tools` 中的可用工具名和权限，再让客户端刷新 `tools/list`。编辑器重启后需要重新连接项目。开发插件时可参考[注册 MCP 工具](<../插件开发与安装/注册点与 Hook 参考.md#mcp-工具>)。

## 检查并保存修改

需要了解可编辑字段时，调用 `ludork_resource_schema`，例如传入 `{"section":"Particles"}` 可查看粒子资源的字段类型、约束和示例。传入现有资源的 `key` 可缩小查询范围。省略时，`Configs` 和 `TextConfigs` 会在 `variants` 中按配置或类型分组列出字段。已知字段时可以跳过这一步。用 `ludork_resource_validate` 校验实际提交的值。

列出资源、素材或 UI 控件时，`offset` 从 0 开始，`limit` 默认为 50，最多 200。用 `query` 搜索，再通过源码 `path` 或文档 `key` 指定要读取的内容，`startLine` 从 1 开始。源码搜索跳过大于 1 MiB 的文件、服务器目录和构建产物。

1. 用 `ludork_resource_list` 查找资源。读取 `Data/UI/Title.json` 时，向 `ludork_resource_read` 传入 `{"section":"UI","key":"Title"}`。用 `ludork_ui_controls` 查看可用控件，用 `ludork_api_search` 查询声明，用 `ludork_source_search` 查找本地示例，或用 `ludork_docs_search` 查询与编辑器版本及语言对应的在线手册。
2. 用 `ludork_resource_validate` 校验拟修改的字段。每次编辑都要传入最新的项目修订号 `revision`，包括文件操作。调用 `ludork_resource_edit` 时，通过 `changes` 指定修改。省略的字段保持原值，替换数组或子树需传入完整内容。新建资源用 `ludork_resource_create`。多项修改需要按顺序一起生效时，用 `ludork_resource_batch`。

   编辑 [Actor 组件数据](<../Lua 与蓝图脚本/蓝图脚本/元数据结构与 Decorator.md#具名-actor-组件>)时，先以 `{"section":"Blueprints"}` 调用 `ludork_resource_schema`，查看可用类型、成员及唯一性限制。传入蓝图 `key` 还可查看继承后生效的组件。新增或编辑本地组件时，提交完整的 `components` 数组。覆盖继承成员用 `componentOverrides`。通过 `ludork_map_actors` 修改地图 Actor 时，在 `overrides.componentOverrides` 下传入完整的组件成员覆盖字典。标有 `blueprintOnly: true` 的成员只能在蓝图中设置，地图实例不能覆盖。

   重命名需要 `edit` 权限。调用 `ludork_blueprint_component_rename` 时传入 `key`、`name`、`newName` 和当前 `revision`。删除前，向 `ludork_blueprint_component_delete_preview` 传入 `key`、`name` 和 `revision`，核对将丢失覆盖的子蓝图与地图实例。两分钟内在同一连接上调用 `ludork_blueprint_component_delete`，传入相同的三个参数和一次性 `confirmation`。项目发生变化后需要重新预览。`ludork_resource_edit` 与 `ludork_resource_batch` 必须保留每个已有组件的名称和类型，不能通过替换数组来改名、删除或原地更换类型。

   编辑 `Particles` 资源时，须提交完整的 `tracks` 数组（按需包含 `distortion`、`curves.distortion`、`ribbon`、`curves.width` 与 `curves.progress`），调整音效事件时须提交完整的 `soundTracks` 数组。两个数组中的轨道名不能重复，图片与音频均使用 `/Game/Assets/` 路径；详见[画面扭曲](<通用粒子.md#画面扭曲>)、[带状轨迹](<通用粒子.md#带状轨迹>)与[音效轨道](<通用粒子.md#音效轨道>)。

   `ludork_resource_validate` 和 `ludork_resource_edit` 都会校验所有非空贴图（含 `distortion.texture`）的[路径与图片扩展名](<通用粒子.md#编辑资源>)，并检查常规贴图、音频文件以及已启用的 `texture` 模式位移贴图是否存在于磁盘上。两项操作还会校验当前生效的曲线引用与类型——标量通道要求 `curve`，渐变要求 `vector4Curve`——且只要轨道包含 `distortion` 对象，即使未启用也会校验 `curves.distortion`。未选中的颜色模式中即使存在未解析引用，也不会阻止编辑。预览背景、扭曲对比开关、辅助线、测试运动及静音仅作用于本地预览，不通过 MCP 写入资源。

   `GameVariables` 须逐个编辑。有 `edit` 权限时，`ludork_variable_delete` 可在内存中移除变量。地图操作使用 `ludork_map_layers`、`ludork_map_paint`、`ludork_map_actors` 和 `ludork_world_place`。移除图层也会移除其图块和 Actor。请通过 `Tilesets` 和 `AutoTiles` 为地图图块指定材质；在 `Materials` 中编辑材质图，并执行**导出**生成 `compiledContent`。

   配置[精灵实例](<Actor 组件/InstancedSprite.md>)时，在 `components` 中声明一项，使用 `"name":"Trees"` 和 `"type":"Engine.InstancedSpriteComponent"`，将图集、材质和精灵放在该项的 `attrs` 中。要清空某个地图 Actor 的精灵列表，在 `overrides.componentOverrides` 内写入 `"Trees":{"instances":[]}`，同时保留其他覆盖。替换列表时须传入完整数组。从图集左上角截取 32 × 64 像素区域可写为 `"textureRect":[[0,0,32,64]]`。省略运行时 ID。校验会检查图集范围与共享材质参数。用 `ludork_api_search` 查找 `Engine.Actor.findComponentByName` 和 `Cast.Engine.InstancedSpriteComponent`。按实例组名称查找组件，确认 Cast 结果有效后再将它用作方法的接收对象。

   有 `edit` 权限时，可用 `ludork_map_replace_region` 在工作副本中一次替换地形和 Actor，支持一步撤销。传入 `revision`、地图 `key`、可见的 `terrainLayer` 与 `actorLayer`（可以相同）、已绑定的 `tileset`，以及带有起点 `x`、`y`（从 0 开始）和尺寸 `width`、`height` 的 `region`。按行传入覆盖矩形的 `tiles`，用 `-1` 清空图块。操作会清空地形层矩形内的自动图块，并**移除 Actor 层矩形内的全部 Actor 及实例覆盖**。`placements` 的每项包含 `blueprint` 和地图绝对坐标 `x`、`y`。空数组表示不放置新 Actor。

   可选参数 `baseRevision` 用于校验预览时的地图修订号。设置 `requireOpenGround: true` 时，清空的格子必须可通行，相邻空格之间必须能相互移动，绘制的格子必须阻挡移动。成功后返回 `key`、`region` 和放置数量 `placed`，需另行审阅和保存。
3. 项目调用成功时返回 `revision` 和 `data`，失败时返回 `error` 和 `message`。遇到 `revision_conflict` 或连接中断，先重新读取当前状态再决定是否重试。调用 `ludork_history` 时，将 `action` 设为 `undo` 或 `redo`，并传入修改清单中的 `section` 和 `key`。编辑器的历史屏障仍然有效。
4. 用 `ludork_project_validate` 校验项目，完整检查 `ludork_project_changes` 返回的清单。在同一连接上调用 `ludork_project_save` 并传入清单的修订号。[全局保存](<启动页、工作区与快捷键.md#编辑与保存>)会写入**所有待保存的修改**，包括其他人的编辑。

## 管理文件

使用 `ludork_asset_list` 逐层浏览目录。文件工具使用带扩展名的项目相对路径，例如 `Assets/Icons/key.png`。在资源数据中，对应的引用为 `/Game/Assets/Icons/key.png`。用 `ludork_file_references` 检查引用，并在源码中查找手写路径。

项目路径须与磁盘上的拼写和大小写完全一致。MCP 会拒绝链接、路径穿越，以及以点开头或结尾、带有首尾空白或命中[保留名规则](<../快速入门/项目模板.md#模板参考>)的路径段。

- `ludork_file_import` 接收授权目录内的绝对路径 `source`，以及 `Assets/` 下尚未占用的目标路径 `path`。导入媒体、复制媒体以及 `ludork_file_create_directory` 新建目录都会立即写入磁盘。
- `ludork_file_copy` 和 `ludork_file_move` 接收单个文件的 `path` 和含文件名的 `destination`。`ludork_file_rename` 用 `name` 指定新文件名。保留原扩展名。复制受管资源、移动、重命名和自动更新已识别的引用都要在保存后才写入磁盘。
- `ludork_file_delete_preview` 检查当前和上次保存时的引用。核对受影响的路径及未保存的修改后，在两分钟内通过同一连接调用 `ludork_file_delete`，传入相同的 `path`、`revision` 和一次性确认码 `confirmation`。**删除立即生效，无法在编辑器中撤销。** 上次保存的文件进入回收站或废纸篓，未保存的修改会丢失，从未保存的资源没有可恢复副本。[文件浏览器的限制](<启动页、工作区与快捷键.md#文件操作删除与引用树>)仍然适用。地图与世界地图须通过地图列表删除。

## 运行项目

`ludork_project_start` 使用已保存的数据。遇到 `save_required` 时，先处理待保存的修改。按[编译、导出与运行](<运行、调试与打包.md#编译导出与运行>)的顺序，每次传入一个 `operation`。C++ 源码项目按需执行 `construct`，然后是 `export`、`play`。构建或导出结果过期时，运行任务会返回 `BuildRequired` 或 `ExportRequired`。

只有 `play` 接受 `liveDebug`。在**独立窗口**模式下传入 `{"operation":"play","liveDebug":true}` 即可为本次运行开启[实时调试](<运行、调试与打包.md#实时调试>)。传入 `false` 可仅在本次运行时关闭，省略则沿用项目设置。这两种临时设置都不会改写 `Main.proj`。在嵌入模式下传入 `true` 会返回 `unsupported`。

在 Windows 或 macOS 上，具有 `run` 权限的客户端还可以通过 `ludork_project_start` 打包 C++ Source 项目。例如，`{"operation":"ios-xcode","enableVirtualJoystick":true}` 会导出启用虚拟摇杆的 iOS 工程。编辑器先执行导出和打包前钩子，再按已保存的发行版本与内部测试包（dev）设置，将产物写入项目的 `dist` 目录。该操作不接受凭据或自定义输出路径。

以下打包操作都接受 `compileLua`。可选的打包开关均为布尔值，默认 `false`。传入当前操作不支持的参数会返回 `invalid_arguments`。

- [`web-pack`](<运行、调试与打包.md#webgl>) 还接受 `enableVirtualJoystick` 和用于 [h5mota 接入](<h5mota API 接入.md>)的 `enableH5motaApi`。Ludork 服务器集成保持关闭。
- [`macos-xcode` 和 `ios-xcode`](<运行、调试与打包.md#xcode-工程>) 还接受 `encryptShaders`、`encryptData`、`encryptSaves` 和 `useLdPak`。其中只有 `ios-xcode` 支持 `enableVirtualJoystick` 和 `enablePerformanceMonitor`。请在构建用的 Mac 上配置签名和可选的服务器连接。

将返回的 `taskId` 传给 `ludork_task_status`，通过 `finished` 和 `success` 判断任务是否完成并成功。运行时，`connected` 表示编辑器已能与游戏通信。读取 `ludork_task_logs` 后，用 `nextCursor` 作为下次读取的 `cursor`。编辑器保留最近一次任务及最多 2,000 行日志（每行最多 4,096 个字符），默认每页返回 100 行（最多 500 行）；`truncated` 为真表示更早的日志已移出缓冲区。调用 `ludork_task_cancel` 并传入该任务 ID 可取消准备或打包，或停止游戏。

### 监视运行中的游戏

以下四个工具均需要 `run` 权限，与编辑器共用[性能监视器](<启动页、工作区与快捷键.md#附加到移动端游戏>)。设备监视独立于本地运行任务，无需先在本地启动游戏。

仅 C++ Source 项目支持设备监视。在 Standalone 项目中，`ludork_performance_status` 可查看本地运行状态；扫描、附加和断开均返回 `unsupported`，不会打开监视器或访问设备。

1. `ludork_performance_scan` 打开监视器并返回当前项目的 `status`、`diagnostics` 和 `targets`。每个目标包含 `targetId`、`platform`、`device`、`applicationId` 和 `version`；请在 60 秒内且下一次扫描前使用该 `targetId` 附加。
2. 在游戏已运行的前提下，将所选 `targetId` 传给 `ludork_performance_attach`。调用成功返回当前监视器状态；目标过期或不可用时返回 `stale_target`（请重新扫描）。
3. `ludork_performance_status` 返回 `state`（`closed`、`local`、`pending`、`attached` 或 `detached`）。窗口打开时还会返回 `status`、`targetId`、`source`、`droppedBatches` 和 `summary`。断开后 `targetId` 变为 `null`，`source` 仍标明曲线对应的设备和游戏版本。
4. 扫描其他游戏前，请将状态中当前的 `targetId` 传给 `ludork_performance_detach`。断开会返回更新后的状态，保持游戏继续运行并保留曲线；传入未附加或不匹配的 ID 会返回 `stale_target`。

即使界面正在回看历史，`summary` 仍统计最近 5 秒的采样；若这 5 秒内没有有效帧间隔，则返回 `null`。其中 `frameCount` 和 `intervalCount` 分别表示帧数与有效间隔数，`averageFps`、`minimumFps` 和 `maximumFps` 基于这些有效间隔计算。针对最近一个完整帧间隔，`summary` 还提供 `timeSeconds`、`fps`、`intervalMs`、`activeMs`、`memoryMiB` 和 `targetFps`（最后两项不可用时为 `null`）。

监视器已附加到设备或正在处理其他请求时，扫描或附加会返回 `busy`；若扫描后有其他监视器先连上了该游戏，附加同样返回 `busy`（等待对方断开后重新扫描）。在扫描、附加或断开过程中关闭监视器可能返回 `monitor_closed`。

### 调试蓝图

以下工具与编辑器共用[蓝图调试器](<运行、调试与打包.md#蓝图调试器>)。断点、命中规则和固定观察项会保存在本项目的[调试器设置](<运行、调试与打包.md#调试器设置>)中。图键使用 `Blueprints/<key>`、`CommonFunctions/<key>` 或 `General/<type>/<member>`，不带 `Data/` 前缀和 `.json` 后缀。

在 `General/<type>/<member>` 中保留原类型路径，只对成员 ID 转义。将 `%`、`/`、`\` 分别写成 `%25`、`%2F`、`%5C`。若整个 ID 是 `.` 或 `..`，则写成 `%2E` 或 `%2E%2E`。例如，类型 `Item` 的成员 `A/B` 对应图键 `General/Item/A%2FB`。

事件名须与当前图一致，节点和引脚下标从 0 开始。例如，魔塔模板的 `General/Item/BreakWall` 图中，`onUse` 事件的 `IF` 节点在调试器中显示为 `#4`，传给 MCP 的 `node` 为 `3`。

| 工具 | 权限 | 每次调用都需要的参数 |
|---|---|---|
| `ludork_blueprint_debug_status` | `read` | 无 |
| `ludork_blueprint_breakpoint` | `run` | `sessionId`、`runId`、`action` |
| `ludork_blueprint_debug_control` | `run` | `runId`、`action` |
| `ludork_blueprint_debug_values` | `read` | `runId`、`pauseId` |
| `ludork_blueprint_debug_watch` | `run` | `sessionId`、`runId` |
| `ludork_live_component_read` | `read` | `runId`、`mapContext`、`instanceId` |
| `ludork_live_component_edit` | `run` | `runId`、`mapContext`、`instanceId`、`component`、`member`、`operation` |

先查询调试器状态。返回值包括项目会话 `sessionId`、当前连接 `runId`（运行前为空字符串）、实例筛选和可用实例、每个断点的 `hitMode`、`hitEvery` 和 `hitCount`、观察项、暂停状态、调用栈及最近最多 100 条执行连线记录。

`muted`、`breakOnError` 和 `canPause` 分别表示是否静音、是否在报错时中断以及能否请求暂停。等到 `connected` 和 `synchronized` 均为真后，再触发断点。重新连接会改变 `runId`。暂停、继续或单步请求尚未完成时关闭项目，工具会返回 `project_closed`。`runId` 已失效时返回 `stale_session`。每次单步后或收到 `stale_session`、`stale_pause` 时，请重新查询状态。数字类型的 ID、引用和游标须保留 64 位整数精度。

#### 查看和修改运行中的组件

先调用 `ludork_blueprint_debug_status`，等 `liveEditable` 为真。取返回的 `runId`、`mapContext` 和目标 Actor 在 `instances` 中的 `id`，将该 ID 作为 `instanceId`。向 `ludork_live_component_read` 传入这三个参数，获取组件名称、类型、可编辑的值和列表摘要。换图后要重新获取上下文。

读取一页时，另传 `component` 和 `member`。精灵实例列表用 `instances`，公告板用 `items`。`offset` 从 0 开始，`limit` 取 1 至 64，默认 32。每行返回 `id` 和 `value`。将该行的 ID 作为 `rowId` 传回，即可定位到它所在的页。

`ludork_live_component_edit` 修改正在运行的游戏。切换发射器时将 `member` 设为 `resource`，`operation` 设为 `set`，传入 `"changes":{"resource":"Smoke"}`，清空时把资源名设为 `""`。列表操作 `add` 在末尾添加默认条目，不传行 ID。`set`、`duplicate`、`up`、`down` 和 `remove` 都需要 `rowId`。只有 `set` 需要 `changes`，且每次只写一个字段，例如 `{"visible":false}` 或 `{"text":"集市"}`。

编辑后使用返回的新页面和 `selectedId`。删除最后一项时保留组件，返回 `rows: []`，`count`、`offset` 和 `selectedId` 均为 `0`。

读取时返回 `selectionLost` 或编辑时遇到 `stale_item`，请重新读取列表并选择有效的行 ID。遇到 `stale_session` 或 `actor_missing`，请重新查询 `ludork_blueprint_debug_status` 并确认目标 Actor。

`live_read_failed` 表示未能读取当前数据。遇到 `live_edit_failed`、取消、超时或断线时，已经发往游戏的修改可能已经生效。请先核实结果，再决定是否重试，以免重复添加条目。

#### 管理断点

空闲时，编辑器会先将待处理的输入同步到工作副本，再检查节点，不会保存项目。执行 `enable`、`disable` 或 `remove` 时，传入 `graph`、`event` 和 `node`，或将条目当前的 `id` 作为 `breakpointId` 传入。操作未绑定的断点时请使用 ID。

要设置[命中规则](<运行、调试与打包.md#命中次数与批量操作>)，请按节点执行 `enable` 或 `disable`。省略 `hitMode` 会保留已有规则。选择 `always` 时不要传 `hitEvery`。选择 `nth` 或 `every` 时，`hitEvery` 须为 1 到 2,147,483,647 之间的整数。修改规则后请读取新 ID。

`mute`、`unmute`、`enableAll`、`disableAll` 和 `clearAll` 均不接收目标或命中规则。`clearAll` 会立即移除项目中的所有断点，保留观察项。

#### 控制执行

| `action` | 附加参数和效果 |
|---|---|
| `pause` | 无附加参数。`canPause` 为真时，请求在下一个符合筛选条件的执行节点前暂停。轮询状态，直到 `paused` 为真。 |
| `breakOnError` | 传入 `sessionId` 和布尔值 `enabled`。运行前也可设置。 |
| `observe` | 用 `graph` 指定要跟踪的一张图。空字符串清除 MCP 的跟踪选择。 |
| `instance` | 游戏运行时，将 `instanceId` 设为 `instances` 中选定实例的 `id`。空字符串表示所有实例。 |
| `continue`、`into`、`over`、`out` | 传入当前的 `pauseId`。报错中断后只能用 `continue` 恢复执行。 |

[报错中断](<运行、调试与打包.md#报错时中断>)的位置取决于实例筛选。状态中还包含 `pauseError`、`errorStage`（`input`、`call` 或 `execution`）和 `errorPin`（从 0 开始，未知时为 `-1`）。继续执行会传递原错误。

#### 读取与观察变量

调用 `ludork_blueprint_debug_values` 时，省略 `frameId` 会读取最内层可见的栈帧。调试工具只能读取捕获的值，不能执行 Lua 表达式。

- **顶层值**：用 `offset`（默认 0）和 `limit`（默认 100，范围 1–200）读取已加载的行。`total` 表示当前已加载的行数，`unevaluated: true` 表示该行尚未求值。
- **展开数据**：传入该栈帧中的正数 `reference`，不要传 `offset` 和 `limit`。通过 `scope: "more"` 行可继续读取顶层值；若返回正数 `next`，用同一引用将其作为 `cursor` 请求下一页，`next` 为 0 表示已到末页。引用和游标仅在本次暂停期间有效；离开本次暂停或断开连接时，尚未完成的分页请求会自动取消。
- **固定顶层值**：调用 `ludork_blueprint_debug_watch` 时，传入 `pauseId`、可选的 `frameId` 以及 `valueIndex`（用返回的 `offset` 加上从 0 开始的页内行号；追加的顶层值改用 `rootOffset` 加上页内行号）。`scope` 为 `item` 或 `more` 的行不能单独固定。移除观察项时，在必需参数之外只传状态中从 0 开始的 `watchIndex`。
