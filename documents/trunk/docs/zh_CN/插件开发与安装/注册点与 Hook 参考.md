# 注册点与 Hook 参考

本页汇总 `IPluginRegistrar` 提供的所有注册方法、命令上下文、宿主桥接接口与生命周期 Hook。所有注册操作只能在 `IEditorPlugin.Register` 中完成；留空的 `Register` 方法（如新建模板默认生成）同样合法。

## 作用域与执行顺序

- **生效作用域**：启动页仅加载全局插件；项目窗口会将全局插件与当前项目插件合并生效，覆盖普通菜单、MCP 工具、地图右键菜单、文本提示、显示名称、Export／Run／Pack Hook 与导出参与者指纹。每个窗口都使用自身项目对应的注册，即使另一个项目窗口已获得焦点。
- **来源优先级**：在各自作用域内，工作目录与用户目录的注册记录按插件 ID 合并，工作目录副本优先；仅有被选中的副本会提供命令、工具、提供器与 Hook。
- **排序与唯一性**：提供器与 Hook 按“先全局插件、后项目插件”的顺序执行；菜单项按菜单位置与 `Order` 排序，排序值相同时全局命令在前。插件 ID 与命令 ID 必须在有效的“全局＋当前项目”集合内唯一——普通菜单命令与地图项右键菜单命令共用同一个命令 ID 命名空间。发生冲突时注册失败且不会覆盖已有注册。不同项目作用域之间允许复用 ID，且单个项目的加载失败不会影响全局插件或其他项目插件。

## MCP 工具

在 `Register` 中调用 `RegisterToolset(new PluginToolset(name, tools))`。只有显式注册的工具才会出现在 MCP 中，菜单命令和 Hook 不会自动开放。下例使用 `Ludork.Plugin.Abstractions` 和 `System.Text.Json.Nodes` 读取编辑器中的 UI 资源，包含未保存的修改。

```csharp
public void Register(IPluginRegistrar registrar)
{
    JsonObject schema = new()
    {
        ["type"] = "object",
        ["properties"] = new JsonObject
        {
            ["key"] = new JsonObject { ["type"] = "string" }
        },
        ["required"] = new JsonArray("key"),
        ["additionalProperties"] = false
    };
    registrar.RegisterToolset(new PluginToolset("ui", [
        new PluginToolDefinition("read_type", "Read a UI asset's type by key.",
            PluginToolAccess.Read, schema, async (context, args, token) =>
            {
                string key = args["key"]!.GetValue<string>();
                JsonObject asset = await context.ReadResourceAsync("UI", key, token);
                return asset["value"]?["type"]?.DeepClone();
            })
    ]));
}
```

