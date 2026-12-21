# Server Lua and Protocol

Node.js owns connections, project authentication, storage and process supervision, while project Lua 5.4.5 modules implement explicit snapshots, RPCs with results, one-way messages and named events. Each project has one authoritative Lua state in an isolated Wasmoon process and can start additional VMs for busy rooms. All these VMs run without client Standard extensions or native modules. See [Native Client API](<Native Client API.md>) for client proxy usage and [Deployment and Editor Settings](<Deployment and Editor Settings.md#project-lua-entry>) for entry paths.

## Server Lua modules

In the **Empty** template, `Main.lua` loads only `Framework.Net` and registers no remote modules. To expose a feature, create a project module beside the entry and register it there. This example assumes the project has supplied a `Login` module as described under [player identity](#player-identity).

```lua
local Net = require("Framework.Net")
local Login = require("Login")
local Profile = require("Profile")

Net.RegisterModule("Login", Login)
Net.RegisterModule("Profile", Profile)
```

For example, `Profile.lua` below uses the caller's bound account. It stores a name and revision in one field. The snapshot and RPC return values can populate the [client proxy](<Native Client API.md>). Other authenticated connections for the same account can use the event to update their own proxy.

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

- Register unique, case-sensitive module names at startup. Module, handler and event names use 1–128 ASCII letters, digits, dots, underscores or hyphens.
- `Snapshot(context, params)` receives one Lua value and must return an ordinary table. Each request calls the handler with read-only storage and no event emission.
- `Rpc.FunctionName(context, ...)` handles `CallAsync`. It can return multiple Lua values including intermediate and trailing `nil` values.
- `Send.FunctionName(context, ...)` handles one-way messages. The server discards returns and sends no result or error frame. Rejections and handler failures count towards the failed-send metric. The dispatcher never looks up an RPC, snapshot or lifecycle hook for a one-way message.

Calls on one connection run in send order. Host operations suspend the current coroutine. Other connections and timers can update the module while it waits. Use a context only in its original handler and coroutine.

| Context member | Meaning |
| --- | --- |
| `ProjectName`, `ModuleName` | Current project and registered module. |
| `VMId` | Empty string in the main VM, otherwise the ID assigned at creation. |
| `SessionId` | Opaque ID for the current online connection. |
| `PeerAddress`, `ClientAddress` | TCP peer and effective client address after [trusted proxy resolution](<Deployment and Editor Settings.md#trusted-proxies-and-hmac-keys>). |
| `AccountId` | Account bound to this connection or `nil` before login. |
| `BindAccount(accountId)`, `Crypto` | [Player identity and cryptographic helpers](#player-identity). |
| `Storage` | Storage services confined to this project. |
| `Notify(event, ...)` | Queue an event for the caller. |
| `Send(sessionId, event, ...)` | Queue an event for one visible session. An empty ID is invalid. |
| `Multicast(ids, event, ...)` | Send once to each visible recipient in an array of session IDs. |
| `Broadcast(event, ...)` | Reach all sessions in the project from the main VM, or all bound sessions from a child. |
| `JoinChannel(name, sessionId?)`, `LeaveChannel(name, sessionId?)` | Queue a membership change for a visible session, defaulting to the caller. |
| `Publish(name, event, ...)`, `PublishMany(names, event, ...)` | Address one channel or the union of an array of channels. Overlapping memberships receive one copy. |

Call methods with `:`. The host applies channel changes and resolves recipients in call order after the handler succeeds. It sends an RPC result before the resulting events. A failed handler discards its queued events and membership changes. It cannot undo Lua table edits, completed writes or earlier host operations. Events use the current module name, never refresh proxies and have no offline backlog.

Channels are scoped to a VM. Their names accept 1–128 UTF-8 bytes without control characters, excluding `.` and `..`. A session can join 256 channels per VM. Target arrays accept up to 4,096 entries. The host removes memberships on disconnect or unbinding and drops empty channels.

For a snapshot or RPC, an ordinary Lua error fails the request with `ServerFailure`. Handlers may instead raise a table with string `code`, string `message` and optional positive integer `retryAfterSeconds`; codes must begin with an ASCII letter followed by up to 63 ASCII letters or digits (invalid codes map to `ServerFailure`), while host errors keep their stable codes.

- Each call has **10 seconds** including queue and host waits, with **500 ms** of cumulative synchronous execution. A queue, I/O or interruptible execution timeout fails that call with `Timeout`. See [runtime limits](<Deployment and Editor Settings.md#configure-runtime-limits>) for memory and concurrency settings.
- If the main VM crashes, runs out of memory or stops responding, the host fails pending calls without replay, clears all channels, destroys the child VMs and rebuilds the main VM's online table using the same connections, session IDs and verified account bindings. Requests fail during recovery. After startup the host sends a [project reset](#websocket-messages). Only persisted business data survives. An entry that fails to load leaves the project unavailable until corrected and restarted.
- **Sandbox restrictions:** Server logic cannot use `io`, `os`, `debug`, `load`, `loadfile`, `dofile` or native library loading; all persistence goes through `context.Storage`.

### Player identity

A shared project key grants access to the WebSocket handshake. A new connection starts with `AccountId == nil`. Every module requires a bound account for snapshots, RPCs and one-way messages unless it explicitly declares `AllowAnonymous = true`. That flag applies to **every remote handler in that module**, so keep public login separate from private gameplay. Before login, protected calls return `AuthenticationRequired` and protected one-way messages are rejected silently.

The project decides how to validate credentials and which resources a player may access. For a password-based example, assume the project already stored a hash produced by `PasswordHash`. The login module can verify it as follows.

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

Only a main VM RPC can bind its own connection. Binding takes effect immediately. Calling again with the same ID succeeds and switching identities fails. Keep credential checks before binding. The host supplies the bound ID to the child VM and restores it when the main VM restarts. A reset clears channels, so the project must arrange rejoining. A disconnected socket loses the binding. Use [the client API](<Native Client API.md>) to authenticate a new connection. The project decides whether multiple connections may share an account.

| `context.Crypto` method | Behaviour |
| --- | --- |
| `RandomBytes(length)` | Returns 1–4096 cryptographically random bytes. |
| `PasswordHash(password)` | Returns a salted scrypt hash for a 1–4096 byte password. The host uses N=32768, r=8, p=3, 16 bytes of salt and a 32-byte output. |
| `PasswordVerify(password, hash)` | Returns whether the password matches a hash in that format. |
| `HmacSha256(keyName, message)` | Returns the raw 32-byte MAC for up to 65536 bytes, using a [host-managed secret](<Deployment and Editor Settings.md#trusted-proxies-and-hmac-keys>). |
| `TimingSafeEqual(a, b)` | Compares byte strings up to 4096 bytes each. Unequal lengths return false immediately. Equal lengths use constant-time comparison. |

Use `:` to call these helpers. Password operations share a two-operation concurrency limit and allow five attempts per project and client address, replenishing one every ten seconds. WebSocket upgrades allow a burst of 2048 per project and client address, replenishing one every 8 ms. Apply gameplay limits in project Lua. Use HTTPS/WSS when transmitting credentials.

### Sessions, ticks and timers

Register optional callbacks alongside `Rpc` and `Snapshot`. Startup and session callbacks run in module registration order.

- `OnStart(context, data)` runs after the online table is initialised, including after recovery. The main VM receives `nil`. `Net.GetSession(id)` returns a copy of `{SessionId, PeerAddress, ClientAddress, AccountId}` or `nil`, and `Net.ListSessions()` returns an array of copies.
- `OnConnect(context)` runs when a project connection joins the main VM or a session binds to a child. The session is already in the table. The main VM finishes this callback before sending `ready`. Recovery skips this callback for existing connections.
- `OnDisconnect(context, reason)` runs after removal. The reason is the WebSocket close code as text or `"failed"`, `"unbound"` or `"shutdown"`. A process crash cannot run cleanup callbacks.
- `OnTick(context, deltaSeconds)` runs at `TickIntervalMs` (default 50). The host measures elapsed seconds with a monotonic clock, skips missed periods and never overlaps a module's ticks. Modules without this callback have no tick.
- `context:After(ms, callback)` and `context:Every(ms, callback)` return a timer ID for `context:CancelTimer(id)`. Use whole milliseconds from 1 to 2147483647 for all intervals. Up to 4096 timers, including ticks, can be active in a VM. A repeating timer skips missed periods.

Timer callbacks receive a fresh context. Outside session callbacks, RPCs, one-way handlers and snapshots, `SessionId` and `PeerAddress` are empty. Capture an ID for `Send` instead of retaining a caller's context. Snapshots cannot send events, schedule timers or modify the runtime.

### Rooms and areas of interest

The optional Lua modules below keep their state in the current VM. Project logic owns admission, movement rules and cleanup.

- `require("Framework.Room").New(channel)` creates a room using a dedicated channel. `room:Join(context, id)` and `room:Leave(context, id)` return whether membership changed. Use `Has(id)`, `Members()`, `Count()`, `Broadcast(context, event, ...)` and `Close(context)` on the room. Closing removes members and prevents new joins.
- `require("Framework.AOI").New(cellSize)` creates a grid with a positive finite cell size. `grid:Update(id, mapId, x, y)` returns two arrays of session IDs that entered and left the neighbourhood. Map IDs are strings or integers. `grid:Nearby(id)` covers the same map's current cell and eight neighbours, excluding the caller. Pass the result to `context:Multicast`. `grid:Remove(id)` returns the former neighbours.

Call `Leave` and `Remove` on disconnect. Host channel cleanup cannot modify project Lua tables.

### Child VMs

For CPU-intensive rooms, the main VM can create a separate process and route selected modules to it on the same WebSocket. For example, inside a main VM RPC after validating room admission, create a VM once and bind the caller.

```lua
context:CreateVM("arena7", "Arena.lua", {"Battle"}, {round = 1})
context:BindSession("arena7")
```

The entry path follows the project entry rules. It must register each listed module (1–128 entries) and receives the optional initial data in `OnStart`. VM IDs use the account name constraints below. `BindSession(id, sessionId?)` and `UnbindSession(id, sessionId?)` default to the caller. Each session can bind to one child. Its selected RPCs, one-way messages and snapshots go directly to that child. Other modules still use the main VM. Child events can only reach that child's sessions.

`context:Post(id, module, data)` queues a control message. The main VM addresses a child by ID, and a child sends to the main VM with `""`. The receiving module handles `OnMessage(context, sourceId, data)`. Successful admission does not confirm processing. For settlement, send the outcome to the main VM, commit it there and confirm it explicitly before calling `context:DestroyVM(id)`. Only the main VM can create, bind, unbind and destroy children or write persistent data.

If a child fails, the host revokes its bindings, clears its channels, fails its calls and sends a child reset to its bound sessions. The main VM receives `OnVMLost(context, id)`. Other rooms keep running.

## Storage services

Only server Lua has `context.Storage`. Account, category and field names accept 1–64 UTF-8 bytes without control characters, excluding the exact names `.` and `..`. They may contain slashes. A storage account is a namespace. Project code must authorise access to it, for example by using `context.AccountId` instead of a client-supplied owner ID.

Each field stores one [binary Lua value](#lua-data-and-wire-encoding) of at most **1 MiB** including its encoding. The limit applies per field. A category can grow across multiple snapshot shards. See [deployment and recovery](<Deployment and Editor Settings.md#management-and-operational-limits>) for data directories and backups.

| `context.Storage` method | Result |
| --- | --- |
| `AccountExists(account)` | Boolean: whether the account exists, including an account with empty categories. |
| `ListAccounts(sampleCount, categoryFilter)` | Array of eligible account names. |
| `ListAccountsPage(categoryFilter, after, limit)` | `{accounts = {...}, nextCursor = cursor}`, ascending by UTF-8 bytes, strictly after the cursor. |
| `ReadField(account, category, field)` | `{found = boolean, value = value}`; missing fields return `found = false` and `value = nil`. |
| `ListFields(account, category, beforeKey, limit)` | `{entries = {{key = key, value = value}, ...}, nextCursor = cursor}`. |
| `WriteField(account, category, field, value)` | `nil`; replaces the field, or deletes it when `value` is `nil`. |
| `WriteBatch(changes)` | `nil` on success. Commit a dense array of field changes together within the project. |

- **Calling and missing data:** Call `context.Storage` methods with `:`. Reads never create accounts; missing accounts or categories yield empty lists or missing-field results, whereas filesystem inspection and corrupt-data errors raise `StorageFailure`.
- **Account listing (`ListAccounts`):** `sampleCount` accepts non-negative signed 64-bit integers (`nil` or `0` returns all matching accounts in ascending UTF-8 byte order; a positive count samples distinct accounts in random order, capped at the eligible count). An optional `categoryFilter` selects accounts containing that category. Use `ListAccountsPage` for large lists. Pass `nil` for the first cursor. Its limit defaults to 50 and accepts 1–100.
- **Field ordering and cursors (`ListFields`):** Fields sort in descending UTF-8 byte order regardless of locale or numeric interpretation. `beforeKey = nil` starts the first page; a supplied key is an exclusive upper bound whether stored or not. `limit` defaults to `50` (range `1–100`). `nextCursor` is the last returned key when more fields follow, or `nil` otherwise (empty ranges return empty `entries` and `nextCursor = nil`).
- **Live pagination (`ListFields`):** Pagination reads live fields without a cross-request snapshot. Refresh from the first page to see newer keys above a cursor, and use fixed-width timestamps when byte order should represent time.
- Only main VM handlers outside snapshots can write. Writes create missing accounts and categories. A `nil` value deletes a field and keeps the account and category. Writes are acknowledged after [durable group commit](#protect-shared-updates). A later Lua failure cannot undo them.

### Protect shared updates

Use `context:WithLocks(keys, callback)` for a read followed by a decision and a write. All handlers modifying that state must use the same keys. Pass 1–64 keys using the channel naming rules. Acquisition is ordered and scoped to the VM. Locks cover host waits and are released on return, failure or cancellation once outstanding operations finish. Nested acquisitions are rejected. The callback's results pass through to the caller.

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

A batch accepts 1–256 distinct `account`, `category`, `field` combinations across at most 64 account/category pairs in one project. Encoded host arguments must fit in 2 MiB. Omit `value` or supply `nil` to delete a field.

A free writer starts immediately. While it waits for disk I/O, up to 256 queued transactions or 4 MiB of log records can form the next group. After appending and synchronising the log, the writer publishes each complete transaction before reporting success. A read or management query cannot observe a partially published transaction. Separate reads can span commits. If synchronisation fails, the project stops accepting writes. A lost reply or timeout can follow a completed write. Check business state before deciding whether to retry.

## Lua data and wire encoding

Game traffic and stored fields use the same binary Lua values. All multi-byte numbers are little-endian. `u8` and `u32` denote unsigned 8-bit and 32-bit integers. Each value begins with a one-byte tag followed immediately by its payload.

| Tag | Lua value | Payload |
| ---: | --- | --- |
| 0 | `nil` | None |
| 1 | `false` | None |
| 2 | `true` | None |
| 3 | Integer | Signed 64-bit integer |
| 4 | Float | Finite IEEE 754 binary64 |
| 5 | Byte string | `u32` byte length, then exactly those bytes, including any embedded zeros |
| 6 | Table | `u32` entry count, then each key followed by its value, both tagged |

Tables may be sparse, empty or contain a mixture of boolean, numeric and string keys. Each key must be unique under Lua equality, so integer `1` and float `1.0` cannot both appear. Omit absent entries. An explicit `nil` key or table value is invalid. Repeated references to an acyclic table encode as independent copies. Cycles, metatables, table keys, functions, threads, userdata, class instances and native containers are not supported.

A **value list** starts with a `u32` count followed by that many tagged values. Arguments and RPC results retain every `nil` position, including trailing ones. For example, zero results encode as `00 00 00 00`, whereas a single `nil` encodes as `01 00 00 00 00`.

A complete message may contain at most **2 MiB**, including headers. Each value or entire value list allows up to **65,536 nodes** (including tables, keys and values) and a maximum nesting depth of **64**, starting at depth zero. Unknown tags, truncation, extra bytes, invalid counts and non-finite numbers are rejected.

The [management HTTP API](#http-health-and-read-only-management) represents a `WireValue` in JSON as `["nil"]`, `["bool",true]`, `["int","9223372036854775807"]`, `["float","1.5"]`, `["string","Ynl0ZXM="]` or `["table",[[key,value],...]]`. Numeric payloads use decimal text and byte strings use Base64. Each table pair contains two recursively tagged values.

## WebSocket messages

Connect to `ws://host:7100/api/v1/net` for the [example deployment](<Deployment and Editor Settings.md#deploy-and-start>). Use your instance's game port for a direct connection, or `wss://game.example.com/api/v1/net` through the TLS proxy. Keep credentials out of URLs. WebSocket message compression is disabled.

**Control messages** use UTF-8 JSON text. Send `{"type":"auth","key":"<project-key>"}` first, within 10 seconds and 32 KiB. Only the editor's [local server](<Deployment and Editor Settings.md#configure-the-development-client>) accepts an empty key. Missing or invalid authentication closes the connection with code `4401`, stopping automatic reconnection for that game session. Wait for `{"type":"ready","version":1}` before sending any application messages. Project admission alone does not bind a player account.

**Application messages** each occupy one binary WebSocket message. The first byte is the opcode. Append the fields in the order shown, without extra padding or an outer length. Values and lists use the [binary encoding above](#lua-data-and-wire-encoding). A text application request closes the connection with code `1003`.

| Opcode | Direction | Operation | Fields following the opcode |
| ---: | --- | --- | --- |
| 1 | Client → server | Snapshot | ID, module, one parameter value |
| 2 | Client → server | `CallAsync` | ID, module, RPC name, argument list |
| 3 | Client → server | `Send` | Module, one-way handler name, argument list |
| 4 | Server → client | Snapshot success | ID, one table value |
| 5 | Server → client | RPC success | ID, result list |
| 6 | Server → client | Snapshot or RPC failure | ID, error code, error message, retry delay |
| 7 | Server → client | Event | Module, event name, argument list |

ID, module, handler name, event name and error code each use a `u8` byte count followed by ASCII bytes. IDs and names contain 1–128 letters, digits, dots, underscores or hyphens. Error codes contain 1–64 alphanumeric characters and start with a letter. An error message uses a `u32` byte count followed by up to 16 KiB of UTF-8. The retry delay is a `u32` number of whole seconds, with zero indicating no delay was supplied.

If an error message exceeds this limit, the server sends the longest prefix that fits without splitting a UTF-8 character; the byte count covers only the message bytes. The native client rejects oversized messages and invalid UTF-8.

Match each response to a pending request by ID. A duplicate pending ID or malformed request header closes the connection with code `1008`. Successful RPC results precede events queued by that call. `Send` has no ID and produces no response, even when rejected. A successful one-way handler can still emit events.

- Each connection allows 256 outstanding requests and 8 MiB of request data, including one-way messages. Its outgoing buffer is limited to 8 MiB. The server closes slow connections and uses ping/pong to detect dead peers. Project and handler budgets are [configurable](<Deployment and Editor Settings.md#configure-runtime-limits>).
- Each multicast or channel publication counts as one event. Per VM, queued deliveries are limited to 65,536 recipients across events and 64 MiB after fan-out. One commit can visit at most 262,144 candidate recipients before deduplication. Exceeding a delivery budget fails the call with `RateLimited`.

A `reset` is an independent control message. A project reset has an empty module list. A child reset uses `"scope":"child"` and lists its routed modules. Echo the opaque token in a text `reset_ack` of up to 1 KiB before resuming affected requests. The server closes the socket if no matching acknowledgement arrives within 10 seconds. The [native client handles this automatically](<Native Client API.md#handle-a-server-reset>).

```text
server → client  {"type":"reset","scope":"project","token":"<uuid>","modules":[]}
client → server  {"type":"reset_ack","token":"<uuid>"}
```

## HTTP health and read-only management

The HTTP API base for the same example is `http://host:7100/api/v1`. The public `GET /api/v1/health` route requires no key and returns `{"service":"LudorkServer","project":"MyGame"}`. The `project` field identifies the project served by this instance.

Data queries and writes use WebSocket module APIs; there are no account/field REST or write-token endpoints.

In deployed services, `GET /health` permits cross-origin browser requests via `Access-Control-Allow-Origin: *` (browser clients omit credentials); local mode omits CORS and restricts browser requests to the local service. This cross-origin permission applies only to the public health route.

Open the management website at the root of its own port, for example `http://host:7101/`. It proxies same-origin calls under `/api/v1/admin` to the configured game port. The backend enforces authentication and does not enable CORS for management.

During local Play, submit `{"key":"","password":""}` with `X-Ludork-Admin: 1` and retain the session cookie; a deployed service requires non-empty values for both credentials.

| Method and path below `/api/v1/admin` | Requirement | Success body |
| --- | --- | --- |
| `POST /login` | JSON `{"key":"...","password":"..."}` and `X-Ludork-Admin: 1` | `{"project":"MyGame"}`, plus session cookie. |
| `GET /session` | Session cookie | `{"project":"MyGame"}` |
| `POST /logout` | Session cookie and `X-Ludork-Admin: 1` | `{}`, clears the cookie. |
| `GET /status` | Session cookie | Project runtime overview (`project`, `localMode`, `uptimeSeconds`, `lua`, `network`, `policy` and `storage` summary). The `policy` object reports `gamePort`, `managementPort` and `trustedProxyCount`. |
| `GET /accounts` | Session cookie, optional `category` and `order=desc` | `{accounts:string[], nextCursor:string\|null}` |
| `GET /accounts/:account/categories` | Session cookie | `{categories:string[], nextCursor:string\|null}` |
| `GET /accounts/:account/categories/:category` | Session cookie, optional exact `field` | `{value:WireValue, sizeBytes:number, updatedAt:string, fieldCount:number, nextCursor:string\|null}`. The table covers one page. Size, time and field count describe the category. |
| `GET /search` | Session cookie, optional `q`, `account`, `category`, `field`, `type` and `limit` (1–200, default 50) | Each match includes the top-level field and the nested path. The result contains `matches`, `scannedAccounts`, `scannedFiles`, `skippedFiles` and `truncated`. File counters refer to logical categories. The search covers up to 500 categories, 8192 fields, 16 MiB of encoded values and 1.5 seconds. |

The three account routes take an optional exclusive `after` cursor, a case-insensitive name substring `q` and `limit` (1–100, default 50). Results use ascending UTF-8 byte order unless descending account order is requested. Omit the cursor initially and continue with `nextCursor` until it is `null`. Large values can shorten a page. The inspector filters, copies and downloads fields on the displayed page. Use Global Query to search across pages.

Encode each path parameter as one URL segment. Sessions are project-bound and expire after eight hours. Logging out or restarting the backend invalidates them. The cookie name depends on the project name and management port. Cookies are `HttpOnly`, `SameSite=Strict` and scoped to `/api/v1/admin`.

Responses set `Cache-Control: no-store`, and the frontend never stores credentials in browser storage (only non-sensitive UI preferences such as theme mode). There is no management write or delete API; the viewer renders exact integers, typed keys and escaped byte strings.

Non-2xx HTTP responses include `code`, `message` and optional `retryAfterSeconds`. Common statuses are `400` (`InvalidArgument`), `401`/`403` (`AuthenticationFailed`), `404` (`InvalidArgument` for missing resources), `429` (`RateLimited`, also setting `Retry-After`) and `500` (`StorageFailure` or `ServerFailure`). Failed snapshot and RPC requests use binary error frames.

Direct HTTP and WS traffic is unencrypted. The project key alone grants no player identity. Review the [deployment trust boundary](<Deployment and Editor Settings.md#management-and-operational-limits>) before exposing the service.
