# 原生客户端 API

请先按[部署与编辑器设置](<部署与编辑器设置.md>)配置本地运行或发行客户端的服务器 URL 与项目密钥。游戏通过 `Global.Net` 读取快照、调用异步 RPC、发送单向消息并接收命名事件。C++ 层负责 WebSocket 连接、二进制编解码和逻辑线程交付。项目密钥用于连接准入。游戏须通过项目自定义模块完成玩家认证，才能调用受保护的接口。`GlobalCore.Server.CheckConnectionAsync` 提供独立的 HTTP 或 HTTPS 健康探测。

## 禁用服务器集成

在显示联网功能前，可通过 `require("Global.Net")` 加载模块并调用 `Net.IsEnabled()` 进行检查：当前构建启用了服务器集成时返回 `true`，否则返回 `false`。底层的 `GlobalCore.NetTransport.IsEnabled()` 执行相同的本地检查。两者均不会建立连接、输出诊断日志或探测服务器是否可达。

构建时若未启用服务器集成，下表中的网络操作均只输出一条诊断日志并立即返回，不会建立连接、发送或排队请求、创建异步操作、注册监听或轮询、复制请求参数、修改 proxy 状态、触发回调或发布错误事件。各 API 仍可调用，返回值如下：

| 调用 | 禁用时的返回值 |
| --- | --- |
| `module.CallAsync`、`Net.GetProxy`、`proxy:Sync`、`Server.CheckConnectionAsync`、原生 `NetTransport.GetSnapshotAsync`、`NetTransport.CallAsync` | `nil` |
| `module.Subscribe`、`module.SubscribeError`、`Net.SubscribeReady`、`Net.SubscribeReset` | `0`（不创建监听） |
| `module.Unsubscribe`、`Net.UnsubscribeReady`、`Net.UnsubscribeReset` | `false` |
| `module.Send` | 无返回值 |

在等待操作完成或调用其方法前，务必检查返回值不为 `nil`。禁用状态下的调用既不会产生 `Disabled` 失败结果，也不会产生 `Disconnected` 健康检测结果。`Net.DefineModule`、使用本地数据构造 proxy、`proxy:GetValue`、`proxy:SetValue`、`proxy:ReplaceSnapshot` 以及原生 `NetTransport.CloneValue` 仍作为本地操作正常运行。下文的请求、回调与连接行为均以启用服务器集成为前提。

## 定义网络模块与 proxy

