# 服务端 Lua 与协议

Node.js 负责网络连接、项目认证、存储与进程监管，项目 Lua 5.4.5 模块则实现显式快照、无返回值 RPC 与命名事件。每个项目在独立的 Wasmoon 进程中运行一个 Lua 主虚拟机（主 VM），由它维护项目的权威状态。对于负载较高的房间，主 VM 还可启动子 VM。所有服务端 VM 均不包含客户端的 Standard 扩展或原生模块。客户端代理用法请参阅[原生客户端 API](<原生客户端 API.md>)，项目入口路径配置请参阅[部署与编辑器设置](<部署与编辑器设置.md#项目-lua-入口>)。

## 服务端 Lua 模块

项目入口从 `lua/` 加载框架模块，从项目私有目录加载项目模块，并显式完成注册：

```lua
local Net = require("Framework.Net")
local Storage = require("Modules.Storage")
local Profile = require("Profile")

Net.RegisterModule("Storage", Storage)
Net.RegisterModule("Profile", Profile)
```

项目中的 `Profile.lua` 可同时定义读取与写入逻辑：

```lua
local Profile = {Rpc = {}}

function Profile.Snapshot(context, params)
    if type(params) ~= "table" or type(params.account) ~= "string" then
        error({code = "InvalidArgument", message = "An account is required."})
    end
    local field = context.Storage:ReadField(params.account, "profile", "name")
    return {name = field.value or "New player"}
end

function Profile.Rpc.SetName(context, account, name)
    if type(name) ~= "string" or #name > 80 then
        error({code = "InvalidArgument", message = "Name must be at most 80 bytes."})
    end
    context.Storage:WriteField(account, "profile", "name", name)
    context:Notify("NameChanged", account)
end

return Profile
```

- **命名与注册**：模块名、RPC 名与事件名区分大小写，由 1–128 个 ASCII 字母、数字、点号、下划线或连字符组成。重复注册会导致初始化失败。仅模块 `Rpc` 表中的函数可远程调用；若不需要某类操作，可省略 `Snapshot` 或 `Rpc`。
- **快照（`Snapshot(context, params)`）**：接收单个纯 Lua 值，且必须返回普通 table。每次客户端请求均会重新执行该函数，期间仅允许只读存储访问且不能发送事件。服务器既不缓存客户端代理，也不会自动同步数据变更。
- **RPC**（`Rpc.FunctionName(context, ...)`）按位置接收参数，保留中间及末尾的 `nil`，返回值会被丢弃。同一连接的调用按发送顺序执行。读取存储等宿主操作会挂起当前协程。在读取返回前，其他连接的请求或定时器回调可能已经修改了同一模块的状态。请仅在本次处理函数的原始协程中使用 `context`。

| Context 成员 | 含义 |
| --- | --- |
| `ProjectName`、`ModuleName` | 当前项目名称与已注册模块名称。 |
| `VMId` | 在主 VM 中为空字符串，在子 VM 中为创建时指定的 ID。 |
| `SessionId` | 当前在线连接的不透明标识。 |
| `PeerAddress` | 实际 TCP 对端地址，忽略转发请求头。 |
| `Storage` | 作用域限定在当前项目内的存储服务。 |
| `Notify(event, ...)` | 为当前调用方排入事件。 |
| `Send(sessionId, event, ...)` | 为当前 VM 可见的单个会话排入事件。ID 不能为空。 |
| `Multicast(ids, event, ...)` | 按会话 ID 数组发送事件，每个可见的接收方只收到一份。 |
| `Broadcast(event, ...)` | 主 VM 向项目中的所有会话广播，子 VM 仅向绑定到该子 VM 的会话广播。 |
| `JoinChannel(name, sessionId?)`、`LeaveChannel(name, sessionId?)` | 将指定可见会话加入或退出频道的操作排入队列。省略会话 ID 时使用当前调用方。 |
| `Publish(name, event, ...)`、`PublishMany(names, event, ...)` | 向单个频道或频道数组中所有频道的成员发送事件。同时加入多个目标频道的会话只收到一份。 |
| `AdmitWrite(account, category, field)` | 仅限在随附的 `Storage.WriteField` RPC 内应用已配置的写入间隔。 |

Context 方法均使用 `:` 调用。处理函数成功返回后，宿主按调用顺序应用频道成员变更并确定各事件的接收方。对于 RPC，宿主先发送成功确认帧，再发送相应事件。若处理函数失败，宿主会丢弃排队的事件和频道成员变更，但无法撤销对 Lua 表的修改、已完成的存储写入或先前执行的宿主操作。事件带有当前模块名，不会自动刷新客户端代理数据，也不会为离线会话保留。

每个 VM 独立管理频道。频道名长度为 1–128 个 UTF-8 字节，不能含控制字符，也不能恰好为 `.` 或 `..`。每个会话在每个 VM 中最多可加入 256 个频道。目标数组最多包含 4,096 项。会话断开或解除绑定时，宿主会清除相应的频道成员关系，并移除空频道。

普通 Lua 错误会使请求返回 `ServerFailure`。处理函数也可抛出包含字符串 `code`、字符串 `message` 与可选正整数 `retryAfterSeconds` 的 table；自定义错误码须以 ASCII 字母开头，后接至多 63 个 ASCII 字母或数字（非法错误码会映射为 `ServerFailure`），宿主错误则保留其稳定错误码。

由于共享项目密钥不用于认证单个账号 ID，参数校验与账号授权须由项目逻辑自行实施。

- 每次调用的总时限为 **10 秒**，包括排队与等待宿主操作的时间，其中同步执行时间累计不得超过 **500 毫秒**。排队、I/O 或可中断的执行过程超时时，仅本次调用以 `Timeout` 失败。内存与并发设置详见[配置运行上限](<部署与编辑器设置.md#配置运行上限>)。
- 若主 VM 崩溃、耗尽内存或停止响应，宿主会让未完成的调用直接失败且不重放，清空所有频道，销毁全部子 VM，并沿用原有连接和会话 ID 重建主 VM 的在线会话表。恢复期间的请求会失败。主 VM 启动后，宿主发送[项目重置消息](#websocket-消息)。业务数据只有已持久化的部分可以保留。若入口加载失败，项目将保持不可用，直至修复并重启服务。
- **沙箱限制**：服务端逻辑禁止使用 `io`、`os`、`debug`、`load`、`loadfile`、`dofile` 或加载原生库；所有持久化操作必须通过 `context.Storage` 完成。

### 会话、Tick 与定时器

在模块定义中，可与 `Rpc`、`Snapshot` 并列声明以下可选回调。启动和会话回调按模块注册顺序执行。

- `OnStart(context, data)` 在在线会话表初始化后执行，故障恢复后也会执行。主 VM 收到的 `data` 为 `nil`。`Net.GetSession(id)` 返回 `{SessionId, PeerAddress}` 的副本或 `nil`，`Net.ListSessions()` 返回由这些副本组成的数组。
- `OnConnect(context)` 在通过认证的会话加入主 VM 或会话绑定到子 VM 时执行。此时会话已在表中。主 VM 执行完该回调后才发送 `ready`。恢复时不会为已有连接再次调用此回调。
- `OnDisconnect(context, reason)` 在会话移出表后执行。`reason` 为字符串形式的 WebSocket 关闭码，或 `"failed"`、`"unbound"`、`"shutdown"`。进程崩溃时无法执行清理回调。
- `OnTick(context, deltaSeconds)` 按 `TickIntervalMs` 指定的间隔执行，默认为 50 毫秒。宿主用单调时钟测量实际经过的秒数，不补跑错过的周期，同一模块的两次 Tick 不会重叠。未定义该回调的模块不会触发 Tick。
- `context:After(ms, callback)` 和 `context:Every(ms, callback)` 分别创建一次性和周期性定时器。将返回的定时器 ID 传给 `context:CancelTimer(id)` 即可取消。所有间隔均须为 1 至 2147483647 之间的整数毫秒。每个 VM 最多同时运行 4096 个定时器，含 Tick。周期性定时器不会补发错过的回调。

定时器回调会收到新的上下文。除会话回调、RPC 与快照处理函数外，`SessionId` 和 `PeerAddress` 均为空字符串。如需稍后调用 `Send`，请保存会话 ID，勿保留调用方的上下文。快照处理函数不能发送事件、设置定时器或修改运行状态。

### 房间与兴趣区域

以下可选 Lua 模块在当前 VM 中维护状态。项目逻辑负责准入检查、移动规则与清理。

- `require("Framework.Room").New(channel)` 使用专用频道创建房间。`room:Join(context, id)` 和 `room:Leave(context, id)` 返回成员关系是否发生变化。房间还提供 `Has(id)`、`Members()`、`Count()`、`Broadcast(context, event, ...)` 和 `Close(context)` 方法。关闭房间会移除所有成员并禁止再次加入。
- `require("Framework.AOI").New(cellSize)` 创建网格，网格边长须为有限正数。`grid:Update(id, mapId, x, y)` 返回两个会话 ID 数组，依次列出新进入和离开该会话邻域的其他会话。地图 ID 可以是字符串或整数。`grid:Nearby(id)` 查询同一地图上当前格及周围八格中的其他会话，不包含自身。可将结果传给 `context:Multicast`。`grid:Remove(id)` 返回移除前的邻近会话列表。

断线时请调用 `Leave` 和 `Remove`。宿主清理频道时不会修改项目中的 Lua 表。

### 子 VM

对于计算量大的房间，主 VM 可以创建独立进程，将同一 WebSocket 连接上指定模块的请求交给子 VM 处理。例如，在主 VM 的 RPC 中完成房间准入检查后，为该房间创建一次子 VM，再绑定调用方。

```lua
context:CreateVM("arena7", "Arena.lua", {"Battle"}, {round = 1})
context:BindSession("arena7")
```

子 VM 的入口路径遵循[项目 Lua 入口](<部署与编辑器设置.md#项目-lua-入口>)的规则。入口脚本必须注册列表中指定的全部模块（1–128 项），可选的初始数据通过 `OnStart` 传入。VM ID 遵循下文的账号名限制。`BindSession(id, sessionId?)` 和 `UnbindSession(id, sessionId?)` 默认使用调用方的会话。每个会话只能绑定一个子 VM。该会话对指定模块的 RPC 和快照请求直接交给子 VM，其他模块仍由主 VM 处理。子 VM 只能向绑定到自身的会话发送事件。

`context:Post(id, module, data)` 将控制消息排入队列。主 VM 通过 ID 指定目标子 VM，子 VM 用 `""` 指定主 VM。接收模块通过 `OnMessage(context, sourceId, data)` 处理消息。成功入队仅表明消息已被接收，处理结果需要单独确认。结算时，请先将结果发送给主 VM，由主 VM 提交并明确确认后，再调用 `context:DestroyVM(id)`。只有主 VM 可以创建、绑定、解绑和销毁子 VM，或写入持久化数据。

若子 VM 发生故障，宿主会解除它的所有会话绑定，清空它的频道，让它的调用失败，并向原先绑定的会话发送子 VM 重置消息。主 VM 会收到 `OnVMLost(context, id)` 回调。其他房间继续运行。

## 存储服务

项目、账号与分类在文件系统中的名称均采用小写十六进制 UTF-8 编码，既保留大小写区分，又避免系统保留文件名与路径穿越风险。账号 ID 由游戏逻辑提供；服务器不生成 UUID、不预留 ID，也不负责账号认证。

账号、分类与字段名均接受 1–64 个不含控制字符的 UTF-8 字节，且不能恰好为 `.` 或 `..`；与项目名不同，这三者允许包含斜杠。

每个分类对应一个纯数据 `.ldata` 文件，外层封装为 `{version:1,data:WireValue}`，根节点为以字段名为键的 table，并采用下文所述的[带标签编码](<#lua-数据与传输编码>)。该文件从不作为 Lua 代码执行。已有的 `.json` 分类文件不会被读取或转换，不提供兼容读取或自动迁移。

| `context.Storage` 方法 | 结果 |
| --- | --- |
| `AccountExists(account)` | 布尔值：账号目录是否存在（空目录同样返回 `true`）。 |
| `ListAccounts(sampleCount, categoryFilter)` | 符合条件的账号名数组。 |
| `ReadField(account, category, field)` | `{found = boolean, value = value}`；字段缺失时返回 `found = false`、`value = nil`。 |
| `ListFields(account, category, beforeKey, limit)` | `{entries = {{key = key, value = value}, ...}, nextCursor = cursor}`。 |
| `WriteField(account, category, field, value)` | `nil`；覆盖字段值，当 `value` 为 `nil` 时删除该字段。 |
| `WriteBatch(changes)` | 成功时返回 `nil`。传入下标连续的字段变更数组，在当前项目内一次提交所有变更。 |

- **调用方式与缺失数据**：`context.Storage` 方法均使用 `:` 调用。读取操作不会创建账号；账号或分类缺失时返回空列表或字段缺失结果，而文件系统检查失败或数据损坏会抛出 `StorageFailure`。
- **账号列表（`ListAccounts`）**：`sampleCount` 接受非负有符号 64 位整数（`nil` 或 `0` 按 UTF-8 字节升序返回全部匹配账号；正数则按随机顺序抽样不重复账号，上限为匹配总数）。`categoryFilter` 仅检查普通 `.ldata` 文件是否存在，不校验其内容。该接口无分页游标；若完整响应超过消息上限，应减小 `sampleCount`。
- **字段排序与游标（`ListFields`）**：字段按 UTF-8 字节降序排列，与区域设置及数值大小无关。`beforeKey = nil` 表示从首页开始；传入指定键时作为排他上界，不要求该键实际存在。`limit` 默认为 `50`（有效范围 `1–100`）。存在更多匹配字段时，`nextCursor` 为本页最后一个键，否则为 `nil`（空范围返回空 `entries` 与 `nextCursor = nil`）。
- **实时分页（`ListFields`）**：分页直接读取实时文件，不提供跨请求快照。如需获取大于当前游标的新插入键，应从首页重新刷新；若希望字节序与时间一致，请使用固定宽度时间戳。
- **写入与原子性（`WriteField`）**：写入会按需创建账号与分类；写入 `nil` 会删除目标字段，同时保留分类文件与账号目录。同一文件的更新串行执行，并通过临时文件原子提交；不同文件可独立更新。
- 单个完整分类文件上限为 **1 MiB**，包含编码开销与末尾换行。服务器不会自动备份。后续 Lua 语句出错不会回滚已完成的写入。写入提交后仍可能出现请求超时或响应丢失。

### 保护共享数据更新

如果需要先读取数据、根据读取结果作出判断再写入，请将这些操作放在 `context:WithLocks(keys, callback)` 的回调中。所有修改这份数据的处理函数都必须使用相同的锁键。传入 1–64 个键，命名规则与频道相同。锁在当前 VM 内按固定顺序获取，等待宿主操作期间仍然有效。回调返回、失败或调用被取消时，须等尚未完成的操作结束后才释放锁。不允许嵌套加锁。回调的返回值会原样传给调用方。

```lua
context:WithLocks({"player.A", "player.B"}, function()
    local a = context.Storage:ReadField("A", "wallet", "gold").value or 0
    local b = context.Storage:ReadField("B", "wallet", "gold").value or 0
    if a < 10 then
        error({code = "InsufficientGold", message = "Ten gold required."})
    end
    context.Storage:WriteBatch({
        {account = "A", category = "wallet", field = "gold", value = a - 10},
        {account = "B", category = "wallet", field = "gold", value = b + 10}
    })
end)
```

每批可包含 1–256 个互不重复的 `account`、`category`、`field` 组合，最多涉及 64 个分类文件，参数编码后不得超过 2 MiB。省略 `value` 或传入 `nil` 即可删除字段。宿主先校验并暂存各个完整文件，再写入提交标记。每次存储读取或管理查询看到的都是提交前或提交后的完整状态。多次独立读取之间可能发生新的提交。服务若中途停止，下次启动时会丢弃未提交的暂存文件，并在开始接收请求前完成已提交的文件替换。若已提交的文件替换失败，该项目的存储会拒绝访问，直至恢复成功。

### 随附的存储模块

随附的 `Modules.Storage` 模块提供以下快照查询：

| `params.query` | 参数 | 快照 |
| --- | --- | --- |
| `"account_exists"` | `account` | `{exists = boolean}` |
| `"accounts"` | 可选 `sampleCount`、`categoryFilter` | `{accounts = {...}}` |
| `"field"` | `account`、`category`、`field` | `{found = boolean, value = value}` |
| `"fields"` | `account`、`category`；可选 `beforeKey`、`limit` | `{entries = {...}, nextCursor = cursor}` |

其 `WriteField(account, category, field, value)` RPC 会应用配置的写入间隔、写入字段，并向调用方发送 `FieldWritten(account, category, field)` 事件。自定义模块可直接调用 `context.Storage` 并自行实现业务规则。

### 写入限频

配置的 `ipWriteIntervalSeconds`（默认 **180 秒**，详见[配置写入间隔](<部署与编辑器设置.md#配置写入间隔>)）仅作用于随附的 `Storage.WriteField` RPC，并在同一 TCP 客户端 IP 访问同一项目下的所有账号与分类时共享额度。IPv4 映射的 IPv6 地址会归一化为 IPv4，且忽略 `X-Forwarded-For`，因此位于同一 NAT 或反向代理后的客户端共享同一额度，不同项目则各自独立计算。

准入检查在存储执行前即启动计时，因此后续存储失败仍会消耗本次额度；限频拒绝不会延长原截止时间。`RateLimited` 错误包含向上取整为整秒的正整数 `retryAfterSeconds`。截止时间采用单调时钟，在服务重启后重置。读取、健康检测、管理接口与自定义 RPC 均不消耗该额度，且自定义 RPC 无法调用 `AdmitWrite` 来复用内置限频间隔。

## Lua 数据与传输编码

参数、快照、事件与存储值接受 `nil`、布尔值、有限数字、字节字符串与普通无环 table。整数保留完整的有符号 64 位范围；table 支持混合或稀疏的布尔、数字与字符串键；`nil` 可作为合法位置参数（在 table 中表示字段缺失）；空 table 按空 table 编码。

函数、线程、userdata、元表、循环引用及 table 类型的键均会被拒绝。无环 table 中的重复引用会编码为独立副本，不保留对象同一性。上述规则同样排除了 Ludork 类实例与原生容器。

传输帧采用 UTF-8 JSON，每个 Lua 值均编码为单个带标签的数组：

```text
["nil"]
["bool", true]
["int", "9223372036854775807"]
["float", "1.2345678901234567"]
["string", "Ynl0ZXM="]
["table", [[WireKey, WireValue], ...]]
```

整数采用精确十进制文本，浮点数采用可往返还原的有限双精度十进制文本，字符串则以规范 Base64 编码任意字节序列。`WireKey` 仅接受布尔、整数、浮点数与字符串形式；不允许等价键重复（例如整数 `1` 与浮点数 `1.0`），值为 `nil` 的 table 条目会被省略。

单条消息上限为 **2 MiB**，最大 **64 层嵌套**、至多 **65,536 个值节点**。RPC 与事件参数数组保留每个 `nil` 的位置。各项上限均按编码后的完整帧计算，包含 Base64 与结构开销。

## WebSocket 消息

客户端连接至 `ws://主机:6666/<URL编码后的项目名>/api/v1/net`；若使用[已绑定项目域名](<部署与编辑器设置.md#绑定项目域名>)，可直接连接 `ws://主机:6666/api/v1/net`。浏览器 HTTPS 端点经由 TLS 代理使用 WSS。凭据从不出现在 URL 中，且不使用二进制帧与消息压缩。

连接建立后首条消息必须发送 `{"type":"auth","key":"<项目密钥>"}`，服务器在接收任何应用帧之前返回 `{"type":"ready","version":1}`。认证超时为 10 秒：认证失败时服务器以状态码 `4401` 关闭连接，客户端在该会话内停止自动重连。

仅编辑器启动的[本地服务器](<部署与编辑器设置.md#配置开发环境客户端>)要求发送 `{"type":"auth","key":""}`（认证帧与空字符串 `key` 字段仍不可省略）；正式部署的服务会拒绝空密钥。

```text
snapshot: {type:"snapshot", id:"1", module:"Profile", params:WireValue}
RPC:      {type:"rpc", id:"2", module:"Profile", name:"SetName", args:[WireValue,...]}
success:  {type:"result", id:"1", ok:true, data:WireValue}
RPC ack:  {type:"result", id:"2", ok:true}
failure:  {type:"result", id:"2", ok:false, code:"InvalidArgument", message:"..."}
event:    {type:"event", module:"Profile", event:"NameChanged", args:[WireValue,...]}
```

请求 ID 由 1–128 个 ASCII 字母、数字、点号、下划线或连字符组成，在同一连接的未完成请求中必须唯一（重复的未完成 ID 会导致连接关闭）。限频失败响应可能包含 `retryAfterSeconds`。RPC 确认帧仅表明执行成功，不含业务返回值；服务端事件在成功确认帧之后发出。

- 每条连接最多有 256 个未完成请求，请求数据合计不得超过 8 MiB。每条连接的发送缓冲区上限为 8 MiB。服务器会关闭接收过慢的连接，并通过 ping/pong 检测失效连接。项目与单次处理函数调用的上限见[配置运行上限](<部署与编辑器设置.md#配置运行上限>)。
- 每次组播或频道发布均按一个事件计数。一个事件发给多个接收方时，每个接收方各计一次投递。每个 VM 队列中的所有事件合计最多投递 65,536 次，投递数据总量不得超过 64 MiB。单次提交在去重前最多可检查 262,144 个候选接收方。超过任一投递上限时，本次调用以 `RateLimited` 失败。

`reset` 是独立的控制帧。项目重置时模块列表为空。子 VM 重置时，`"scope":"child"` 表明影响范围，模块列表包含由该子 VM 处理的模块。恢复受影响的请求前，客户端须在 `reset_ack` 中原样返回收到的令牌。若服务器在 10 秒内未收到匹配的确认帧，会关闭该连接。[原生客户端会自动确认重置](<原生客户端 API.md#处理服务端重置>)。

```text
服务端 → 客户端  {"type":"reset","scope":"project","token":"<uuid>","modules":[]}
客户端 → 服务端  {"type":"reset_ack","token":"<uuid>"}
```

## HTTP 健康检测与只读管理

HTTP API 基地址为 `http://主机:6666/<项目名>/api/v1`（已绑定项目域名时为 `http://主机:6666/api/v1`）。`GET /health` 无需密钥，返回 `{"service":"LudorkServer","project":"MyGame"}`：若 URL 包含项目名，响应项目必须与之完全匹配；若 URL 不含项目路径，则接受任意非空项目名。

数据查询与写入均通过 WebSocket 模块 API 完成，不提供账号或字段的 REST 接口或写入令牌接口。

在正式部署的服务中，`GET /health` 通过 `Access-Control-Allow-Origin: *` 允许无凭据的浏览器跨域请求；本地模式不启用 CORS，且将浏览器请求限制在本地服务范围内。该跨域许可仅限公开健康检测路由。

管理路由位于 `/admin` 下。3333 端口的生产 Node.js 服务托管构建后的管理网页，并将同源 API 请求代理至 6666 端口；后端负责执行认证，且不为管理接口启用 CORS。

本地运行时，请携带 `X-Ludork-Admin: 1` 请求头并提交 `{"key":"","password":""}`，随后保留会话 Cookie；正式部署的服务要求两项凭据均非空。

| `/admin` 下的方法与路径 | 要求 | 成功响应 |
| --- | --- | --- |
| `POST /login` | JSON `{"key":"...","password":"..."}` 与 `X-Ludork-Admin: 1` | `{"project":"MyGame"}`，并设置会话 Cookie。 |
| `GET /session` | 会话 Cookie | `{"project":"MyGame"}` |
| `POST /logout` | 会话 Cookie 与 `X-Ludork-Admin: 1` | `{}`，清除会话 Cookie。 |
| `GET /status` | 会话 Cookie | 项目运行态概览（`project`、`localMode`、`uptimeSeconds`、`lua`、`network`、`policy` 与 `storage` 摘要）。 |
| `GET /accounts` | 会话 Cookie；可选 `?category=<分类名>` | `{"accounts":["player-1"]}`（传入 `category` 时仅返回包含 `<分类名>.ldata` 的账号）。 |
| `GET /accounts/:account/categories` | 会话 Cookie | `{"categories":["profile"]}` |
| `GET /accounts/:account/categories/:category` | 会话 Cookie | 分类 table 与文件元数据的 `{value:WireValue, sizeBytes:number, updatedAt:string}`。 |
| `GET /search` | 会话 Cookie；可选 `q`、`account`、`category`、`field`、`type` 与 `limit`（`1–200`，默认 `50`） | 有界跨账号查询结果（`matches`、`scannedAccounts`、`scannedFiles`、`skippedFiles`、`truncated`）；单次扫描上限为 500 个文件与 1.5 秒。 |

每个路径参数须单独编码为一个 URL 路径段。会话与项目绑定，有效期为 8 小时，在退出登录或后端重启后立即失效；Cookie 设置为 `HttpOnly` 与 `SameSite=Strict`，作用域限定于该项目的管理 API。

所有管理响应均设置 `Cache-Control: no-store`，前端不在浏览器存储中保存任何凭据（仅保存主题等非敏感界面偏好）。管理接口不提供写入或删除操作；数据查看器会完整渲染精确整数、带类型的键以及转义字节字符串。

非 2xx HTTP 响应均包含 `code`、`message` 及可选 `retryAfterSeconds`。常见状态码包括 `400`（`InvalidArgument`）、`401`/`403`（`AuthenticationFailed`）、`404`（资源缺失时的 `InvalidArgument`）、`429`（`RateLimited`，同时设置 `Retry-After` 响应头）与 `500`（`StorageFailure` 或 `ServerFailure`）。WebSocket 调用失败通过结果帧返回，不使用 HTTP 状态码。

HTTP 与 WebSocket 流量均为明文传输，且共享密钥可访问项目注册的全部模块。公开部署服务前，请先审阅[部署信任边界](<部署与编辑器设置.md#管理与运行边界>)。
