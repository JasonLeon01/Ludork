# 服务端 Lua 与协议

Node.js 负责网络连接、项目认证、存储与进程监管，项目 Lua 5.4.5 模块则实现显式快照、带返回值的 RPC、单向消息与命名事件。每个项目在独立的 Wasmoon 进程中运行一个 Lua 主虚拟机（主 VM），由它维护项目的权威状态。对于负载较高的房间，主 VM 还可启动子 VM。所有服务端 VM 均不包含客户端的 Standard 扩展或原生模块。客户端代理用法请参阅[原生客户端 API](<原生客户端 API.md>)，项目入口路径配置请参阅[部署与编辑器设置](<部署与编辑器设置.md#项目-lua-入口>)。

## 服务端 Lua 模块

**空模板**的 `Main.lua` 仅加载 `Framework.Net`，不注册任何远程模块。要向客户端开放某项功能，可在入口脚本所在目录创建项目模块，并在入口脚本中注册。以下示例假设项目已按[玩家身份](#玩家身份)一节的说明提供 `Login` 模块。

```lua
local Net = require("Framework.Net")
local Login = require("Login")
local Profile = require("Profile")

Net.RegisterModule("Login", Login)
Net.RegisterModule("Profile", Profile)
```

下面的 `Profile.lua` 使用调用方绑定的账号，将玩家名称与修订号保存在同一个字段中。客户端可用快照与 RPC 返回值更新[本地代理](<原生客户端 API.md>)。同一账号下其他已登录的连接可利用事件更新各自的代理。

```lua
local Profile = {Rpc = {}, Send = {}}

function Profile.Snapshot(context)
    local field = context.Storage:ReadField(context.AccountId, "profile", "details")
    return field.value or {name = "New player", revision = 0}
end

function Profile.Rpc.SetName(context, name)
    if type(name) ~= "string" or #name > 80 then
        error({code = "InvalidArgument", message = "Name must be at most 80 bytes."})
    end
    return context:WithLocks({"profile." .. context.AccountId}, function()
        local revision = Profile.Snapshot(context).revision + 1
        context.Storage:WriteField(context.AccountId, "profile", "details", {name = name, revision = revision})
        context:Publish("profile." .. context.AccountId, "NameChanged", revision, name)
        return name, revision
    end)
end

function Profile.Send.Typing(context, active)
    if type(active) == "boolean" then
        context:Publish("profile." .. context.AccountId, "Typing", active)
    end
end

return Profile
```

- 在启动时注册模块。模块名区分大小写，不能重复。模块名、处理函数名和事件名由 1–128 个 ASCII 字母、数字、点号、下划线或连字符组成。
- `Snapshot(context, params)` 接收单个 Lua 值，必须返回普通表。每次快照请求都会调用该函数，期间只能读取存储，不能发送事件。
- `Rpc.FunctionName(context, ...)` 处理 `CallAsync` 调用，可返回多个 Lua 值，包括中间及末尾的 `nil`。
- `Send.FunctionName(context, ...)` 处理单向消息。服务器丢弃返回值，不发送结果帧或错误帧。被拒绝的消息和执行失败的处理函数都会计入单向消息失败次数。分派单向消息时，服务器不会查找 RPC、快照或生命周期回调。

同一连接的调用按发送顺序执行。宿主操作会挂起当前协程。等待期间，其他连接的请求或定时器回调可能修改同一模块的状态。上下文只能在本次处理函数及其原始协程中使用。

| Context 成员 | 含义 |
| --- | --- |
| `ProjectName`、`ModuleName` | 当前项目名称与已注册模块名称。 |
| `VMId` | 在主 VM 中为空字符串，在子 VM 中为创建时指定的 ID。 |
| `SessionId` | 当前在线连接的不透明标识。 |
| `PeerAddress`、`ClientAddress` | 分别表示实际 TCP 对端地址和经[可信代理解析](<部署与编辑器设置.md#可信代理与-hmac-密钥>)得到的客户端地址。 |
| `AccountId` | 当前连接绑定的账号，登录前为 `nil`。 |
| `BindAccount(accountId)`、`Crypto` | [玩家身份和密码学辅助函数](#玩家身份)。 |
| `Storage` | 作用域限定在当前项目内的存储服务。 |
| `Notify(event, ...)` | 为当前调用方排入事件。 |
| `Send(sessionId, event, ...)` | 为当前 VM 可见的单个会话排入事件。ID 不能为空。 |
| `Multicast(ids, event, ...)` | 按会话 ID 数组发送事件，每个可见的接收方只收到一份。 |
| `Broadcast(event, ...)` | 主 VM 向项目中的所有会话广播，子 VM 仅向绑定到该子 VM 的会话广播。 |
| `JoinChannel(name, sessionId?)`、`LeaveChannel(name, sessionId?)` | 将指定可见会话加入或退出频道的操作排入队列。省略会话 ID 时使用当前调用方。 |
| `Publish(name, event, ...)`、`PublishMany(names, event, ...)` | 向单个频道或频道数组中所有频道的成员发送事件。同时加入多个目标频道的会话只收到一份。 |

Context 方法均使用 `:` 调用。处理函数成功返回后，宿主按调用顺序应用频道成员变更并确定各事件的接收方。对于 RPC，宿主先发送调用结果，再发送相应事件。若处理函数失败，宿主会丢弃排队的事件和频道成员变更，但无法撤销对 Lua 表的修改、已完成的存储写入或先前执行的宿主操作。事件带有当前模块名，不会自动刷新客户端代理数据，也不会为离线会话保留。

每个 VM 独立管理频道。频道名长度为 1–128 个 UTF-8 字节，不能含控制字符，也不能恰好为 `.` 或 `..`。每个会话在每个 VM 中最多可加入 256 个频道。目标数组最多包含 4,096 项。会话断开或解除绑定时，宿主会清除相应的频道成员关系，并移除空频道。

快照或 RPC 处理函数抛出普通 Lua 错误时，请求以 `ServerFailure` 失败。也可以抛出包含字符串 `code`、字符串 `message` 与可选正整数 `retryAfterSeconds` 的表。自定义错误码须以 ASCII 字母开头，后接至多 63 个 ASCII 字母或数字。非法错误码会映射为 `ServerFailure`，宿主错误保留原有错误码。

- 每次调用的总时限为 **10 秒**，包括排队与等待宿主操作的时间，其中同步执行时间累计不得超过 **500 毫秒**。排队、I/O 或可中断的执行过程超时时，仅本次调用以 `Timeout` 失败。内存与并发设置详见[配置运行上限](<部署与编辑器设置.md#配置运行上限>)。
- 若主 VM 崩溃、耗尽内存或停止响应，宿主会让未完成的调用直接失败且不重放，清空所有频道，销毁全部子 VM，并沿用原有连接、会话 ID 和已验证的账号绑定关系重建主 VM 的在线会话表。恢复期间的请求会失败。主 VM 启动后，宿主发送[项目重置消息](#websocket-消息)。业务数据只有已持久化的部分可以保留。若入口加载失败，项目将保持不可用，直至修复并重启服务。
- 服务端逻辑禁止使用 `io`、`os`、`debug`、`load`、`loadfile`、`dofile` 或加载原生库。所有持久化操作必须通过 `context.Storage` 完成。

### 玩家身份

共享项目密钥用于 WebSocket 握手。新连接的 `AccountId == nil`。默认情况下，访问任何模块的快照、RPC 或单向消息处理函数都须先绑定账号。模块显式声明 `AllowAnonymous = true` 后，**该模块中的所有远程处理函数**都允许匿名访问，因此请将公开的登录接口与需要认证的玩法接口放在不同模块中。未登录时，请求受保护的快照或 RPC 会收到 `AuthenticationRequired`，受保护的单向消息则会被拒绝且没有回包。

项目自行决定如何验证凭据，以及玩家有权访问哪些资源。以密码登录为例，假设项目已保存 `PasswordHash` 生成的哈希值，登录模块可以这样核验密码。

```lua
local Login = {AllowAnonymous = true, Rpc = {}}

function Login.Rpc.Authenticate(context, account, password)
    local record = context.Storage:ReadField(account, "login", "passwordHash")
    if not record.found or not context.Crypto:PasswordVerify(password, record.value) then
        error({code = "InvalidCredential", message = "Login failed."})
    end
    context:BindAccount(account)
    context:JoinChannel("profile." .. context.AccountId)
    return context.AccountId
end

return Login
```

只有主 VM 中的 RPC 可以为发起调用的连接绑定账号。绑定立即生效。再次绑定相同 ID 会成功，改绑其他 ID 则会失败。务必先验证凭据再绑定。宿主会将已绑定的 ID 传给子 VM，并在主 VM 重启时恢复绑定。重置会清空频道，项目须安排会话重新加入。连接断开后绑定即失效，新连接可通过[客户端 API](<原生客户端 API.md>)重新认证。是否允许多个连接共用一个账号由项目决定。

| `context.Crypto` 方法 | 行为 |
| --- | --- |
| `RandomBytes(length)` | 返回 1–4096 字节的密码学安全随机数据。 |
| `PasswordHash(password)` | 接收 1–4096 字节的密码，返回加盐后的 scrypt 哈希值。宿主使用 N=32768、r=8、p=3，盐长 16 字节，输出 32 字节。 |
| `PasswordVerify(password, hash)` | 返回密码是否与上述格式的哈希值匹配。 |
| `HmacSha256(keyName, message)` | 使用[宿主管理的密钥](<部署与编辑器设置.md#可信代理与-hmac-密钥>)，对不超过 65536 字节的消息计算消息认证码，返回 32 字节的原始数据。 |
| `TimingSafeEqual(a, b)` | 比较两个字节串，每个最长 4096 字节。长度不同时立即返回 false，长度相同时采用恒定时间比较。 |

使用 `:` 调用这些方法。同一时刻最多可执行 2 项密码哈希或验证操作。每个项目按客户端地址限制调用频率，每个地址最多可用 5 次密码操作额度，每 10 秒恢复 1 次。WebSocket 升级请求也按项目和客户端地址计数，最多累积 2048 次额度，每 8 毫秒恢复 1 次。玩法相关的限流由项目 Lua 实现。传输凭据时请使用 HTTPS/WSS。

### 会话、Tick 与定时器

在模块定义中，可与 `Rpc`、`Snapshot` 并列声明以下可选回调。启动和会话回调按模块注册顺序执行。

- `OnStart(context, data)` 在在线会话表初始化后执行，故障恢复后也会执行。主 VM 收到的数据为 `nil`。`Net.GetSession(id)` 返回 `{SessionId, PeerAddress, ClientAddress, AccountId}` 的副本或 `nil`，`Net.ListSessions()` 返回由这些副本组成的数组。
- `OnConnect(context)` 在项目连接加入主 VM 或会话绑定到子 VM 时执行。此时会话已在表中。主 VM 执行完该回调后才发送 `ready`。恢复时不会为已有连接再次调用此回调。
- `OnDisconnect(context, reason)` 在会话移出表后执行。断开原因为字符串形式的 WebSocket 关闭码，或 `"failed"`、`"unbound"`、`"shutdown"`。进程崩溃时无法执行清理回调。
- `OnTick(context, deltaSeconds)` 按 `TickIntervalMs` 指定的间隔执行，默认为 50 毫秒。宿主用单调时钟测量实际经过的秒数，不补跑错过的周期，同一模块的两次 Tick 不会重叠。未定义该回调的模块不会触发 Tick。
- `context:After(ms, callback)` 和 `context:Every(ms, callback)` 分别创建一次性和周期性定时器。将返回的定时器 ID 传给 `context:CancelTimer(id)` 即可取消。所有间隔均须为 1 至 2147483647 之间的整数毫秒。每个 VM 最多同时运行 4096 个定时器，含 Tick。周期性定时器不会补发错过的回调。

定时器回调会收到新的上下文。除会话回调、RPC、单向消息与快照处理函数外，`SessionId` 和 `PeerAddress` 均为空字符串。如需稍后调用 `Send`，请保存会话 ID，勿保留调用方的上下文。快照处理函数不能发送事件、设置定时器或修改运行状态。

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

子 VM 的入口路径遵循[项目 Lua 入口](<部署与编辑器设置.md#项目-lua-入口>)的规则。入口脚本必须注册列表中指定的全部模块（1–128 项），可选的初始数据通过 `OnStart` 传入。VM ID 遵循下文的账号名限制。`BindSession(id, sessionId?)` 和 `UnbindSession(id, sessionId?)` 默认使用调用方的会话。每个会话只能绑定一个子 VM。该会话对指定模块的 RPC、单向消息和快照请求直接交给子 VM，其他模块仍由主 VM 处理。子 VM 只能向绑定到自身的会话发送事件。

`context:Post(id, module, data)` 将控制消息排入队列。主 VM 通过 ID 指定目标子 VM，子 VM 用 `""` 指定主 VM。接收模块通过 `OnMessage(context, sourceId, data)` 处理消息。成功入队仅表明消息已被接收，处理结果需要单独确认。结算时，请先将结果发送给主 VM，由主 VM 提交并明确确认后，再调用 `context:DestroyVM(id)`。只有主 VM 可以创建、绑定、解绑和销毁子 VM，或写入持久化数据。

若子 VM 发生故障，宿主会解除它的所有会话绑定，清空它的频道，让它的调用失败，并向原先绑定的会话发送子 VM 重置消息。主 VM 会收到 `OnVMLost(context, id)` 回调。其他房间继续运行。

## 存储服务

仅服务端 Lua 可以使用 `context.Storage`。账号、分类与字段名的长度为 1–64 个 UTF-8 字节，可包含斜杠，不能含控制字符，也不能恰好为 `.` 或 `..`。存储账号用于划分命名空间，访问权限须由项目代码检查。例如，使用 `context.AccountId` 确定数据归属，避免直接采信客户端传来的所有者 ID。

每个字段保存一个[二进制 Lua 值](#lua-数据与传输编码)，编码后的大小上限为 **1 MiB**。这一限制按字段计算，一个分类可以分布在多个快照分片中。数据目录与备份方法见[部署与恢复](<部署与编辑器设置.md#管理与运行边界>)。

| `context.Storage` 方法 | 结果 |
| --- | --- |
| `AccountExists(account)` | 返回布尔值，表示账号是否存在。即使分类为空，该账号也仍然存在。 |
| `ListAccounts(sampleCount, categoryFilter)` | 符合条件的账号名数组。 |
| `ListAccountsPage(categoryFilter, after, limit)` | `{accounts = {...}, nextCursor = cursor}`，按 UTF-8 字节升序返回游标之后的账号，不包含游标本身。 |
| `ReadField(account, category, field)` | `{found = boolean, value = value}`。字段缺失时返回 `found = false`、`value = nil`。 |
| `ListFields(account, category, beforeKey, limit)` | `{entries = {{key = key, value = value}, ...}, nextCursor = cursor}`。 |
| `WriteField(account, category, field, value)` | 返回 `nil`。覆盖字段值，当 `value` 为 `nil` 时删除该字段。 |
| `WriteBatch(changes)` | 成功时返回 `nil`。传入下标连续的字段变更数组，在当前项目内一次提交所有变更。 |

- 调用 `context.Storage` 方法时使用 `:`。读取操作不会创建账号。账号或分类缺失时返回空列表或字段缺失结果，而文件系统检查失败或数据损坏会抛出 `StorageFailure`。
- `ListAccounts` 的 `sampleCount` 参数接受非负的 64 位有符号整数。传入 `nil` 或 `0` 时，按 UTF-8 字节升序返回所有匹配的账号。传入正数时，按随机顺序抽取不重复的账号，最多返回全部匹配账号。可选的 `categoryFilter` 仅保留包含指定分类的账号。列表较大时使用 `ListAccountsPage`，首次调用的游标传 `nil`。每页默认返回 50 项，可指定 1–100 项。
- `ListFields` 按 UTF-8 字节降序排列字段，与区域设置及数值大小无关。`beforeKey = nil` 表示从首页开始。传入指定键时，只返回严格小于该键的字段，该键本身不必存在。`limit` 默认为 `50`（有效范围 `1–100`）。存在更多匹配字段时，`nextCursor` 为本页最后一个键，否则为 `nil`（空范围返回空 `entries` 与 `nextCursor = nil`）。
- `ListFields` 按页读取当前字段，各页不共享快照。如需获取大于当前游标的新插入键，请从首页重新刷新。若希望字节序与时间一致，请使用固定宽度时间戳。
- 只有主 VM 中的非快照处理函数可以写入。写入时会按需创建账号和分类。写入 `nil` 会删除字段，保留账号和分类。服务器完成[组提交并刷盘](#保护共享数据更新)后才确认写入成功。后续 Lua 逻辑失败无法撤销已提交的写入。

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

一次批量写入可包含 1–256 个互不重复的 `account`、`category`、`field` 组合，最多涉及同一项目中的 64 个账号与分类组合。传给宿主的参数编码后不得超过 2 MiB。省略 `value` 或传入 `nil` 可删除对应字段。

写入器空闲时会立即开始提交。等待磁盘 I/O 期间，新入队的事务可合并到下一组，每组最多 256 笔事务或 4 MiB 日志记录。写入器追加日志并刷盘后，才将各笔事务的完整结果对外发布并返回成功。一次读取或管理查询只能看到事务提交前或提交后的完整状态。两次读取之间可能发生新的提交。刷盘失败时，该项目会停止接受写入。即使应答丢失或请求超时，写入也可能已经完成，请先检查业务状态再决定是否重试。

## Lua 数据与传输编码

游戏通信和存储字段使用相同的二进制 Lua 值编码。所有多字节数值均采用小端序。`u8` 和 `u32` 分别表示 8 位和 32 位无符号整数。每个值以一字节类型标签开头，后面紧跟该值的数据。

| 标签 | Lua 值 | 数据 |
| ---: | --- | --- |
| 0 | `nil` | 无 |
| 1 | `false` | 无 |
| 2 | `true` | 无 |
| 3 | 整数 | 64 位有符号整数 |
| 4 | 浮点数 | 有限的 IEEE 754 双精度浮点数（binary64） |
| 5 | 字节串 | `u32` 字节数，后接相应数量的原始字节，可包含零字节 |
| 6 | 表 | `u32` 键值对数量，后接各组键和值。每组先写键，再写值，两者均带标签 |

表可以为空或稀疏，也可以混用布尔键、数字键与字符串键。键按 Lua 的相等规则判重，因此整数 `1` 与浮点数 `1.0` 不能同时作为键。缺失项应直接省略，显式编码的 `nil` 不能用作表中的键或值。对同一无环表的多次引用会分别编码为独立副本。不支持循环引用、元表、以表为键、函数、线程、userdata、类实例或原生容器。

**值列表**先写入 `u32` 类型的数量，再写入对应数量的带标签值。参数和 RPC 返回值会保留每个 `nil` 的位置，包括末尾的 `nil`。例如，不返回任何值编码为 `00 00 00 00`，只返回一个 `nil` 编码为 `01 00 00 00 00`。

每条消息连同消息头在内不得超过 **2 MiB**。单个值或整个值列表最多包含 **65,536 个节点**，表、键和值均计入其中。嵌套深度从零开始计算，最大为 **64**。未知标签、数据截断、多余字节、非法数量与非有限数值都会被拒绝。

[管理端 HTTP API](#http-健康检测与只读管理) 用 JSON 表示 `WireValue`，可用形式为 `["nil"]`、`["bool",true]`、`["int","9223372036854775807"]`、`["float","1.5"]`、`["string","Ynl0ZXM="]` 或 `["table",[[key,value],...]]`。数字以十进制文本表示，字节串使用 Base64。表中每对键和值都递归使用同一套标签。

## WebSocket 消息

按[部署示例](<部署与编辑器设置.md#部署与启动>)连接时，使用 `ws://host:7100/api/v1/net`。直连时请使用该实例的游戏端口，通过 TLS 代理时可使用 `wss://game.example.com/api/v1/net`。请勿将凭据写入 URL。WebSocket 消息压缩已关闭。

**控制消息**使用 UTF-8 JSON 文本。连接后须在 10 秒内首先发送 `{"type":"auth","key":"<project-key>"}`，消息大小不得超过 32 KiB。仅编辑器的[本地服务器](<部署与编辑器设置.md#配置开发环境客户端>)接受空密钥。缺少认证消息或认证无效时，服务器会以关闭码 `4401` 断开连接，客户端在本次游戏会话中停止自动重连。收到 `{"type":"ready","version":1}` 后才能发送业务消息。通过项目认证不会自动绑定玩家账号。

每条**业务消息**都用一条二进制 WebSocket 消息发送。首字节是操作码，后续字段按下表顺序紧密排列，没有填充字节或外层长度。值和值列表采用[上述二进制编码](#lua-数据与传输编码)。使用文本发送业务请求会导致连接以关闭码 `1003` 断开。

| 操作码 | 方向 | 操作 | 操作码后的字段 |
| ---: | --- | --- | --- |
| 1 | 客户端 → 服务端 | 获取快照 | ID、模块名、一个参数值 |
| 2 | 客户端 → 服务端 | `CallAsync` | ID、模块名、RPC 名、参数列表 |
| 3 | 客户端 → 服务端 | `Send` | 模块名、单向消息处理函数名、参数列表 |
| 4 | 服务端 → 客户端 | 快照成功 | ID、一个表值 |
| 5 | 服务端 → 客户端 | RPC 成功 | ID、返回值列表 |
| 6 | 服务端 → 客户端 | 快照或 RPC 失败 | ID、错误码、错误消息、重试等待时间 |
| 7 | 服务端 → 客户端 | 事件 | 模块名、事件名、参数列表 |

ID、模块名、处理函数名、事件名和错误码都先写入一个 `u8` 表示字节数，再写入相应的 ASCII 字节。ID 和名称由 1–128 个字母、数字、点号、下划线或连字符组成。错误码由 1–64 个字母或数字组成，首字符必须是字母。错误消息先用 `u32` 表示字节数，再写入最多 16 KiB 的 UTF-8 文本。重试等待时间是 `u32` 类型的整秒数，零表示未指定等待时间。

若错误消息超出上限，服务器会截取上限内最长的完整 UTF-8 字符前缀（字节数仅计入消息正文）。原生客户端会拒绝超限或 UTF-8 编码无效的消息。

客户端按 ID 将响应与未完成的请求匹配。重复使用尚未完成的请求 ID 或发送格式错误的请求头，都会使连接以关闭码 `1008` 断开。RPC 成功时，服务器先返回结果，再发送该调用排入队列的事件。`Send` 不带 ID，即使遭到拒绝也不会收到响应。成功执行的单向消息处理函数仍可发送事件。

- 每条连接最多有 256 个未完成请求，请求数据合计不得超过 8 MiB，单向消息也计入这两项限制。每条连接的发送缓冲区上限为 8 MiB。服务器会关闭接收过慢的连接，并通过 ping/pong 检测失效连接。项目与单次处理函数调用的上限见[配置运行上限](<部署与编辑器设置.md#配置运行上限>)。
- 每次组播或频道发布均按一个事件计数。一个事件发给多个接收方时，每个接收方各计一次投递。每个 VM 队列中的所有事件合计最多投递 65,536 次，投递数据总量不得超过 64 MiB。单次提交在去重前最多可检查 262,144 个候选接收方。超过任一投递上限时，本次调用以 `RateLimited` 失败。

`reset` 是独立的控制消息。项目重置时模块列表为空。子 VM 重置时，`"scope":"child"` 表明影响范围，模块列表包含由该子 VM 处理的模块。恢复受影响的请求前，客户端须发送不超过 1 KiB 的 `reset_ack` 文本消息，原样返回收到的令牌。若服务器在 10 秒内未收到匹配的确认消息，会关闭该连接。[原生客户端会自动确认重置](<原生客户端 API.md#处理服务端重置>)。

```text
服务端 → 客户端  {"type":"reset","scope":"project","token":"<uuid>","modules":[]}
客户端 → 服务端  {"type":"reset_ack","token":"<uuid>"}
```

## HTTP 健康检测与只读管理

同一示例中的 HTTP API 基地址为 `http://host:7100/api/v1`。公开端点 `GET /api/v1/health` 无需密钥，返回 `{"service":"LudorkServer","project":"MyGame"}`。`project` 字段标明该实例运行的项目。

游戏客户端通过 WebSocket 模块接口查询与写入数据。服务器没有提供给游戏客户端的账号或字段 REST 接口，也没有写入令牌接口。

在正式部署的服务中，`GET /health` 通过 `Access-Control-Allow-Origin: *` 允许无凭据的浏览器跨域请求。本地模式不启用 CORS，且将浏览器请求限制在本地服务范围内。该跨域许可仅限公开健康检测路由。

从管理端口的根路径打开网站，例如 `http://host:7101/`。管理网站将 `/api/v1/admin` 下的同源请求代理到配置的游戏端口。后端负责认证，不为管理接口启用 CORS。

本地运行时，请携带 `X-Ludork-Admin: 1` 请求头并提交 `{"key":"","password":""}`，随后保留会话 Cookie。正式部署的服务要求两项凭据均非空。

| `/api/v1/admin` 下的方法与路径 | 要求 | 成功响应 |
| --- | --- | --- |
| `POST /login` | JSON `{"key":"...","password":"..."}` 与 `X-Ludork-Admin: 1` | `{"project":"MyGame"}`，并设置会话 Cookie。 |
| `GET /session` | 会话 Cookie | `{"project":"MyGame"}` |
| `POST /logout` | 会话 Cookie 与 `X-Ludork-Admin: 1` | `{}`，清除会话 Cookie。 |
| `GET /status` | 会话 Cookie | 项目运行态概览（`project`、`localMode`、`uptimeSeconds`、`lua`、`network`、`policy` 与 `storage` 摘要）。`policy` 对象列出 `gamePort`、`managementPort` 和 `trustedProxyCount`。 |
| `GET /accounts` | 会话 Cookie，可选 `category` 和 `order=desc` | `{accounts:string[], nextCursor:string\|null}` |
| `GET /accounts/:account/categories` | 会话 Cookie | `{categories:string[], nextCursor:string\|null}` |
| `GET /accounts/:account/categories/:category` | 会话 Cookie，可选精确匹配的 `field` | `{value:WireValue, sizeBytes:number, updatedAt:string, fieldCount:number, nextCursor:string\|null}`。返回的表只含当前页。大小、更新时间与字段数描述整个分类。 |
| `GET /search` | 会话 Cookie，可选 `q`、`account`、`category`、`field`、`type` 和 `limit`（1–200，默认 50） | 每项匹配结果都包含顶层字段名和嵌套路径。响应包含 `matches`、`scannedAccounts`、`scannedFiles`、`skippedFiles` 和 `truncated`。文件计数按逻辑分类统计。一次检索最多扫描 500 个分类、8192 个字段和 16 MiB 的编码值，最长耗时 1.5 秒。 |

三个账号相关接口均接受可选参数 `after`、`q` 和 `limit`。`after` 用作分页游标，结果不含游标所指的项，`q` 按名称子串匹配且不区分大小写，`limit` 为每页条数（1–100，默认 50）。结果按 UTF-8 字节升序排列，查询账号时可显式指定降序。首页省略游标，之后用返回的 `nextCursor` 继续查询，直到它为 `null`。字段值较大时，一页返回的条数可能少于指定上限。查看器只对当前页中的字段执行筛选、复制和下载。跨页搜索请使用全局查询（Global Query）。

每个路径参数须单独编码为一个 URL 路径段。会话与项目绑定，有效期为 8 小时，在退出登录或后端重启后立即失效。Cookie 名称由项目名和管理端口决定。Cookie 设置为 `HttpOnly` 与 `SameSite=Strict`，作用域限定于 `/api/v1/admin`。

所有管理响应均设置 `Cache-Control: no-store`，前端不在浏览器存储中保存任何凭据（仅保存主题等非敏感界面偏好）。管理接口不提供写入或删除操作。数据查看器会完整渲染精确整数、带类型的键以及转义字节字符串。

非 2xx HTTP 响应均包含 `code`、`message` 及可选 `retryAfterSeconds`。常见状态码包括 `400`（`InvalidArgument`）、`401`/`403`（`AuthenticationFailed`）、`404`（资源缺失时的 `InvalidArgument`）、`429`（`RateLimited`，同时设置 `Retry-After` 响应头）与 `500`（`StorageFailure` 或 `ServerFailure`）。快照和 RPC 请求失败时，通过二进制错误帧返回错误。

直接使用 HTTP 和 WS 时，流量以明文传输。仅凭项目密钥无法获得玩家身份。对外开放服务之前，请先阅读[部署信任边界](<部署与编辑器设置.md#管理与运行边界>)。