**proxy**（代理对象）是保存单份服务端快照的本地 Lua 对象，其 getter 仅读取该快照，不触发任何网络 I/O。在独立模块中定义 `Global.NetProxy` 子类，再以与服务端一致的网络模块名注册（服务端定义见[服务端 Lua 模块](<HTTP 协议.md#服务端-lua-模块>)）。

```lua
-- Scripts/Source/Net/ProfileProxy.lua
local NetProxy = require("Global.NetProxy")

local ProfileProxy = {}

function ProfileProxy:GetName()
    return self:GetValue("name")
end

return class(ProfileProxy, NetProxy)
```

```lua
-- Scripts/Source/Net/Profile.lua
local Net = require("Global.Net")
local ProfileProxy = require("Source.Net.ProfileProxy")

return Net.DefineModule("Profile", ProfileProxy)
```

`Net.DefineModule(name, proxyClass?)` 返回用于 RPC、消息和订阅的模块句柄。仅需调用 RPC 的模块可以省略代理类，使用默认的 `Global.NetProxy`。显式传入的类须继承自该类型。重复注册同名模块会失败。注册时不会连接，请在请求 proxy 前先 `require` 模块定义。

若子类覆写 `init(moduleName, params, snapshot)`，必须使用相同参数调用基类初始化函数；否则自动执行继承的初始化函数。类构造与镜像声明规范请参阅 [Ludork 类](<../快速入门/Ludork Lua 进阶.md#ludork-类>)。

模块名、RPC 名与事件名均区分大小写，其字符集与长度限制见[服务端 Lua 模块](<HTTP 协议.md#服务端-lua-模块>)。RPC 函数名对应服务端模块的 `Rpc` 表，与 proxy 的 getter 名称无关。

公开的 Net、proxy、getter 与 RPC 函数统一使用 PascalCase（如 `GetProxy`、`Sync`、`GetName`、`SetName`），类构造函数则沿用 `init`。

## 获取与刷新快照

```lua
local Net = require("Global.Net")
local Profile = require("Source.Net.Profile")
local Logging = require("Global.Utils.Logging")

local operation = Net.GetProxy("Profile", nil, function(result)
    if not result.ok then
        Logging.warning("Profile failed: %s", result.message)
        return
    end
    local proxy = assert(result.proxy)
    Logging.info("Name: %s", tostring(proxy:GetValue("name")))
    proxy:Sync(function(refreshed)
        if refreshed.ok then
            assert(refreshed.proxy == proxy)
            Logging.info("Refreshed name: %s", tostring(proxy:GetValue("name")))
        end
    end)
end)
```

- **`Net.GetProxy(moduleName, params, callback)`**：每次调用均发送新的快照请求，并在成功后构造新的 proxy 实例，即便模块名与参数与之前完全一致。请求发起时会复制参数，因此后续修改调用方的 table 不影响查询；不同 proxy 及其快照彼此独立。
- **`proxy:Sync(callback)`**：使用创建时捕获的参数重新请求同一模块并刷新**现有对象**，仅在响应成功后整体替换快照；同步进行中、失败或取消时，旧快照仍可正常读取。同一 proxy 上的多次 `Sync` 按调用顺序串行执行（每次调用对应独立请求，不会合并）。如需更改查询参数，请重新调用 `GetProxy`。
- **`proxy:GetValue(key)`**：读取单个快照字段；table 值（含嵌套 table）会作为独立副本返回，修改返回值不会影响快照或服务端数据。`GetName` 等业务 getter 应通过 `GetValue` 读取，避免直接访问私有字段。RPC 与服务端事件均不会自动刷新 proxy。

启用服务器集成时，上述两个获取方法都必须传入回调并返回 `Engine.AsyncOperation`。回调接收普通 Lua 结果表：

| 字段 | 含义 |
| --- | --- |
| `ok` | 是否成功获取并应用快照。 |
| `code` | 字符串错误码；成功时为 `"None"`。 |
| `message` | 诊断文本；成功时为空字符串。 |
| `proxy` | `GetProxy` 新建的对象，或 `Sync` 成功时刷新的原对象；失败时为 `nil`。 |
| `retryAfterSeconds` | 请求触发限频时的可选整秒等待时长。 |

异步操作会先保存该结果表再调用回调，因此 `operation:getResult()` 返回与回调参数**相同的 table 对象**。失败时操作正常完成且 `ok == false`。显式取消会阻止构造或替换 proxy 并跳过回调，但无法撤销服务端已受理的操作。关闭游戏会话时会自动取消未完成请求并清理监听器。

所有请求自提交起具有 **10 秒总期限**（包含连接与排队时间）；即便响应到达时逻辑线程处于暂停状态，超过期限后才处理的响应仍会被拒绝。`Global.Net` 包装层会初始化 Latent 操作更新，但仍需运行中的游戏主循环持续推进——裸脚本不会自动触发回调（详见[异步操作更新](<../Lua 与蓝图脚本/Lua 运行时与模块.md#异步操作更新>)）。

## 调用 RPC 与接收事件

```lua
local Profile = require("Source.Net.Profile")
local Logging = require("Global.Utils.Logging")

local errorToken = Profile.SubscribeError(function(failure)
    Logging.warning("Profile transport failed (%s)", failure.code)
end)

local eventToken = Profile.Subscribe("NameChanged", function(revision, name)
    Logging.info("Profile %d: %s", revision, name)
end)

Profile.Send("Typing", false)
local operation = Profile.CallAsync("SetName", function(result)
    if result.ok then
        local values = assert(result.values)
        Logging.info("Saved %s at revision %d", values[1], values[2])
    else
        Logging.warning("SetName failed (%s)", result.code)
    end
end, "Ada")
```

用 `module.CallAsync(name, callback, ...)` 调用服务端 `Rpc` 表中的函数。它返回一个 `Engine.AsyncOperation`，只需操作对象时可将回调传为 `nil`。操作完成后，`operation:getResult()` 返回与回调收到的同一张表，包含 `ok`、`code`、`message`、`requestId`、可选的 `retryAfterSeconds` 和仅成功时提供的 `values`。使用 `table.unpack(values, 1, values.n)` 还原所有返回值，包括末尾的 `nil`。无返回值时 `values.n == 0`。RPC 与快照的超时及取消规则一致。

`module.Send(name, ...)` 仅调用服务端 `Send` 表中的函数。它不返回值，不创建异步操作，也不接收确认或错误帧。需要知道结果时请使用 RPC。两种方法均保留所有位置参数，包括中间和末尾的 `nil`，并将传入的 table 作为单个参数。

`module.Subscribe(eventName, handler)` 与 `module.SubscribeError(handler)` 返回整数监听令牌，`module.Unsubscribe(token)` 返回是否成功从该模块移除了对应监听。若需接收某次 RPC 触发的事件，请先订阅再发起调用。监听器持续生效直至显式取消订阅或游戏会话结束，并在连接恢复后保持有效；界面或对象销毁不再需要时请及时取消订阅：

```lua
Profile.Unsubscribe(eventToken)
Profile.Unsubscribe(errorToken)
```

事件在逻辑线程上按位置参数交付，离线期间不会积压历史事件。

事件、错误、连接就绪和重置订阅均使用 `EventBus`。某个监听器抛出错误时，引擎会记录并继续调用其余监听器。完成回调的错误会在操作保存结果后向宿主传播。

错误订阅接收连接错误及单向消息的本地提交错误。错误表包含 `code`、`message`、`module`，并视情况提供 `functionName`、`requestId` 与 `retryAfterSeconds`。快照和 RPC 失败通过各自的操作结果交付。非法参数或不支持的值会在调用边界直接抛出编程错误。

同一游戏会话的所有模块共用一条连接，首次获取快照、调用 RPC、发送消息或订阅时建立。`Net.SubscribeReady(handler)` 返回整数监听令牌。每次握手成功后，包括断线重连成功后，都会调用无参数的 `handler`。建议在发起连接前注册监听，在回调中进行玩家认证，登录成功后再提交受保护的请求。`Net.UnsubscribeReady(token)` 移除监听并返回是否成功。

断线会清除玩家绑定，未完成的操作失败且不会重放。客户端会在随机延迟后重连，首次等待上限为 1 秒，每次失败后上限翻倍，最多 30 秒。稳定连接 30 秒后恢复初始上限。若项目密钥被拒绝，当前会话停止重连，请修正编译配置并重启游戏。

客户端的待处理请求队列和接收通知队列各有 256 条、8 MiB 的上限。请求队列已满时，新调用会以 `QueueFull` 失败。接收通知队列溢出时，客户端会报告 `QueueFull`，关闭连接并自动重连。

> **发生超时、断线或重置时，RPC 可能已经提交了存储写入。** 请先拉取最新快照，再由业务逻辑决定是否重试。系统不会自动回滚，也不保证重试后业务操作只执行一次。

### 在 Lua 中应用增量变化

`proxy:SetValue(key, value)` 将字段复制到本地快照，传入 `nil` 表示删除。`proxy:ReplaceSnapshot(snapshot)` 校验并复制完整快照。两种操作均不会发送请求或修改其他 proxy。

下例由游戏定义 `revision`，资料只有两个字段。连续事件直接更新本地 proxy。发现修订号跳跃时只发起一次 `Sync`，后续缺口共用这次请求。由于 `Sync` 会在完成回调前替换快照，示例保存了最后应用的状态，用于收到较旧的回复时恢复。

```lua
local Profile = require("Source.Net.Profile")

local function watchProfile(proxy)
    local applied = {revision = proxy:GetValue("revision"), name = proxy:GetValue("name")}
    local syncing = false
    local wanted = applied.revision

    local function refresh()
        if syncing then return end
        syncing = true
        local requested = wanted
        proxy:Sync(function(result)
            syncing = false
            if not result.ok then return end
            local revision = proxy:GetValue("revision")
            if revision < applied.revision then
                proxy:ReplaceSnapshot(applied)
            else
                applied = {revision = revision, name = proxy:GetValue("name")}
            end
            if wanted > requested and wanted > applied.revision then
                refresh()
            end
        end)
    end

    return Profile.Subscribe("NameChanged", function(revision, name)
        if revision <= applied.revision then return end
        wanted = math.max(wanted, revision)
        if revision == applied.revision + 1 then
            applied = {revision = revision, name = name}
            proxy:SetValue("name", name)
            proxy:SetValue("revision", revision)
        else
            refresh()
        end
    end)
end
```

首次获取快照后调用 `watchProfile(proxy)`，退出界面时取消订阅返回的令牌。若刷新失败或快照仍未达到所需修订号，由游戏决定何时重试。框架不维护修订历史。

### 处理服务端重置

VM 出现故障时，宿主保留连接和已绑定的账号。即使没有监听器，原生客户端也会自动确认[重置消息](<HTTP 协议.md#websocket-消息>)。同一连接不会再次触发就绪回调。若整个 Node.js 服务退出，客户端按常规断线流程重连。

`Net.SubscribeReset(handler)` 返回整数监听令牌。处理函数在逻辑线程上执行，接收一个包含 `scope` 和 `modules` 两个字段的表。

- 当 `scope == "project"` 时，主 VM 已重启，所有模块均受影响，`modules` 为空数组。
- 当 `scope == "child"` 时，`modules` 列出发生故障的子 VM 为当前会话处理的模块名。其他模块的请求继续执行。

在调用重置监听器前，客户端会以 `ServerFailure` 结束受影响模块的排队和在途请求。已有订阅继续生效，现有 proxy 保留上次快照。客户端不会自动重放调用。游戏逻辑可以在处理函数中重新加入频道、获取最新快照并恢复相应界面。`Net.UnsubscribeReset(token)` 返回是否成功移除了对应的重置监听器。

## Lua 值与错误

参数与快照数据支持普通 Lua `nil`、布尔值、有限数字、字节字符串与无环 table，完整保留混合或稀疏的布尔/数字/字符串键及有符号 64 位整数；函数、线程、userdata、类实例/原生对象、元表、循环引用及 table 键均会被拒绝。完整数值与大小规则请参阅 [Lua 数据与传输编码](<HTTP 协议.md#lua-数据与传输编码>)（此类网络值不采用 `RuntimeData` 的 JSON 转换契约）。

网络结果采用**字符串错误码**，包括 `InvalidArgument`、`AuthenticationFailed`、`Timeout`、`ConnectionFailed`、`InvalidResponse`、`QueueFull`、`StorageFailure`、`ServerFailure`、`RateLimited` 以及服务端定义的合法自定义错误码。业务分支应依据 `code` 判断，使用 `message` 输出诊断信息；若存在 `retryAfterSeconds`，重试前应至少等待对应的整秒数。

## 网络质量

启用服务器集成时，独立的 `GlobalCore.Server.CheckConnectionAsync(callback)` 会执行 3 秒期限的 HTTP 健康探针。自定义入口脚本必须先初始化 `GlobalFunctions.NodeGraph.initLatent()` 并推进异步操作更新。回调接收 `GlobalCore.ServerConnectionResult`；由于生成的原生对象声明允许为空，请使用 `assert(result)` 收窄类型：

```lua
local GlobalCore = require("GlobalCore")
local Logging = require("Global.Utils.Logging")

GlobalCore.Server.CheckConnectionAsync(function(result)
    assert(result)
    if result.state == GlobalCore.ServerNetworkState.Normal then
        Logging.info("Normal: %s ms", tostring(result.roundTripMs))
    elseif result.state == GlobalCore.ServerNetworkState.Weak then
        Logging.info("Weak: %s ms", tostring(result.roundTripMs))
    else
        Logging.warning("Disconnected: %s", result.message)
    end
end)
```

`Normal` 表示在 300 ms 内收到已配置服务的有效健康响应；`Weak` 表示耗时超过 300 ms 但在 3 秒内收到响应；`Disconnected` 表示未收到有效响应或请求失败。结果对象还包含 `ok`、`code`（`GlobalCore.ServerErrorCode`）、`message` 以及收到有效响应时的 `roundTripMs`。该函数返回 `Engine.AsyncOperation`，遵循标准的回调/结果同一性与取消语义。

健康接口不校验项目密钥，因此健康检测通过既不证明 RPC 认证有效，也不代表外部互联网畅通。在原生客户端中，系统 DNS 解析在请求取消后仍可能保持阻塞并延迟会话关闭；取消操作无法保证 DNS 解析或关闭过程具备硬性截止时间。
