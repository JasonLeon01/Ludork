# Server Lua and Protocol

Node.js owns connections, project authentication, storage and process supervision, while project Lua 5.4.5 modules implement explicit snapshots, void RPCs and named events. Each project has one authoritative Lua state in an isolated Wasmoon process and can start additional VMs for busy rooms. All these VMs run without client Standard extensions or native modules. See [Native Client API](<Native Client API.md>) for client proxy usage and [Deployment and Editor Settings](<Deployment and Editor Settings.md#project-lua-entry>) for entry paths.

## Server Lua modules

The project entry loads framework modules from `lua/` and project modules from its private directory, registering modules explicitly:

```lua
local Net = require("Framework.Net")
local Storage = require("Modules.Storage")
local Profile = require("Profile")

Net.RegisterModule("Storage", Storage)
Net.RegisterModule("Profile", Profile)
```

A project `Profile.lua` can define both reads and writes:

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

- **Naming and registration:** Module, RPC and event names are case-sensitive and consist of 1–128 ASCII letters, digits, dots, underscores or hyphens. Duplicate registration fails initialisation. Only functions in the module's `Rpc` table are remotely callable; modules may omit `Snapshot` or `Rpc` if unused.
- **Snapshots (`Snapshot(context, params)`):** Receives one pure Lua value and must return an ordinary table. Every fetch invokes it again with read-only storage access and no event emission. The server neither caches client proxies nor replicates changes automatically.
- **RPCs (`Rpc.FunctionName(context, ...)`)** receive positional arguments including internal and trailing `nil` values. Return values are discarded. Calls on one connection execute in send order. A host operation such as a storage read suspends the current coroutine, so another connection or timer can update the same module before the read returns. Use the context only in its original handler and coroutine.

| Context member | Meaning |
| --- | --- |
| `ProjectName`, `ModuleName` | Current project and registered module. |
| `VMId` | Empty string in the main VM, otherwise the ID assigned at creation. |
| `SessionId` | Opaque ID for the current online connection. |
| `PeerAddress` | Actual TCP peer address; forwarded headers are ignored. |
| `Storage` | Storage services confined to this project. |
| `Notify(event, ...)` | Queue an event for the caller. |
| `Send(sessionId, event, ...)` | Queue an event for one visible session. An empty ID is invalid. |
| `Multicast(ids, event, ...)` | Send once to each visible recipient in an array of session IDs. |
| `Broadcast(event, ...)` | Reach all sessions in the project from the main VM, or all bound sessions from a child. |
| `JoinChannel(name, sessionId?)`, `LeaveChannel(name, sessionId?)` | Queue a membership change for a visible session, defaulting to the caller. |
| `Publish(name, event, ...)`, `PublishMany(names, event, ...)` | Address one channel or the union of an array of channels. Overlapping memberships receive one copy. |
| `AdmitWrite(account, category, field)` | Apply the configured interval inside the supplied `Storage.WriteField` RPC only. |

Call methods with `:`. The host applies channel changes and resolves recipients in call order after the handler succeeds. It sends the RPC acknowledgement before the resulting events. A failed handler discards its queued events and membership changes. It cannot undo Lua table edits, completed writes or earlier host operations. Events use the current module name, never refresh proxies and have no offline backlog.

Channels are scoped to a VM. Their names accept 1–128 UTF-8 bytes without control characters, excluding `.` and `..`. A session can join 256 channels per VM. Target arrays accept up to 4,096 entries. The host removes memberships on disconnect or unbinding and drops empty channels.

An ordinary Lua error fails the request with `ServerFailure`. Handlers may instead raise a table with string `code`, string `message` and optional positive integer `retryAfterSeconds`; codes must begin with an ASCII letter followed by up to 63 ASCII letters or digits (invalid codes map to `ServerFailure`), while host errors keep their stable codes.

Validation and account authorisation are project responsibilities because the shared project key does not authenticate individual account IDs.

- Each call has **10 seconds** including queue and host waits, with **500 ms** of cumulative synchronous execution. A queue, I/O or interruptible execution timeout fails that call with `Timeout`. See [runtime limits](<Deployment and Editor Settings.md#configure-runtime-limits>) for memory and concurrency settings.
- If the main VM crashes, runs out of memory or stops responding, the host fails pending calls without replay, clears all channels, destroys the child VMs and rebuilds the main VM's online table using the same connections and session IDs. Requests fail during recovery. After startup the host sends a [project reset](#websocket-messages). Only persisted business data survives. An entry that fails to load leaves the project unavailable until corrected and restarted.
- **Sandbox restrictions:** Server logic cannot use `io`, `os`, `debug`, `load`, `loadfile`, `dofile` or native library loading; all persistence goes through `context.Storage`.

### Sessions, ticks and timers

Register optional callbacks alongside `Rpc` and `Snapshot`. Startup and session callbacks run in module registration order.

- `OnStart(context, data)` runs after the online table is initialised, including after recovery. The main VM receives `nil`. `Net.GetSession(id)` returns a copy of `{SessionId, PeerAddress}` or `nil`, and `Net.ListSessions()` returns an array of copies.
- `OnConnect(context)` runs when an authenticated session joins the main VM or a session binds to a child. The session is already in the table. The main VM finishes this callback before sending `ready`. Recovery skips this callback for existing connections.
- `OnDisconnect(context, reason)` runs after removal. The reason is the WebSocket close code as text or `"failed"`, `"unbound"` or `"shutdown"`. A process crash cannot run cleanup callbacks.
- `OnTick(context, deltaSeconds)` runs at `TickIntervalMs` (default 50). The host measures elapsed seconds with a monotonic clock, skips missed periods and never overlaps a module's ticks. Modules without this callback have no tick.
- `context:After(ms, callback)` and `context:Every(ms, callback)` return a timer ID for `context:CancelTimer(id)`. Use whole milliseconds from 1 to 2147483647 for all intervals. Up to 4096 timers, including ticks, can be active in a VM. A repeating timer skips missed periods.

Timer callbacks receive a fresh context. Outside session callbacks, RPCs and snapshots, `SessionId` and `PeerAddress` are empty. Capture an ID for `Send` instead of retaining a caller's context. Snapshots cannot send events, schedule timers or modify the runtime.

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

The entry path follows the project entry rules. It must register each listed module (1–128 entries) and receives the optional initial data in `OnStart`. VM IDs use the account name constraints below. `BindSession(id, sessionId?)` and `UnbindSession(id, sessionId?)` default to the caller. Each session can bind to one child. Its selected RPCs and snapshots go directly to that child. Other modules still use the main VM. Child events can only reach that child's sessions.

`context:Post(id, module, data)` queues a control message. The main VM addresses a child by ID, and a child sends to the main VM with `""`. The receiving module handles `OnMessage(context, sourceId, data)`. Successful admission does not confirm processing. For settlement, send the outcome to the main VM, commit it there and confirm it explicitly before calling `context:DestroyVM(id)`. Only the main VM can create, bind, unbind and destroy children or write persistent data.

If a child fails, the host revokes its bindings, clears its channels, fails its calls and sends a child reset to its bound sessions. The main VM receives `OnVMLost(context, id)`. Other rooms keep running.

## Storage services

Project, account and category filesystem names use lowercase hexadecimal UTF-8 encoding to preserve case and avoid reserved filenames and path traversal. Account IDs are supplied by game logic—the server does not generate UUIDs, reserve IDs or authenticate accounts.

Account, category and field names accept 1–64 UTF-8 bytes without control characters, excluding the exact names `.` and `..`; they may contain slashes, whereas project names may not.

Each category is a data-only `.ldata` file with the envelope `{version:1,data:WireValue}` whose root is a table keyed by field name using the [tagged encoding](<#lua-data-and-wire-encoding>) below. The file is never executed as Lua. Existing `.json` category files are not read or converted; there is no compatibility reader or automatic migration.

| `context.Storage` method | Result |
| --- | --- |
| `AccountExists(account)` | Boolean: whether the account directory exists, including an empty directory. |
| `ListAccounts(sampleCount, categoryFilter)` | Array of eligible account names. |
| `ReadField(account, category, field)` | `{found = boolean, value = value}`; missing fields return `found = false` and `value = nil`. |
| `ListFields(account, category, beforeKey, limit)` | `{entries = {{key = key, value = value}, ...}, nextCursor = cursor}`. |
| `WriteField(account, category, field, value)` | `nil`; replaces the field, or deletes it when `value` is `nil`. |
| `WriteBatch(changes)` | `nil` on success. Commit a dense array of field changes together within the project. |

- **Calling and missing data:** Call `context.Storage` methods with `:`. Reads never create accounts; missing accounts or categories yield empty lists or missing-field results, whereas filesystem inspection and corrupt-data errors raise `StorageFailure`.
- **Account listing (`ListAccounts`):** `sampleCount` accepts non-negative signed 64-bit integers (`nil` or `0` returns all matching accounts in ascending UTF-8 byte order; a positive count samples distinct accounts in random order, capped at the eligible count). `categoryFilter` checks for a regular `.ldata` file without validating its contents. There is no cursor—reduce `sampleCount` if the response exceeds the message limit.
- **Field ordering and cursors (`ListFields`):** Fields sort in descending UTF-8 byte order regardless of locale or numeric interpretation. `beforeKey = nil` starts the first page; a supplied key is an exclusive upper bound whether stored or not. `limit` defaults to `50` (range `1–100`). `nextCursor` is the last returned key when more fields follow, or `nil` otherwise (empty ranges return empty `entries` and `nextCursor = nil`).
- **Live pagination (`ListFields`):** Pagination reads live files without a cross-request snapshot. Refresh from the first page to see newer keys above a cursor, and use fixed-width timestamps when byte order should represent time.
- **Writes and atomicity (`WriteField`):** Writes create the account and category as needed; writing `nil` removes the field while keeping the category file and account directory. Same-file updates are serialised and committed atomically via a temporary file, while distinct files update independently.
- Each complete category file is limited to **1 MiB** including encoding and its trailing newline. The server does not make automatic backups. Later Lua errors cannot roll back a completed write. A timeout or lost reply can occur after commit.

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

A batch accepts 1–256 distinct `account`, `category`, `field` combinations across up to 64 category files, with up to 2 MiB of encoded arguments. Omit `value` or supply `nil` to delete a field. The host validates and stages complete files before publishing a commit marker. Each storage read or management query sees either side of the commit. Separate reads can span different commits. After interruption, startup discards uncommitted staging and finishes committed replacements before serving requests. If a committed replacement fails, that project's storage rejects access until recovery succeeds.

### Supplied storage module

The supplied `Modules.Storage` module exposes these snapshot queries:

| `params.query` | Parameters | Snapshot |
| --- | --- | --- |
| `"account_exists"` | `account` | `{exists = boolean}` |
| `"accounts"` | Optional `sampleCount`, `categoryFilter` | `{accounts = {...}}` |
| `"field"` | `account`, `category`, `field` | `{found = boolean, value = value}` |
| `"fields"` | `account`, `category`; optional `beforeKey`, `limit` | `{entries = {...}, nextCursor = cursor}` |

Its `WriteField(account, category, field, value)` RPC applies the configured interval, writes the field and emits `FieldWritten(account, category, field)` to the caller. Custom modules call `context.Storage` directly and implement their own business rules.

### Write rate limits

The configured `ipWriteIntervalSeconds` (default **180 seconds**; see [configuration](<Deployment and Editor Settings.md#configure-the-write-interval>)) applies only to the supplied `Storage.WriteField` RPC and is shared across a project's accounts and categories for the same TCP client IP. IPv4-mapped IPv6 addresses normalise to IPv4, and `X-Forwarded-For` is ignored, so clients behind one NAT or reverse proxy share one allowance while separate projects maintain separate allowances.

Admission starts the interval before storage runs, so a subsequent storage failure consumes it; rejections do not extend the deadline. `RateLimited` includes a positive `retryAfterSeconds` rounded up to whole seconds. Deadlines use a monotonic clock and reset on service restart. Reads, health checks, management and custom RPCs do not consume this allowance, and custom RPCs cannot invoke `AdmitWrite` to use the built-in interval.

## Lua data and wire encoding

Parameters, snapshots, events and stored values accept `nil`, booleans, finite numbers, byte strings and ordinary acyclic tables. Integers preserve the full signed 64-bit range, tables may have mixed or sparse boolean, numeric and string keys, `nil` is valid as a positional argument (representing absence in a table) and empty tables encode as empty tables.

Functions, threads, userdata, metatables, cyclic references and table keys are rejected. Repeated references to an acyclic table encode as independent copies without preserving object identity. These rules exclude Ludork class instances and native containers from network data.

Frames carry UTF-8 JSON with each Lua value encoded as one tagged array:

```text
["nil"]
["bool", true]
["int", "9223372036854775807"]
["float", "1.2345678901234567"]
["string", "Ynl0ZXM="]
["table", [[WireKey, WireValue], ...]]
```

Integers use exact decimal text, floats use round-tripping finite double-precision decimal text and strings encode arbitrary bytes as canonical Base64. `WireKey` accepts only boolean, integer, float or string forms; duplicate equivalent keys (such as integer `1` and float `1.0`) are invalid, and table entries with `nil` values are omitted.

Messages are limited to **2 MiB**, with at most **64 nesting levels** and **65,536 value nodes**. RPC and event argument arrays preserve every `nil` position. Limits apply to the encoded frame, including Base64 and structural overhead.

## WebSocket messages

Connect to `ws://host:6666/<URL-encoded-project>/api/v1/net`, or `ws://host:6666/api/v1/net` for a [bound project domain](<Deployment and Editor Settings.md#bind-a-project-domain>). Browser HTTPS endpoints use WSS through their TLS proxy. Credentials never appear in URLs, and binary frames and message compression are not used.

Send `{"type":"auth","key":"<project-key>"}` as the first message; the server replies with `{"type":"ready","version":1}` before any application frames. Authentication has a 10-second deadline—failure closes the connection with code `4401`, and the client stops reconnecting for that session.

Only the editor's [local server](<Deployment and Editor Settings.md#configure-the-development-client>) expects `{"type":"auth","key":""}` (the auth frame and empty `key` string are still mandatory); deployed services reject empty keys.

```text
snapshot: {type:"snapshot", id:"1", module:"Profile", params:WireValue}
RPC:      {type:"rpc", id:"2", module:"Profile", name:"SetName", args:[WireValue,...]}
success:  {type:"result", id:"1", ok:true, data:WireValue}
RPC ack:  {type:"result", id:"2", ok:true}
failure:  {type:"result", id:"2", ok:false, code:"InvalidArgument", message:"..."}
event:    {type:"event", module:"Profile", event:"NameChanged", args:[WireValue,...]}
```

Request IDs consist of 1–128 ASCII letters, digits, dots, underscores or hyphens and must be unique among pending requests on a connection (a duplicate pending ID closes the connection). Rate-limit failures may include `retryAfterSeconds`. RPC acknowledgements confirm execution without a business return value, and server events follow the successful acknowledgement.

- A connection can have 256 outstanding requests and 8 MiB of request data. Its outgoing buffer is limited to 8 MiB. The server closes slow connections and uses ping/pong to detect dead peers. Project and handler budgets are [configurable](<Deployment and Editor Settings.md#configure-runtime-limits>).
- Each multicast or channel publication counts as one event. Per VM, queued deliveries are limited to 65,536 recipients across events and 64 MiB after fan-out. One commit can visit at most 262,144 candidate recipients before deduplication. Exceeding a delivery budget fails the call with `RateLimited`.

A `reset` is an independent control frame. A project reset has an empty module list. A child reset uses `"scope":"child"` and lists its routed modules. Echo the opaque token in `reset_ack` before resuming affected requests. The server closes the socket if no matching acknowledgement arrives within 10 seconds. The [native client handles this automatically](<Native Client API.md#handle-a-server-reset>).

```text
server → client  {"type":"reset","scope":"project","token":"<uuid>","modules":[]}
client → server  {"type":"reset_ack","token":"<uuid>"}
```

## HTTP health and read-only management

The HTTP API base is `http://host:6666/<project>/api/v1` (or `http://host:6666/api/v1` for a bound project domain). `GET /health` requires no key and returns `{"service":"LudorkServer","project":"MyGame"}`: a URL naming a project requires that exact project, whereas a project-less URL accepts any non-empty project name.

Data queries and writes use WebSocket module APIs; there are no account/field REST or write-token endpoints.

In deployed services, `GET /health` permits cross-origin browser requests via `Access-Control-Allow-Origin: *` (browser clients omit credentials); local mode omits CORS and restricts browser requests to the local service. This cross-origin permission applies only to the public health route.

Management routes live under `/admin`. The production Node.js service on port `3333` serves the built website and proxies same-origin API requests to port `6666`; the backend enforces authentication and does not enable CORS for management.

During local Play, submit `{"key":"","password":""}` with `X-Ludork-Admin: 1` and retain the session cookie; a deployed service requires non-empty values for both credentials.

| Method and path below `/admin` | Requirement | Success body |
| --- | --- | --- |
| `POST /login` | JSON `{"key":"...","password":"..."}` and `X-Ludork-Admin: 1` | `{"project":"MyGame"}`, plus session cookie. |
| `GET /session` | Session cookie | `{"project":"MyGame"}` |
| `POST /logout` | Session cookie and `X-Ludork-Admin: 1` | `{}`, clears the cookie. |
| `GET /status` | Session cookie | Project runtime overview (`project`, `localMode`, `uptimeSeconds`, `lua`, `network`, `policy` and `storage` summary). |
| `GET /accounts` | Session cookie; optional `?category=<name>` | `{"accounts":["player-1"]}` (filtered to accounts containing `<name>.ldata` when `category` is supplied). |
| `GET /accounts/:account/categories` | Session cookie | `{"categories":["profile"]}` |
| `GET /accounts/:account/categories/:category` | Session cookie | `{value:WireValue, sizeBytes:number, updatedAt:string}` for the category table and file metadata. |
| `GET /search` | Session cookie; optional `q`, `account`, `category`, `field`, `type` and `limit` (`1–200`, default `50`) | Bounded cross-account matches (`matches`, `scannedAccounts`, `scannedFiles`, `skippedFiles`, `truncated`); caps scans at 500 files and 1.5 seconds. |

Encode each path parameter as one URL segment. Sessions are project-bound, expire after eight hours and are invalidated by logout or backend restart; cookies are `HttpOnly`, `SameSite=Strict` and scoped to the project's management API.

Responses set `Cache-Control: no-store`, and the frontend never stores credentials in browser storage (only non-sensitive UI preferences such as theme mode). There is no management write or delete API; the viewer renders exact integers, typed keys and escaped byte strings.

Non-2xx HTTP responses include `code`, `message` and optional `retryAfterSeconds`. Common statuses are `400` (`InvalidArgument`), `401`/`403` (`AuthenticationFailed`), `404` (`InvalidArgument` for missing resources), `429` (`RateLimited`, also setting `Retry-After`) and `500` (`StorageFailure` or `ServerFailure`). WebSocket invocation failures use result frames rather than HTTP status codes.

HTTP and WebSocket traffic are unencrypted, and a shared key grants access to the project's registered modules. Review the [deployment trust boundary](<Deployment and Editor Settings.md#management-and-operational-limits>) before exposing the service.
