# GlobalFunctions.Dialogue

魔塔模板中的 `GlobalFunctions.Dialogue` 节点用于在当前地图上显示消息、播放对话语音和提供选项。

**元数据来源**：`Scripts/GlobalFunctions/Dialogue_meta.lua`

## Dialogue

### 函数与事件

| 函数 | 参数 | 返回值 | 说明 |
|---|---|---|---|
| `ShowMessageByTag` | `name: string`, `message: string`, `refActorTag: string = ""` | `Engine.AsyncOperation` | 潜伏节点（Latent）。分支：`FinishedDialogue`（`true`）。相对于与 `refActorTag` 匹配的 Actor 定位并显示对话消息。 |
| `ShowMessage` | `name: string`, `message: string`, `actor: Engine.Actor` | `Engine.AsyncOperation` | 潜伏节点（Latent）。分支：`FinishedDialogue`（`true`）。相对于 `actor` 定位并显示对话消息。 |
| `ShowVoiceMessageByTag` | `name: string`, `message: string`, `voiceFileName: string`, `refActorTag: string = ""` | `Engine.AsyncOperation` | 潜伏节点（Latent）。分支：`FinishedDialogue`（`true`）。路径约束（`voiceFileName`）：`/Game/Assets/Voices`。 |
| `ShowVoiceMessage` | `name: string`, `message: string`, `voiceFileName: string`, `refActor: Engine.Actor`, `minDistance: float = 64` | `Engine.AsyncOperation` | 潜伏节点（Latent）。分支：`FinishedDialogue`（`true`）。路径约束（`voiceFileName`）：`/Game/Assets/Voices`。 |
| `ShowSelection` | `name: string = ""`, `options: string[] = {}`, `refActorTag: string = ""`, `allowCancel: bool = true` | `Engine.AsyncOperation` | 潜伏节点（Latent）。分支：`Selected0`（`0`）、`Selected1`（`1`）、`Selected2`（`2`）、`Selected3`（`3`）、`Cancelled`（`-1`）。 |
| `ShowRefSelection` | `name: string = ""`, `options: string[] = {}`, `refActor: Engine.Actor`, `allowCancel: bool = true` | `Engine.AsyncOperation` | 潜伏节点（Latent）。分支：`Selected0`（`0`）、`Selected1`（`1`）、`Selected2`（`2`）、`Selected3`（`3`）、`Cancelled`（`-1`）。 |

### Lua 等待与结果

Lua 中可用 `asyncio.await` 等待这些节点。消息在关闭动画结束后以 `true` 完成。选项返回从零开始的索引，玩家取消时返回 `-1`，触发蓝图的 `Cancelled` 分支。新消息或新选项会取消先前的对话操作。对话完成或取消时停止对应的语音。 详见[Lua 异步任务](<../../../快速入门/Ludork Lua 进阶.md>)及[SceneMap](<../源码类/SceneMap.md#脚本操作与生命周期>)。
