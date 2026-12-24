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

默认连接可以检查项目、校验数据、搜索代码和文档、读取近期日志。仅向可信客户端开放访问。需要更多操作时，在 `args` 末尾添加参数，例如 `"--allow", "edit,run"`，然后重新连接。

| 参数 | 作用 |
|---|---|
| `--allow edit` | 修改资源、撤销和重做、管理文件、保存全项目修改。 |
| `--allow run` | 编译、导出、打包 WebGL、导出 Xcode 工程、运行及停止游戏。这些操作可能执行项目代码和插件钩子。 |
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

   编辑 `Particles` 资源时，须提交完整的 `tracks` 数组（按需包含 `distortion`、`curves.distortion`、`ribbon`、`curves.width` 与 `curves.progress`），调整音效事件时须提交完整的 `soundTracks` 数组。两个数组中的轨道名不能重复，图片与音频均使用 `/Game/Assets/` 路径；详见[画面扭曲](<通用粒子.md#画面扭曲>)、[带状轨迹](<通用粒子.md#带状轨迹>)与[音效轨道](<通用粒子.md#音效轨道>)。

   `ludork_resource_validate` 和 `ludork_resource_edit` 都会校验所有非空贴图（含 `distortion.texture`）的[路径与图片扩展名](<通用粒子.md#编辑资源>)，并检查常规贴图、音频文件以及已启用的 `texture` 模式位移贴图是否存在于磁盘上。两项操作还会校验当前生效的曲线引用与类型——标量通道要求 `curve`，渐变要求 `vector4Curve`——且只要轨道包含 `distortion` 对象，即使未启用也会校验 `curves.distortion`。未选中的颜色模式中即使存在未解析引用，也不会阻止编辑。预览背景、扭曲对比开关、辅助线、测试运动及静音仅作用于本地预览，不通过 MCP 写入资源。

   `GameVariables` 须逐个编辑。有 `edit` 权限时，`ludork_variable_delete` 可在内存中移除变量。地图操作使用 `ludork_map_layers`、`ludork_map_paint`、`ludork_map_actors` 和 `ludork_world_place`。移除图层也会移除其图块和 Actor。请通过 `Tilesets` 和 `AutoTiles` 为地图图块指定材质；在 `Materials` 中编辑材质图，并执行**导出**生成 `compiledContent`。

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

在 Windows 或 macOS 上，具有 `run` 权限的客户端还可以通过 `ludork_project_start` 打包 C++ Source 项目。例如，`{"operation":"ios-xcode","enableVirtualJoystick":true}` 会导出启用虚拟摇杆的 iOS 工程。编辑器先执行导出和打包前钩子，再按已保存的发行版本与内部测试包（dev）设置，将产物写入项目的 `dist` 目录。该操作不接受凭据或自定义输出路径。

以下打包操作都接受 `compileLua`。所有可选开关均为布尔值，默认 `false`。传入当前操作不支持的参数会返回 `invalid_arguments`。

- [`web-pack`](<运行、调试与打包.md#webgl>) 还接受 `enableVirtualJoystick` 和用于 [h5mota 接入](<h5mota API 接入.md>)的 `enableH5motaApi`。Ludork 服务器集成保持关闭。
- [`macos-xcode` 和 `ios-xcode`](<运行、调试与打包.md#xcode-工程>) 还接受 `encryptShaders`、`encryptData`、`encryptSaves` 和 `useLdPak`。其中只有 `ios-xcode` 支持 `enableVirtualJoystick`。请在构建用的 Mac 上配置签名和可选的服务器连接。

将返回的 `taskId` 传给 `ludork_task_status`，通过 `finished` 和 `success` 判断任务是否完成并成功。运行时，`connected` 表示编辑器已能与游戏通信。读取 `ludork_task_logs` 后，用 `nextCursor` 作为下次读取的 `cursor`。编辑器保留最近一次任务及最多 2,000 行日志（每行最多 4,096 个字符），默认每页返回 100 行（最多 500 行）；`truncated` 为真表示更早的日志已移出缓冲区。调用 `ludork_task_cancel` 并传入该任务 ID 可取消准备或打包，或停止游戏。
