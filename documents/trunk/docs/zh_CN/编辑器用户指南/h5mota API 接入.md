# h5mota API 接入

Ludork 的 WebGL 打包器与 Lua 运行时内置了对[魔塔广场（h5mota）开发者 API](https://h5mota.com/creator/api/) 的支持。启用后，所有游戏模板均可获得开局人数上报、前台游玩时长统计、难度与楼层元数据生成以及通关成绩提交能力。

## 前置条件与项目标识

- **项目类型与目标平台**：需要 **C++ Source** 项目并打包为 [WebGL](<运行、调试与打包.md#webgl>)。该接入不依赖 Ludork 服务器，可独立启用。
- **作品登记名（`APP_NAME`）**：接口会将 `Scripts/Entry.lua` 中的 `APP_NAME` 作为平台的 `name` 参数提交，因此它必须与魔塔广场路径 `/games/<APP_NAME>/` 中的作品登记名完全一致。更改 `APP_NAME` 同时会切换[用户数据目录](<项目设置与资产布局.md#游戏配置>)，且不会自动迁移已有存档。
- **既有项目源码**：旧项目需包含最新的 Web 平台宿主模板（含 h5mota 配置占位符的 `Engine/PlatformHosts/Web/index.html` 以及 `Engine/PlatformHosts/Web/main.js`）。打包前可先运行 `ludork-pack web-pack --check --enable-h5mota-api <项目>` 校验支持情况与元数据。

## 启用与打包

可通过以下任意一种 WebGL 打包入口启用 h5mota 接入：

- **编辑器**：打开**文件 → 打包项目**，选择 **WebGL**，勾选**接入h5mota API**。此选项仅适用于 WebGL，每次打开**打包项目**时都会重置为未勾选。
- **命令行**：先在编辑器内完成**导出**，再执行 `ludork-pack web-pack --enable-h5mota-api <项目> [dist]`。搭配 `--check --enable-h5mota-api` 可仅校验前置条件、项目支持与元数据而不执行构建。
- **MCP**：在 Windows 或 macOS 上具备 `run` 权限时，可调用 `ludork_project_start` 并传入 `{"operation":"web-pack","enableH5motaApi":true}`（详见[用 MCP 连接 AI 工具](<用 MCP 连接 AI 工具.md#运行项目>)）。

### 打包产物与本地测试

启用 h5mota 后，`index.html` 会优先加载固定小写的入口文件 `main.js`。部署时须保留 `main.js`、带哈希的运行时文件（`Main.<hash>.js`、`Main.<hash>.wasm`、`Main.<hash>.data`）以及打包生成的 `project/` 目录（`project/data.js` 与 `project/floors.min.js`，如有）。

> **警告**：由于魔塔广场上传接口允许跨域请求，在本地试玩启用了该选项且 `APP_NAME` 为已登记塔名的发行包时，除非拦截或模拟网络请求，否则会直接向线上发送真实的统计与成绩数据。

## 配置难度与楼层元数据

打包器会读取以下两个可选的项目文件，在 `project/` 下生成供平台识别的元数据：

### 难度配置（`Data/Configs/H5Mota.json`）

未配置难度时，游戏默认上报空难度名及编号 `0`。如需定义具名难度，可创建 `Data/Configs/H5Mota.json`，在 `difficulties` 数组中为每个难度提供唯一的非空 `name`、非空 `title` 以及安全整数编号 `hard`：

```json
{
  "difficulties": [
    { "name": "Easy", "hard": 1, "title": "简单" },
    { "name": "Normal", "hard": 2, "title": "普通" }
  ]
}
```

- 打包时会校验结构、重名情况以及 `name`/`title` 的 UTF-8 编码合法性（出错时会指出文件路径、数组下标与字段名），并据此生成 `project/data.js`。
- 在默认地图流程中，首次进入地图前将游戏变量 `H5MotaDifficulty` 设为目标难度的 `name` 即可选中该难度；未设置时默认采用配置中的第一项。
- 请在魔塔广场后台登记匹配的难度与结局，以便正确统计通关人数。

### 楼层统计（`Scripts/Source/Configs/RegionDict.lua`）

打包时，打包器会静态解析 `Scripts/Source/Configs/RegionDict.lua` 中以字面量定义的两级区域表（不执行项目 Lua），据此生成 `project/floors.min.js`。重复的楼层路径只计一次，每个组合式大地图计为一层（魔塔示例模板共四层）。

## 魔塔模板的通关结算

**魔塔**模板已内置一套开箱即用的通关结算流程。

在 `Map_03` 上触碰位于 (9, 9) 的 Actor 时，会弹出「是否结算游戏？」。选择「否」或取消即可继续游玩；选择「是」会运行 [`GlobalFunctions.Scene.GameClear`](<../Lua 与蓝图脚本/节点函数/Scene.md#scene>)，完成后由 Actor 的蓝图调用 `BackToTitle` 返回标题。即使未开启 WebGL h5mota 接入也会弹出该询问，此时选「是」直接返回标题。战败和内置的 Ludork 服务器排行榜均不会触发此流程。

启用接入后，通关结算依次经过四个步骤：

1. **选择榜单**：玩家从 `H5MotaBoards.lua` 配置的榜单中选择一项（超过三个榜单时自动分页），或直接跳过提交。
2. **填写署名**：独立的署名窗口 `WindowH5MotaName` 以空输入框打开，供填写显示名或 h5mota 数字 ID。留空即可匿名提交，不会修改游戏内角色名；若玩家已在广场登录且署名包含其数字 ID，平台会自动关联到该账号。
   - **键盘与取消操作**：按 **Tab** 依次在输入框、「取消」与「继续」间切换（**Shift+Tab** 反向切换），上方向键回到输入框，左右方向键分别选中「取消」和「继续」；返回按钮、鼠标右键和 **Esc** 均可取消署名。
3. **核对并提交**：选择「继续」后展示成绩摘要以供最终确认。提交期间，「正在提交成绩…」提示会保持显示且无法手动关闭。
4. **结果与超时**：放弃提交、取消署名或关闭结果提示后，蓝图会继续执行。若请求超过 15 秒未获响应，游戏会提示无法确认提交结果，且不会自动重发。

结算过程中若其他对话接管窗口、玩家战败或场景退出，本次结算会直接中止，不再触发 `Finished` 分支，结算 Actor 也不会将玩家送回标题。迟到的网络响应会被忽略，不会覆盖新对话，但平台可能已收到该成绩。

### 配置榜单与译文

`Scripts/Source/Configs/H5MotaBoards.lua` 中的每个键都会原样作为 `ending` 提交；对应的取分函数在结算开始时执行一次，返回的整数作为 `hp` 提交。模板仅预置下例的第一项，第二项演示如何新增自定义榜单：

```lua
local boards = {
    H5MOTA_HP = function (scene)
        return scene:getPlayer().attributes.HP
    end,
    ["金币榜"] = function (scene)
        return scene:getPlayer().attributes.GOLD
    end
}
return boards
```

在 `Data/Locale/Locale.xlsx` 的 **H5MotaEndings** 工作表中为这些键填写显示译文并执行**导出**：

- 未提供译文的键按原文显示，选单按字典键排序。
- 例如默认项在中文下显示「生命榜」、英文下显示「HP」，两种语言提交的都是 `H5MOTA_HP`；若希望原样提交「生命榜」，可将键写为 `["生命榜"]`。
- 榜名及译文中的花括号均按字面显示，不做模板插值。

## Lua 运行时接口与自定义流程

所有模板均提供 `local api = require("Global.H5Mota")`，仅在启用了 h5mota 接入的 WebGL 发行包中生效。默认地图场景会在新游戏首次进入时自动上报开局，并在读档时恢复计时；切图与读档都不会重复上报开局。仅在替换了默认地图场景流程时才需要手动调用计时函数。

| 调用 | 行为 |
|---|---|
| `api.IsEnabled()` | 返回当前发行包是否已接入 h5mota。 |
| `api.BeginGame(newGame, difficulty?, elapsedMs?)` | 从 `elapsedMs` 毫秒处开始计时（缺失、为负或非有限数值均按 `0` 处理，读档时亦然）。仅 `newGame = true` 时上报新开局；`difficulty` 默认取配置中的第一项，未配置时为空字符串。 |
| `api.GetPlayTime()` | 返回本局前台游玩毫秒数；未启用时返回 `0`。 |
| `api.EndGame()` | 停止计时并刷新累计时长，同时保留本局已计时长以供提交成绩。 |
| `api.SubmitScore(fields)` | 在玩家确认后提交一条通关成绩；等待返回的 `Engine.AsyncOperation` 可得到 `"success"`（成功）、`"failed"`（失败）、`"unknown"`（结果未确认）或 `"disabled"`（未启用）。同一时间仅允许一个在途请求，且绝不自动重试。 |

### 成绩表单字段

向 `api.SubmitScore(fields)` 传入包含以下字段的表：

| 字段 | 类型 | 要求与默认值 |
|---|---|---|
| `username` | `string` | 必填。留空（`""`）表示匿名提交。 |
| `ending` | `string` | 必填。原样作为结局／榜单标识提交。 |
| `hp` | `integer` | 必填。核心成绩数值。 |
| `lv`、`atk`、`def`、`mdef`、`money`、`experience`、`steps`、`seed` | `integer` | 可选，默认均为 `0`。 |
| `route` | `string` | 可选；省略或传 `""` 时成绩不带录像验证标记。 |

启用接入后，缺失或非字符串的 `username`、`ending`、`route`（以及非整数的数值字段）会在发送前直接报错。

### 游玩时长统计与持久化

- **单局耗时**：游戏以本局整秒数提交 `totalTime`，并在存档中通过游戏变量 `H5MotaPlayMs` 保存已游玩的毫秒数。
- **跨局累计**：浏览器在 `localStorage` 的 `<APP_NAME>_totalTime` 键下累计前台游玩毫秒数。窗口失焦或页面隐藏时会暂停计时并刷新待同步时长。
- **账号同步**：累计游玩时长仅在同源托管于 `https://h5mota.com` 且玩家已登录时，定期（每 60 秒）及暂停时同步到账号。

### 自定义 Source.GameClear

蓝图节点 [`GlobalFunctions.Scene.GameClear`](<../Lua 与蓝图脚本/节点函数/Scene.md#scene>) 委托给 `Source.GameClear.Run()`：

- **空模板**和**弹幕射击**模板会直接完成。
- **魔塔模板**运行上文介绍的选榜与成绩提交流程。

开发者可替换项目中的 `Scripts/Source/GameClear.lua` 以实现自定义结算界面或取分逻辑，只需保证 `Run()` 返回以 `true` 完成的 `Engine.AsyncOperation` 即可。
