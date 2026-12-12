# Ludork Server

Ludork's optional Node.js 24+ server runs project logic in Lua 5.4 through the pinned Wasmoon runtime. Node owns connections, credentials, storage and process supervision. Lua modules own snapshots, RPC handlers and online notifications. Each project has one authoritative Lua process. Project logic can create independent child VMs for busy rooms.

## Run a project locally

Install Node.js 24 or newer with npm and select **Include Server** when creating a C++ Source project. Write server gameplay logic in `Server/lua/templates/Main.lua` and place project modules beside it. With **Run Local Server** checked, Play installs locked dependencies on first use or when they change, rebuilds modified server sources and waits until the Lua entry, backend and management website are ready before launching the game (the first install requires access to the locked npm packages). Stopping Play stops the local server; restart Play to load script changes.

The editor runs `node tools/project.mjs local MyGame` inside `Server/`, substituting the project directory name for `MyGame`. The command writes `LUDORK_SERVER_READY` to standard output once both services are listening, and closing standard input stops the session. Local mode binds only to `127.0.0.1` and stores test data under `Server/data/`: open `http://127.0.0.1:3333/MyGame/` and submit both fields empty, while the native client connects to port `6666` with an empty key. Because other local processes can reach this test instance, never use production data here.

## Deploy

Choose the **Server** packaging target in the editor. The project name determines both the access path and the archive filename; supply a non-empty project key and management password. The resulting archive contains the compiled service, current project Lua modules and credential hashes. Extract it into a separate deployment directory on a host with **Node.js 24 or newer and npm**. For a project named `MyGame` at version `1.0.0`, run:

```sh
tar -xzf MyGame-Server-1.0.0.tar.gz
cd LudorkServer
npm ci --omit=dev
sh start.sh
```

On Windows, use Command Prompt:

```bat
npm ci --omit=dev
start.bat
```

For an unconfigured build from source, or to add a project or rotate credentials, run `sh deploy.sh MyGame 'project-key' 'management-password'` or `deploy.bat MyGame "project-key" "management-password"` before starting. Quote arguments for your shell, particularly `$`, `%`, `!`, `&` and quote characters. Deployment arguments can remain in shell history and process listings. Do not put production credentials in source-controlled scripts.

The deploy script runs `npm ci --omit=dev`, saves credential hashes in `config/projects.json` and creates a project Lua entry. The package already contains compiled backend JavaScript, built frontend assets and `start.sh` / `start.bat`, and Wasmoon ships its Lua VM as WebAssembly (no system Lua installation or native compiler is required). The start script supervises the backend and production management server together: `Ctrl+C` stops both, a failed service process stops the other, and occupied ports cause startup to fail.

| Purpose | Address |
| --- | --- |
| Read-only management website | `http://IP:3333/MyGame/` |
| Ludork client server URL | `http://IP:6666/MyGame` |
| Client WebSocket endpoint | `ws://IP:6666/MyGame/api/v1/net` |

To give a project its own domain, add its exact hostnames to that project's `hosts` list in `config/projects.json`, for example `"hosts": ["mygame.example.com"]`, and restart. Hostnames are lowercase, without scheme or port, and each belongs to at most one project. Requests for a listed hostname can then omit the project path: the client server URL becomes `http://mygame.example.com:6666`, and `/api/v1/...`, including the `/api/v1/net` WebSocket endpoint, is served as `/MyGame/api/v1/...`. Project paths keep working on every host. The management website accepts listed hostnames but still uses `/<project>/`.

For another management domain, set `LUDORK_ALLOWED_HOSTS=games.example.com` before starting. Multiple exact hostnames are comma-separated, without scheme or port. IP addresses, `localhost` and names ending in `.localhost` work directly. Both services listen on all interfaces; deployment does not configure a firewall, TLS, system service or automatic startup.