工具集名和工具名须匹配 `[a-z][a-z0-9_]*`。Ludork 将清单中的插件 ID 转为小写，并将点号和连字符替换为下划线。若 ID 为 `Example.UiTools`，示例中的工具名为 `ludork_plugin_example_uitools_ui_read_type`。转换后重名会导致注册失败。[授权该插件](<../编辑器用户指南/用 MCP 连接 AI 工具.md#选择权限>)后，传入 `{"key":"Title"}` 即可查看 Title 界面的类型。

每个 `PluginToolDefinition` 包含名称、说明、`PluginToolAccess`、输入结构和异步处理函数。输入须为对象。所有对象（含嵌套对象）都要声明 `properties` 和 `additionalProperties: false`。可用 `required` 数组指定必填字段，仅限已声明的字段且不得重复。宿主保留 `revision` 和 `confirmation` 两个顶层参数名。用 `type` 声明字符串、32 位整数、数字、布尔值、对象或带 `items` 的数组。可以添加非空的 `enum` 数组和 `description`，使用不支持的关键字会导致注册失败。

处理函数接收 `PluginToolContext`、包含参数的 `JsonObject` 和 `CancellationToken`，返回 `Task<JsonNode?>`。执行异步操作时传递取消令牌。上下文仅在本次调用期间有效。`ReadResourceAsync(section, key, token)` 返回 `ludork_resource_read` 结果中的 `data` 对象。请勿在结果和日志中包含凭据或私密设置。若处理函数抛出异常，`Run` 会将任务标记为失败，其他调用返回 `plugin_failed`。

`PluginToolContext.Revision` 表示处理函数启动时的项目修订号。调用期间可通过 `MapEditorHost` 读取快照并调用 `ValidateRegion`。此接口没有建议地图，不提供原生 Actor 渲染，也不能直接保存。只有 `Run` 工具能调用 `RunProjectScriptAsync`，入口文件必须位于该插件自己的目录中。若先预览再应用，请随候选结果保留项目修订号和地图快照的 `Revision`。项目已变化时拒绝应用，并在[区域编辑](<../编辑器用户指南/用 MCP 连接 AI 工具.md#检查并保存修改>)中通过 `baseRevision` 传回地图修订号。

| 权限 | 处理函数约定 |
|---|---|
| `Read` | 返回 JSON，保持项目不变。 |
| `Edit` | 返回一项操作，由编辑器应用到工作副本。客户端调用外层工具时提供当前 `revision`。保存仍需单独审阅变更并显式执行。 |
| `Run` | 确保项目空闲且已保存全部修改。客户端收到 `taskId`。用 `context.WriteLine(message)` 记录进度。结果保存在 `ludork_task_status` 返回的 `data.output` 中。查询状态、读取日志和取消任务都需要该插件的授权。启动和取消任务还需要 `run` 权限。 |
| `Delete` | 预检时以 JSON 字符串返回项目相对文件路径。编辑器检查引用并处理删除。 |

`Edit` 支持 `resource_edit`、`resource_create`、`resource_batch`、`map_paint`、`map_layers`、`map_actors`、`map_replace_region` 和 `world_place`。例如，要修改现有粒子效果的模拟频率，可返回 `{"operation":"resource_edit","arguments":{"section":"Particles","key":"Sparks","changes":{"simulationRate":60}}}`。

使用 `Delete` 时，Ludork 会同时注册带 `_preview` 后缀的预检工具。传入工具参数和当前 `revision` 进行预检。核对目标后，在两分钟内通过同一连接调用配对的删除工具，传入相同的参数、版本和一次性 `confirmation`。同一连接上新的预检会使前一次预检的确认凭据失效。编辑器会再次核对目标并删除文件，期间不会再次执行插件处理函数。[删除立即生效且无法撤销](<../编辑器用户指南/用 MCP 连接 AI 工具.md#管理文件>)。

## 菜单命令

`RegisterMenuCommand(PluginMenuCommand)` 将命令添加到 `File`、`Edit`、`Game`、`Database`、`Help` 或 `Plugins` 菜单。命令 ID 必须非空且在有效集合内唯一，`Order` 决定命令在菜单内的排序位置。

| `PluginMenuCommand` 字段 | 含义 |
|---|---|
| `Id` | 非空命令 ID，在有效集合内唯一 |
| `Location` | 上述六个菜单位置之一 |
| `Order` | 菜单内的数值排序键 |
| `Label` | 已本地化的显示文本 |
| `Handler` | 异步 `PluginMenuHandler` 委托 |

传入 `Handler` 的 `PluginMenuContext` 提供可选的项目路径、编辑器语言、只读插件目录、可写插件数据目录、消息 UI、文本提示刷新触发器、按插件隔离的密钥存储、可选的宿主桥（蓝图助手、项目蓝图工作区与资源清理），以及 `CancellationToken`。引用 `Ludork.Plugin.Avalonia` 的源码插件可将 `UserInterface` 转换为 `IAvaloniaPluginUserInterface` 以获取真实的父窗口。成功时返回 `PluginResult.Completed()`，已处理的失败返回 `PluginResult.Failed(error)`。

## 地图项右键菜单命令

`RegisterMapContextMenuCommand(PluginMapContextMenuCommand)` 在用户右键点击地图列表中的地图项时，将插件命令追加到内置命令之后（右键点击地图列表空白处时不显示）。命令 ID 与普通菜单命令共用唯一命名空间，`Order` 决定插件命令排序，`Label` 为已本地化的显示文本。

| `PluginMapContextMenuCommand` 字段 | 含义 |
|---|---|
| `Id` | 非空命令 ID，在有效集合内唯一 |
| `Order` | 数值排序键 |
| `Label` | 已本地化的显示文本 |
| `Handler` | 异步 `PluginMapContextMenuHandler` 委托 |

`PluginMapContextMenuContext` 提供被右键点击的 `MapKey`、项目路径、编辑器语言、插件目录、消息 UI、文本提示刷新触发器、密钥存储、`CancellationToken` 与 `MapEditorHost`，返回值同为 `PluginResult`。

### `IMapEditorHost` 契约

`IMapEditorHost` 是严格受限的读写边界——插件无法获取 `ProjectDataStore`、编辑器 ViewModel、`MapPanel`、宿主控件或可变编辑器 JSON。

| `IMapEditorHost` 成员 | 含义 |
|---|---|
| `ProjectPath` | 已打开项目的根目录 |
| `CellSize` | 来自已编译引擎声明的只读源格子尺寸，与预览缩放无关 |
| `SuggestedMapKey` | 打开插件时对应的地图键（可用时） |
| `ListMaps()` | 返回含键名与显示名的有序地图摘要列表 |
| `ReadMap(mapKey)` | 当前内存地图的不可变快照 |
| `ReadTileset(tilesetKey)` | 不可变的图块集快照 |
| `ListActorBlueprints()` | Actor 蓝图摘要（`Key` 为规范类引用，`DisplayName` 为项目蓝图键） |
| `ReadActorBlueprintPreview(blueprintReference)` | 已有 Actor 蓝图在 `(0, 0)` 格的解析后默认外观 |
| `AcquireActorPreview(snapshot)` | 获取解析后 Actor 快照的原生材质预览句柄（`IPluginActorPreview`） |
| `ResolveAssetFile(assetPath)` | 在最终编辑器文件 I/O 阶段解析逻辑资产路径；不可用时返回空字符串 |
| `GetSaveDirectoryAsync(cancellationToken)` | 返回项目绝对用户存档目录路径，且不创建目录 |
| `ReplaceLayerAndSaveAsync(request, cancellationToken)` | 经 revision 校验的图层替换与单地图直接保存 |
| `ReplaceActorsInRegionAndSaveAsync(request, cancellationToken)` | 经 revision 校验的指定图层矩形区域内 Actor 摆放替换 |
| `ValidateRegion(request)` | 预检地形与 Actor 的组合替换，地图和撤销记录不变 |
| `ReplaceRegionAndSaveAsync(request, cancellationToken)` | 重新校验候选结果，一次保存地形与 Actor |
| `RunProjectScriptAsync(scriptPath, request, cancellationToken)` | 使用当前项目的游戏运行时执行 Lua 入口脚本并返回 JSON 对象结果 |

`GetSaveDirectoryAsync` 直接从已保存的 `Scripts/Entry.lua` 读取静态 `APP_NAME`，并遵循[桌面游戏目录规则](<../编辑器用户指南/项目设置与资产布局.md#游戏配置>)。它既不执行 Lua 也不创建目录；若应用名不可读或不合法、用户主目录不可用或操作被取消，调用将失败。

### 地图、图块集与 Actor 快照

- **地图与通行快照（`PluginMapSnapshot`）**：暴露地图标识、尺寸、不透明的 `Revision`（写入请求须原样回传）、带 `Visible` 标志的有序图层、矩形 `Tiles` 与 `AutoTiles`，以及与地图等大的 `Passage` 矩阵。每个 `PluginMapPassage` 提供地形 `Passable` 与综合可见地形层、自动图块、地图边界及两端方向限制解析出的 `Up`、`Right`、`Down`、`Left` 移动权限；Actor 占位独立处理。
- **图块集与资产路径**：图块集快照包含图块尺寸、总数与通行性。图块集与 Actor 的 `AssetPath` 保持大小写精确的 `/Game/Assets/...` 逻辑路径——仅在执行最终原生文件 I/O 时调用 `ResolveAssetFile`，切勿在快照或中间缓存中使用。
- **Actor 快照（`PluginMapActorSnapshot`）**：每个图层暴露不可变的 Actor 快照，携带 `Tag`、`BlueprintReference` 及由地图编辑器同款蓝图／脚本与实例覆盖解析器计算出的外观。`SourceRect` 为解析后的静态纹理矩形（已包含角色朝向的首帧，无需重新推导角色图集布局）。
- **Actor 变换、表面属性与占位**：平移、缩放、原点、旋转、`SurfaceProperties`、`Material`、`MaterialParameters` 与 `PreviewOpacity`（不可见 Actor 为 `0.25`，可见时为 `1.0`）均已预解析。`PluginMapActorSnapshot.SurfaceProperties` 为 `Ludork.Plugin.Abstractions.SurfaceProperties` 记录，包含 `Hue`、`Opacity`、`LightBlock` 与 `LightingWeight`（默认值依次为 `0`、`1`、`0`、`1`）。缺少外观时 `AssetPath` 为空且 `SourceRect` 为 `null`，可用于绘制单元格占位。渲染缩放应以 `CellSize` 为准，而非图块集图块尺寸。
- **原生 Actor 材质预览**：调用 `IMapEditorHost.AcquireActorPreview(snapshot)` 可使用原生材质渲染解析后的源帧。返回的 `IPluginActorPreview` 提供 `Changed` 事件以及含预乘 BGRA 像素、尺寸、`OffsetX`／`OffsetY` 和材质错误的 `Frame`。请在应用 Actor 变换前将 `OffsetX`／`OffsetY` 相对源帧原点叠加（顶点位移可能扩大输出帧）。隐藏预览时将 `IsActive` 设为 `false`，不再使用时释放句柄；源帧动画仍由插件自行推进。

### 图层与 Actor 区域写入

- **图块图层替换（`PluginMapLayerWriteRequest`）**：指定地图与图层，回传 `BaseRevision` 与 `ExpectedTilesetKey`，并提供完整 `Height × Width` 形状的 `Tiles` 与 `AutoTiles` 矩阵。若需局部编辑图块，请复制快照矩阵后仅修改目标矩形再提交。`PluginMapWriteResult` 区分成功、revision／图块集冲突与错误，并返回最新 revision。校验或写入失败不会改动编辑器内存、撤销历史或界面。
- **Actor 区域替换（`PluginMapActorRegionWriteRequest`）**：指定 `MapKey`、`LayerName`、`BaseRevision`、从 0 开始计数的矩形 `PluginMapRegion(X, Y, Width, Height)`、必填的 `PreserveBaseClassReference` 以及非空的 `PluginMapActorPlacement(BlueprintReference, X, Y)` 列表。宿主会保留矩形外的所有 Actor，以及矩形内解析类继承自 `PreserveBaseClassReference` 的 Actor，仅移除矩形内其他 Actor 及其实例覆盖，并保持被保留记录原样不变。Tile 与自动图块不受影响。
- **Actor 摆放校验**：新增摆放项必须引用有效的 Actor 蓝图，落在矩形内互不重复的可通行格上，且不得与被保留 Actor 或其他图层 Actor 重叠；宿主自动分配地图内唯一标签。隐藏图层、无效边界、无法解析的类、既有标签无效或重复以及 revision 冲突均会在写入前被拒绝。
- **组合替换（`PluginMapRegionWriteRequest`）** 需要 `MapKey`、`TerrainLayerName`、`ActorLayerName`、`BaseRevision`、`ExpectedTilesetKey`、`Region`、`Tiles` 和 `Placements`。地形层和 Actor 层都必须可见，可以是同一层。`Tiles` 必须有 `Region.Height` 行，每行 `Region.Width` 个可空图块索引。`null` 清空对应图块。地形层矩形内的自动图块全部清空。
- **Actor 清除与放置。** 组合替换会移除 Actor 层矩形内的全部 Actor 及其标签和实例覆盖。传入空的 `Placements` 列表时只清除旧 Actor。新 Actor 使用地图绝对坐标，宿主依据替换后的地形及保留的 Actor 校验位置。其他图层和矩形外的内容保持原样。
- **通行校验。** 设置 `RequireOpenGround = true` 时，合并各层后的地形必须满足清空的格子可通行、绘制的格子不可通行，且矩形内共边的可通行格之间能相互移动。默认值为 `false`。`ValidateRegion` 返回 `PluginMapWriteResult`，不会保存。确认应用时仍须传回原修订号。
- **直接保存与撤销语义**：任一写入成功后，宿主都会更新内存地图、原子保存单个 `Data/Maps/<mapKey>.json`、向该地图撤销栈压入一步撤销记录、推进 revision 并刷新目标地图与图层。同一张地图上已有的未保存编辑会随本次保存一并落盘；其他地图与项目文档既不会被保存也不会清除脏标记。执行撤销会恢复写入前的内存状态并将地图标记为脏，但不会自动保存。
- **待处理路径变更保护**：若目标地图存在尚未保存的关联路径变更，写入会被拒绝；请先执行一次全局保存。

### 项目脚本执行

`RunProjectScriptAsync` 以项目根目录为工作目录，调用项目自身的游戏可执行文件运行已存在的绝对路径 `.lua` 或 `.luac` 入口脚本，并传入独立的 `JsonObject` 请求（不调用常规 `Entry`，也不保存项目文档）。

- **前置条件**：存在未保存的非地图项目文档时请求会被拒绝；C++ Source 项目须具备最新的原生构建。若无法从 `Scripts/Entry.lua` 解析 `APP_NAME`，执行也会失败。
- **参数与初始化**：入口脚本通过 `arg[1]` 获取临时请求 JSON 路径、通过 `arg[2]` 获取必须写入的结果 JSON 路径、通过 `arg[3]` 获取解析后的 `APP_NAME`。加载项目模块前请先调用 `Engine.setAppName(arg[3])`，以确保用户数据与资源覆盖正常生效。运行依赖材质的脚本前，请先导出材质。
- **结果契约与限制**：退出前须向 `arg[2]` 写入单个 JSON 对象。`PluginProjectScriptResult.Success` 表示进程执行与结果解码成功，`Data` 保存返回的 JSON 对象，`Error` 描述宿主层错误（插件自定义载荷字段由插件自行处理）。结果超过 32 MiB、JSON 缺失或无效、进程以非零退出码结束，或执行期间检测到项目输入文件变更，都会导致请求失败。
- **进程生命周期**：宿主捕获标准输出与标准错误，在收到取消信号或超过 60 秒后终止子进程，并自动清理临时请求／结果目录。由于脚本在完整子进程而非受限沙箱中运行，其加载内容由脚本自行决定；官方插件 [Mota Map Fill](<官方插件/Mota Map Fill.md>) 即借助此入口在不启动场景的情况下解码存档并计算战斗预览。

## 文本提示与显示名称

`RegisterTextHintProvider(ITextHintProvider)` 用于注册同步文本提示解析器。`TextHintContext` 提供项目路径、编辑器语言与当前字段文本。

`RegisterDisplayNameProvider(IDisplayNameProvider)` 用于注册同步显示名称解析器，覆盖蓝图节点标题与分类路径段（`DisplayNameKind.BlueprintNode`）以及蓝图变量标签与端口名称（`DisplayNameKind.Label`）。`DisplayNameContext` 提供 `ProjectPath`、`EditorLanguage`、`Kind`、原始标识符 `Key` 以及元数据声明的 `ExplicitName`。返回 `null` 时继续尝试后续提供器，全部未接管时回退至 `ExplicitName` 或默认的英文标识符分词格式。

两类提供器链均按插件顺序依次执行，以首个非空结果为准；调用 `ITextHintRefresh.Invalidate()` 或切换编辑器语言时会一并刷新，抛出的异常记录为插件诊断。

## Before Export、Before Run 与 Before Pack

- **Before Export（`RegisterBeforeExportHook`）**：接收 `IProjectExportHook`（在 `IProjectOperationHook` 基础上新增 `ProjectExportFiles GetFiles(string projectPath)`）。`GetFiles` 仅检视而不修改文件，返回项目相对的具体文件路径列表 `InputPaths` 与 `OutputPaths`，不得重复且输入与输出不得重叠（尚未创建的输入文件也必须声明，以便后续检测到其生成）；实际导出工作在 `ExecuteAsync` 中完成。
- **导出顺序与指纹**：导出操作先保存并校验项目，再按顺序执行 Export Hook、生成通用数据与 UI 文件、编译蓝图并记录成功状态。编辑器会对声明的文件以及导出插件身份（项目插件含项目作用域）计算指纹，以判定是否需要再次导出。点击**导出**、确认**导出后运行**以及每次编辑器**打包**都会执行 Export Hook；若 before-Run Hook 修改了导出输入，启动运行前会强制重新导出。详见[编译、导出与运行](<../编辑器用户指南/运行、调试与打包.md#编译导出与运行>)。
- **Before Run 与 Before Pack（`RegisterBeforeRunHook`、`RegisterBeforePackHook`）**：接收 `IProjectOperationHook`，在对应操作前依次执行。编辑器游戏打包会先执行完整导出，再执行 before-Pack Hook，并在 Hook 完成后复核导出状态，若输入或产物发生变化则停止打包。[将 Source 转换为 Standalone 项目](<../编辑器用户指南/运行、调试与打包.md#将-source-转换为-standalone-项目>)仅执行 Export Hook，跳过 before-Pack Hook 及其打包排除规则。任一 Hook 返回失败或抛出异常都会中止后续 Hook 并阻断操作；实现时应响应 `CancellationToken` 并通过 `IPluginOutput` 汇报进度。

| 操作上下文字段 | 含义 |
|---|---|
| `ProjectPath` | 已打开项目的根目录 |
| `EditorLanguage` | 当前编辑器语言键 |
| `Operation` | `ProjectOperationKind.Export`、`Run` 或 `Pack` |
| `Packaging` | 仅在 before-Pack Hook 中非 `null`；Export 与 before-Run 中为 `null` |
| `Output` | 仅支持追加的操作输出 |
| `TextHints` | 请求刷新文本提示与显示名称 |
| `CancellationToken` | 当前操作的取消令牌 |

当 `Packaging` 非 `null` 时，`IProjectPackaging` 暴露以下打包控制成员：

| `IProjectPackaging` 成员 | 含义 |
|---|---|
| `UseLuac` | 用户是否在打包选项中勾选了 Lua 编译 |
| `UseLdPak` | 打包时是否将应用排除规则后的 `Assets`、`Data` 和 `Scripts` 目录树归档为发行包根目录下的 `Assets.ldpak`、`Data.ldpak` 和 `Scripts.ldpak` |
| `CompileLuaDirectory(relativePath)` | 指定打包时要编译的 Lua 目录，路径相对于项目根目录。指定整个 `Scripts` 目录也会编译蓝图内嵌代码。见[打包蓝图代码](<../编辑器用户指南/运行、调试与打包.md#打包蓝图代码>)。 |
| `ExcludeFile(relativePath)` | 将项目相对文件从最终发行包中排除 |
| `ExcludeDirectory(relativePath)` | 将项目相对目录树从最终发行包中排除 |

例如，before-Pack Hook 可调用 `context.Packaging?.ExcludeDirectory("Assets/ConceptArt")` 将概念原画保留在项目中并从游戏发行包中排除。即使未加载任何插件，[内置排除规则](<../编辑器用户指南/运行、调试与打包.md#打包与排除的文件>)仍会生效。

## 新建项目模板合并 Hook

`RegisterTemplateMergeHook(IProjectTemplateMergeHook)` 允许全局插件在**新建项目**将玩法模板叠加到空模板上时合并结构化资产：

- `GetManagedFiles(ProjectTemplateMergeContext)` 返回由该插件接管合并的项目相对路径（使用 `/` 分隔）；`ludork-toolchain pack game-template apply` 会跳过这些路径，不再整文件覆盖。多个插件不得认领同一路径。
- `MergeAsync(ProjectTemplateMergeContext)` 读取空模板副本（`BaseProjectPath`）与玩法模板副本（`GameTemplatePath`）并将合并结果写回 `BaseProjectPath`。任意失败都会中止新建并清理暂存目录。

## 蓝图助手

蓝图助手通过常规 `PluginMenuCommand` 注册入口，并自行管理 UI、设置与会话历史（宿主不提供助手窗口或控件，`IAvaloniaPluginUserInterface` 仅提供可选的父窗口）。在项目窗口中，`PluginMenuContext.BlueprintAssistantHost` 提供项目路径、建议的当前蓝图、可用蓝图键列表与 `CreateSession`。

- **会话与工作区边界**：`IBlueprintAssistantSession` 绑定到单个已有蓝图，暴露其基础 revision 与 `IBlueprintAssistantWorkspace`。工作区支持列出与读取蓝图、查询 API 目录、搜索或读取白名单内的项目源码、查询官方文档、校验候选修改并暂存提案，但无法直接修改蓝图或访问任意编辑器服务。
- **审批与应用**：插件 UI 持有会话，在用户确认后显式调用应用或放弃。应用时会重新校验基础 revision 与候选合法性，记录一步撤销快照，将项目数据标记为脏，并刷新该蓝图已打开的编辑器窗口，但不会自动写入磁盘。
- **密钥管理**：请将 API Key 存储在按作用域隔离的 `PluginMenuContext.SecretStore` 中；详见[保存密钥](<Avalonia UI、密钥与本地化.md#保存密钥>)。

### 官方文档查询

| 文档成员 | 返回结果 |
|---|---|
| `SearchDocumentationAsync(query, maxResults, cancellationToken)` | 在标题、路径与完整 Markdown 中按关键词匹配，返回文档键、摘要与官方页面 URL |
| `ReadDocumentationAsync(documentKey, startLine, lineCount, cancellationToken)` | 按文档键与从 1 开始的行号范围返回带行号的 Markdown 文本及官方页面 URL |

这两个方法会按需拉取固定官网上对应编辑器所选文档版本与语言的搜索索引（与[在线文档](<../编辑器用户指南/启动页、工作区与快捷键.md#在线文档>)保持一致），并在单轮请求工作区内复用同一缓存快照。它们仅接受查询词与文档键（不接受项目路径或任意 URL）。索引缺失、无效或网络故障时会返回工具错误，且不会切换文档版本或语言。

文档结果上限为 12,000 个字符：若存在 `nextLine`，可从该行继续读取；若存在 `truncatedLine`，说明某超长单行尾部被截断，续读应从下一行开始。具体蓝图 API 仍以 API 目录元数据为准；详见 [Blueprint AI 官方文档查询](<官方插件/Blueprint AI.md#官方文档>)。

## 项目蓝图工作区

在项目窗口中，`PluginMenuContext.BlueprintWorkspace` 暴露 `IPluginBlueprintWorkspace`（其 `ProjectPath` 为项目根目录的绝对路径）。调用 `CaptureAsync(cancellationToken)` 可获取包含当前内存蓝图编辑的 `IPluginBlueprintSnapshot`；若项目当前不可编辑，工作区会抛出 `PluginWorkspaceUnavailableException`。

| 快照成员 | 含义 |
|---|---|
| `GeneralData` | 按通用数据类型键映射其枚举模块名（`EnumModule`）与成员 ID 列表（`Members`） |
| `ManagedBlueprintPaths`、`PathComparer` | 编辑器已托管蓝图的绝对路径集合，以及项目文件系统的路径比较器 |
| `DescribeClass(reference)` | 返回 Lua 类的规范引用、继承链与可编辑字段 Schema；未知类返回 `null` |
| `ResolveBlueprints(additional, fields, cancellationToken)` | 结合托管蓝图与额外的 `PluginBlueprintSource(Path, Data)` 条目，解析类继承链及所选字段的生效值 |
| `CheckDestination(projectRelativePath)` | 检查 `Data/Blueprints` 下以 `.json` 结尾的项目相对路径，返回 `Available`、`Occupied` 或 `Invalid`（任意路径段使用[保留名](<../快速入门/项目模板.md#模板参考>)时返回 `Invalid`） |
| `CreateAsync(blueprints, cancellationToken)` | 批量原子创建 `PluginBlueprintCreation(Path, Parent, Attributes)` 蓝图文件（含初始事件图）并刷新编辑器 |

传给 `ResolveBlueprints` 的每个额外来源须提供项目 `Data` 目录下的绝对 `.json` 路径及蓝图 JSON 对象；路径已被编辑器托管时以托管版本为准，返回的 `PluginResolvedBlueprint` 以绝对路径 `Path` 标识蓝图。调用 `CreateAsync` 时，各父类须派生自 `Engine.Actor`（可为 Lua 类、已有项目蓝图或同一批次中的另一份蓝图），所有目标路径须可用且互不重复，且文档 revision 须与快照一致（若 revision 已变更则抛出 `PluginWorkspaceUnavailableException`，需重新获取快照后重试）。[通用数据蓝图导出](<官方插件/通用数据蓝图导出.md>)即通过此工作区批量创建缺失的 Actor 蓝图。

## 资源清理

在项目窗口中，`PluginMenuContext.ResourceCleanupHost` 暴露 `IResourceCleanupHost`。插件负责扫描窗口 UI、内置原生保留清单与最终确认；宿主负责静态引用分析、报告校验、项目保留清单持久化以及移至系统回收站／垃圾篓。

| 成员 | 含义 |
|---|---|
| `ProjectPath` | 已打开项目的根目录 |
| `ReadKeepPathsAsync` / `SaveKeepPathsAsync` | 读取或替换 `EditorCache/ResourceCleanupKeep.list` 中的项目追加项（保存空列表会删除该文件） |
| `ScanAsync(nativeKeepPaths, userKeepPaths, progress, cancellationToken)` | 分析静态引用并返回含候选文件、类别、大小与扫描问题的不可变报告 |
| `TrashAsync(reportId, progress, cancellationToken)` | 重新校验并将报告中的全部候选移至回收站／垃圾篓，返回已移走路径、剩余路径及错误信息 |

`ResourceCleanupProgress` 报告当前阶段、已完成／总数计数与当前处理路径。包含扫描问题的报告不能执行清理，且项目输入一旦变更原报告即失效。若系统回收站或垃圾篓不可用，宿主绝不回退为永久删除。扫描边界与审阅流程见 [Resource Cleanup](<官方插件/Resource Cleanup.md>)。

## 不支持的扩展点

目前没有面向宿主停靠面板、工具栏、任意右键菜单、自定义数据类型或编辑器事件的公开 Hook。`RegisterMapContextMenuCommand` 是唯一的右键菜单扩展点。插件可由命令打开自己的 Avalonia 窗口，但不能向编辑器自有视图中注入控件。