Deploy another project to add it to the same instance. Redeployment rotates that project's credentials while preserving data, Lua source, `luaEntry`, `ipWriteIntervalSeconds`, `hosts` and `runtime`. Deploy projects sequentially and stop the service while reinstalling dependencies. Restart to apply configuration or Lua source changes.

Project names support 1–64 UTF-8 bytes, excluding control characters, slash, backslash, and the exact names `.` and `..`. Keys use 1–4096 visible ASCII characters without spaces. Passwords support 1–4096 UTF-8 bytes without control characters. There are no default credentials.

## Build from source

The release archive `LudorkServer-<version>.tar.gz` contains the editable source template. Extract it and run the npm commands below inside `LudorkServer/`, or build the repository's `Server/` directory:

```sh
git clone https://github.com/JasonLeon01/Ludork.git
cd Ludork/Server
npm ci
npm run build
```

The fixed output is `dist/LudorkServer/`. Copy that directory to a separate deployment location, then run its deploy and start scripts as described above. Source checkout deploy/start commands reject direct execution. The build includes `lua/templates/` but excludes private deployment settings and data. If the output directory already contains `config/`, `data/`, `projects/` or `logs/`, the build refuses to replace it. Move the deployed instance outside `dist` before building again.

The build compiles TypeScript, bundles React with Vite, copies Lua runtime files and declarations, and writes a production-only package manifest and lockfile. The deployable directory contains no TypeScript/TSX sources, development dependencies, `node_modules`, or private deployment data. Run `npm run typecheck` and `npm run lint` when changing source. Lua declarations and the standalone EmmyLua workspace describe the server-only language surface.

## Project Lua logic

Deployment creates `projects/<hex-project-name>/Main.lua`. The directory name is the lowercase hexadecimal encoding of the project's UTF-8 bytes; deployment prints the exact path. This private directory is ignored by Git. The per-project `luaEntry` configuration defaults to `Main.lua` and can select another relative `.lua` path within this directory. Redeployment never overwrites an existing entry.

The initial entry registers the supplied storage module:

```lua
local Net = require("Framework.Net")
local Storage = require("Modules.Storage")

Net.RegisterModule("Storage", Storage)
```

Put a custom module in the project directory and register it from the entry. Framework modules are loaded from `lua/`; project modules are loaded from the project's own directory. Declaration files and `stub` directories are excluded from the runtime. Server source is never sent to clients. Server logic uses ordinary Lua 5.4; the client's engine-specific Lua classes and native modules are unavailable here.

For example, a project `Profile.lua` can return:

```lua
local Profile = {Rpc = {}}

function Profile.Snapshot(context, params)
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

Register it with `Net.RegisterModule("Profile", require("Profile"))`. Module, RPC and event names are case-sensitive and contain 1–128 ASCII letters, digits, dots, underscores or hyphens. Duplicate module registration fails project initialisation. Only functions explicitly placed in `Rpc` are remotely callable.

`Snapshot(context, params)` receives the client's pure Lua parameter value and must return an ordinary table. Snapshot storage access is read-only. Every fetch executes this function again. The server does not retain proxy objects or automatically replicate changes.

`Rpc.FunctionName(context, ...)` receives positional arguments, including nil gaps and trailing nil values. RPCs are void: returned values are discarded. Host storage operations suspend the current Lua coroutine until Node finishes the operation, so the Lua code can use normal sequential calls. Do not retain a context or use its services after its handler finishes. Calls from one connection execute in send order. Other connections and timers can run while a coroutine waits. A module's Lua state is shared within that VM.

Use `context:WithLocks(keys, callback)` around a read, decision and write when concurrent handlers can update the same state. Pass 1–64 business keys. Acquire all required keys in one call. The VM holds them across I/O and releases them on return, error or cancellation once outstanding operations finish. Nested acquisition is rejected.

The host supplies these context members:

| Member | Meaning |
| --- | --- |
| `ProjectName`, `ModuleName` | Current project and registered module |
| `VMId` | Empty string for the main VM or the child ID |
| `SessionId` | Opaque ID of the current online connection |
| `PeerAddress` | Actual TCP peer address; forwarded headers are ignored |
| `Storage` | Storage services restricted to the current project |
| `Notify(event, ...)` | Queue an event for the current connection |
| `Send(sessionId, event, ...)` | Queue an event for a visible session. An empty ID is invalid |
| `Broadcast(event, ...)` | Send to the whole project from the main VM, or to bound sessions from a child |
| `Multicast(ids, event, ...)` | Send once to each visible session in a list |
| `JoinChannel(name, sessionId?)`, `LeaveChannel(name, sessionId?)` | Change channel membership, defaulting to the caller |
| `Publish(name, event, ...)`, `PublishMany(names, event, ...)` | Send to a channel or a union of channels, deduplicating recipients |
| `AdmitWrite(account, category, field)` | Apply the configured interval inside the supplied `Storage.WriteField` RPC |

Call context methods with `:`. Notifications use the current module name and are flushed only after the handler succeeds. Channel changes and delivery targets are resolved in call order. Failed handlers discard queued events and membership changes. Lua mutations and completed host operations remain in effect. Channels are local to one VM and unbinding or disconnecting removes membership. Events are online-only: disconnected clients receive no backlog and reconnecting does not replay events. Receiving an event does not update any client proxy; client business code decides whether to fetch or sync.

An ordinary Lua error fails that call with `ServerFailure`. A business handler can raise `{code = "InvalidArgument", message = "..."}` for a rejected argument. Host storage and rate errors preserve their stable codes. An interruptible timeout fails the individual call. A crash, unresponsive VM or memory failure triggers the [reset protocol](#network-protocol). Pending RPCs are never replayed. Other projects, HTTP health checks and management remain available. A project whose entry fails to load rejects requests until its source is fixed and the service restarted.

### Lifecycle, timers and rooms

Add optional callbacks to the same definition as `Rpc`. The framework maintains a session table for each VM. `Net.GetSession(id)` returns a copy of the visible `{SessionId, PeerAddress}` record or nil. `Net.ListSessions()` returns an array of copies.

- `OnStart(context, data)` runs after initialising the session table. The main VM receives nil.
- `OnConnect(context)` runs after authentication or child binding. `OnDisconnect(context, reason)` runs after removal. Recovery restores records without repeating connection callbacks.
- `OnTick(context, deltaSeconds)` runs every `TickIntervalMs` (default 50 ms) and receives actual monotonic elapsed time. Each module skips missed periods rather than overlapping ticks.
- `context:After(ms, callback)` and `context:Every(ms, callback)` return an ID for `context:CancelTimer(id)`. A callback receives a fresh context without a calling session. Capture a session ID if needed.
- Snapshots cannot change storage or runtime state or send notifications. Server scripts cannot load native libraries or use `io`, `os`, `debug`, `load`, `loadfile` or `dofile`.

For a room in the current VM, require `Framework.Room` and call `Room.New(channel)`. The optional `Framework.AOI` module provides `AOI.New(cellSize)`. Update the grid with `grid:Update(sessionId, mapId, x, y)` to obtain the arrays of entering and leaving neighbours. `grid:Nearby(sessionId)` selects other sessions in the same map's 3×3 neighbourhood for multicast. Clean up both Lua containers on disconnect.

To use a separate CPU core, the main VM calls `context:CreateVM(id, entry, modules, data)`, then `context:BindSession(id, sessionId)`. The entry is project-relative and registers the listed modules. The host routes those modules directly to the child over the original WebSocket. Each connection binds to at most one child. All other modules still run on the main VM.

`context:Post(id, module, data)` queues a message for `OnMessage(context, sourceId, data)`. Use the empty string for the main VM. Send settlement results there because child VMs cannot persist writes. Await explicit business confirmation before `context:UnbindSession(id, sessionId)` and `context:DestroyVM(id)`. Unexpected child loss calls `OnVMLost(context, id)` in the main VM.

## Client snapshots and RPC

Use **Run Local Server** for Play in a C++ Source project that includes the server. When packaging the client, enable the server connection and use the deployed URL and matching project key. Lua never supplies the URL or project key. Standalone projects do not expose server configuration.

The client Net module fetches a new Lua proxy for each `Net.GetProxy(moduleName, params, callback)` request. Its authored getter methods read the local snapshot. `proxy:Sync(callback)` fetches the same module and captured parameters again, replacing that object's snapshot only on success. Separate proxy instances remain independent. No getter performs network I/O, and neither RPC completion nor events implicitly refresh a snapshot.

The client's network-module handle calls `CallRpcFunction("FunctionName", ...)`. RPCs have no business return value. Errors are reported through the client's networking error path; server notifications are subscribed through the client event API. The engine documentation owns the complete client signatures and lifecycle.

## Storage and supplied module

Each account/category file is a versioned, data-only `.ldata` document. Its root is a dictionary of field names to Lua values. The file contains the same tagged value encoding used on the wire; it is never executed as Lua source. Old `.json` files are not read, converted or deleted. This development-time format change has no compatibility reader or automatic migration.

Account, category and field names support 1–64 UTF-8 bytes without control characters; the exact names `.` and `..` are invalid. Encoded filenames preserve case and cannot escape the data directory. Account IDs are supplied by game logic; the service does not generate or authenticate them.

| Lua storage method | Result |
| --- | --- |
| `context.Storage:AccountExists(account)` | Boolean; reads do not create accounts |
| `context.Storage:ListAccounts(sampleCount, categoryFilter)` | Array of account names |
| `context.Storage:ReadField(account, category, field)` | `{found = boolean, value = value}`; missing values are nil |
| `context.Storage:ListFields(account, category, beforeKey, limit)` | `{entries = {{key = key, value = value}, ...}, nextCursor = cursor}` |
| `context.Storage:WriteField(account, category, field, value)` | No return value; nil removes the field |

Missing accounts/categories produce empty lists or `found = false`. `sampleCount` is a nonnegative signed 64-bit integer: nil or zero lists every matching account in ascending UTF-8 byte order; a positive value samples unique accounts. A category filter checks for that category's `.ldata` file before sampling. `beforeKey` is an exclusive upper bound for descending UTF-8 field order. Nil starts the first page. `limit` defaults to 50 and accepts 1–100. `nextCursor` is nil when no more matching fields remain. Pagination observes current files, without a snapshot across requests.

The supplied `Storage` module's snapshot parameters are:

| `params.query` | Other parameter fields | Snapshot |
| --- | --- | --- |
| `account_exists` | `account` | `{exists = boolean}` |
| `accounts` | Optional `sampleCount`, `categoryFilter` | `{accounts = {...}}` |
| `field` | `account`, `category`, `field` | `{found = boolean, value = value}` |
| `fields` | `account`, `category`; optional `beforeKey`, `limit` | `{entries = {...}, nextCursor = cursor}` |

Its `WriteField(account, category, field, value)` RPC replaces the old token/PUT flow. On success it notifies the caller with `FieldWritten(account, category, field)`. There is no write-token API. A nil value deletes the field but does not delete the category file or account directory.

The project setting `ipWriteIntervalSeconds` applies only to this supplied `Storage.WriteField` RPC. It defaults to 180; zero disables it. The value must be a nonnegative safe integer. The first admitted attempt starts the interval before storage; storage failure still consumes it. Rejection returns `RateLimited` with positive `retryAfterSeconds` and does not extend the interval. Limits are isolated by project, normalise IPv4-mapped IPv6, use a monotonic clock and reset on service restart. Clients behind a common NAT or reverse proxy share its peer-IP interval. Custom RPCs are responsible for their own business rules and do not inherit this interval.

Writes create account/category storage as needed. Same-file updates are serialised and use atomic temporary-file replacement. Different files can update concurrently. Each category is limited to 1 MiB including encoding. For atomic multi-file updates from the main VM, use `context.Storage:WriteBatch(changes)` with a dense array of `{account, category, field, value}` records. Omitting the value deletes the field. A single project batch accepts 1–256 distinct targets, at most 64 files and 2 MiB of encoded arguments. Individual reads and management queries cannot see partial publication. The service stages complete files and publishes a durable marker. Startup finishes committed replacements and discards uncommitted staging. Keep pending `.batch-*` directories with the data when backing up a stopped service. A failure after the marker blocks access to that project's storage until recovery succeeds.

There are no automatic backups or rollback of earlier writes when a later Lua statement fails. A timeout or disconnect can occur after a write committed; do not automatically retry an RPC with an unknown outcome. Fetch a new snapshot and let business logic decide the next action.

## Network protocol

Connect to `/<URL-encoded-project>/api/v1/net` using a standard WebSocket and send `{"type":"auth","key":"<project-key>"}` as the first UTF-8 JSON text frame. The server replies with `{"type":"ready","version":1}` only after authentication succeeds. Send no snapshots or RPCs before that reply. Missing, invalid or timed-out authentication closes the connection with code `4401`; the first frame must arrive within 10 seconds. Unauthenticated connections receive no project notifications. The former `X-Ludork-Key` upgrade header is not accepted as authentication. Keep the key out of URLs and logs.

```text
snapshot: {type:"snapshot", id:"1", module:"Profile", params:WireValue}
RPC:      {type:"rpc", id:"2", module:"Profile", name:"SetName", args:[WireValue,...]}
success:  {type:"result", id:"1", ok:true, data:WireValue}
RPC ack:  {type:"result", id:"2", ok:true}
failure:  {type:"result", id:"2", ok:false, code:"InvalidArgument", message:"..."}
event:    {type:"event", module:"Profile", event:"NameChanged", args:[WireValue,...]}
```

A main VM failure clears all channels and child VMs. The server keeps authenticated connections and rebuilds their basic session records. A child failure clears only that VM and its bindings. The server sends an independent reset control frame after project recovery or to affected sessions after child loss.

```text
server → client  {"type":"reset","scope":"project","token":"<uuid>","modules":[]}
client → server  {"type":"reset_ack","token":"<uuid>"}
```

A child reset uses `"scope":"child"` and lists the routed modules. Echo the token within 10 seconds to resume affected requests. The native client acknowledges automatically and retains subscriptions. `Global.Net.SubscribeReset(handler)` receives `{scope, modules}` on the logic thread. Rejoin channels or fetch snapshots explicitly. Remove the listener with `Global.Net.UnsubscribeReset(token)`. Deploy the matching client and server together. A Node.js restart still drops connections.

IDs must be unique among pending requests on a connection. A rate failure also includes `retryAfterSeconds`. RPC acknowledgements report transport/execution success without a function return value. The only unauthenticated client HTTP endpoint is `GET /<project>/api/v1/health`, returning `{"service":"LudorkServer","project":"..."}`. In production, that response permits cross-origin requests with `Access-Control-Allow-Origin: *` (browser clients omit credentials); local mode omits CORS and restricts browser requests to the local service. Management endpoints do not enable cross-origin access.

`WireValue` is one of:

```text
["nil"]
["bool", true]
["int", "9223372036854775807"]
["float", "1.2345678901234567"]
["string", "Ynl0ZXM="]
["table", [[WireKey, WireValue], ...]]
```

Integers are exact signed 64-bit decimal strings. Floats are finite double-precision numbers encoded as round-trip decimal strings. Strings contain arbitrary bytes encoded as canonical base64. Tables can have mixed or sparse boolean, numeric and string keys. Nil is supported as a parameter or value, but a table entry with nil means absence and is not encoded. Equivalent keys such as integer `1` and float `1.0` cannot occur twice. Metatables, cycles, table keys, functions, threads and userdata are rejected. Repeated acyclic tables are copied; object identity is not preserved.

Messages are limited to 2 MiB, data to 64 levels of nesting and 65,536 value nodes. Each connection allows 256 outstanding requests and 8 MiB each of incoming and outgoing data. Each invocation has a 10-second overall deadline including queue time, and a 500 ms cumulative synchronous execution budget. Slow connections are closed. WebSocket ping/pong checks remove dead connections.

Set project limits under `runtime` in the project object in `config/projects.json` and restart. For local Play the same JSON object can be supplied in `LUDORK_LOCAL_RUNTIME`. Defaults are shown below.

```json
{
  "maxRequests": 4096,
  "maxRequestBytes": 33554432,
  "maxInFlight": 64,
  "mainMemoryMiB": 128,
  "childMemoryMiB": 64,
  "maxChildren": 4,
  "maxEvents": 1024,
  "maxEventBytes": 8388608
}
```

Project request budgets count queued and active work. Concurrency is per VM. Logical event budgets apply to each invocation, including channel operations. A multicast counts once. Pending deliveries in one VM are bounded at 65,536 recipients and 64 MiB after fan-out. A single commit examines at most 262,144 candidates. Split large updates by interest group and batch related state in one event.

Stable server failures include `InvalidArgument`, `AuthenticationFailed`, `RateLimited`, `StorageFailure`, `ServerFailure` and `Timeout`. Clients additionally distinguish local disabled, connectivity and malformed-response failures. Use codes rather than message wording.

## Read-only management and operations

Open `http://host:3333/<project>/` and supply the project key and management password. Password hashes use scrypt with a per-project random salt. The project-specific HttpOnly, SameSite=Strict cookie lasts eight hours; restarting invalidates sessions. Login/logout require a custom header, and the server does not enable CORS.

The viewer provides a project runtime overview (VM state, memory, child count, tick delay, active calls, host waits, queue usage, rejections, timeouts, channels, uptime, online sessions, write policy and categories), an account/category inspector with category filtering, in-file key/value/type filters, formatted read-only Lua export and `.ldata` size/timestamp metadata, plus a bounded cross-account query workbench. It displays typed Lua values, including exact integers and escaped byte strings, and has no editing or deletion UI. The production management server serves only the built page and frontend assets, and proxies project API requests to the backend. Project logic, data, configuration and backend files are not served. Management data endpoints require the project's session.

This service retains shared project-key authentication. Account IDs are storage namespaces, not authenticated identities. An extracted client key can access that project's registered network modules. The service itself listens over HTTP/WebSocket; use the intended network boundary or a separately managed TLS proxy. A WebGL client accepts an HTTP or HTTPS server URL and derives the corresponding WS or WSS endpoint. Games served over HTTPS require HTTPS/WSS endpoints; configure the proxy to forward WebSocket upgrades and the health route. Native clients currently use HTTP/WS. This service does not configure TLS infrastructure.

```text
backend/                   Compiled JavaScript networking and host services
lua/                       Lua framework, supplied modules and entry template
frontend/                  Built management page and static assets
projects/<project-hex>/     Private project Lua source (ignored)
config/projects.json       Project settings and credential hashes (ignored)
data/<project>/<account>/  Encoded category .ldata files (ignored)
data/.server.lock          Single-backend lock (ignored)
start.sh / start.bat       Packaged service launchers
```

Back up private project logic, configuration and data through your operational process. Restrict filesystem access to the service administrator. The instance lock detects a live recorded PID without killing it; an exited process's stale lock can be recovered. For malformed locks or reused PIDs, confirm no backend is running before manually removing the lock.

Project archives contain project Lua source and credential hashes, so keep them private. They exclude local test data and installed dependencies, and their runtime package manifest and lockfile install only the required production dependencies.

Copyright and licence texts for Wasmoon, its embedded Lua runtime, ws and the bundled React components are included in [Third-party notices](third-party/README.md).
