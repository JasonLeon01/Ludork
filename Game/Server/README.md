# Ludork Server

Ludork's optional Node.js 24+ server runs project logic in Lua 5.4 through the pinned Wasmoon runtime. Node owns connections, credentials, storage and process supervision. Project Lua defines authentication, snapshots, RPCs, one-way messages and online events. Each project has one authoritative Lua process. Project logic can create independent child VMs for busy rooms.

## Run a project locally

Install Node.js 24 or newer with npm and select **Include Server** when creating a C++ Source project. Write server gameplay logic in `Server/lua/Main.lua` and place project modules beside it. With **Run Local Server** checked, Play installs locked dependencies on first use or when they change, rebuilds modified server sources and waits until the Lua entry, backend and management website are ready before launching the game (the first install requires access to the locked npm packages). Stopping Play stops the local server; restart Play to load script changes.

The editor runs `node tools/project.mjs local MyGame` inside `Server/`, substituting the project directory name for `MyGame`. The command writes `LUDORK_SERVER_READY` to standard output once both services are listening, and closing standard input stops the session. Local mode binds only to `127.0.0.1` and stores test data under `Server/data/`: open `http://127.0.0.1:3333/` and submit both fields empty, while the native client connects to `http://127.0.0.1:6666` with an empty key. Because other local processes can reach this test instance, never use production data here.

## Shared Lua and gameplay templates

Place portable Lua 5.4 modules in the game's `Scripts/Common/`. For example, both sides load `Scripts/Common/Enums/NetRpc.lua` with `require("Common.Enums.NetRpc")`. Restart Play after changing scripts, and keep credentials and server-only logic out of `Common` because it ships to players.

Both C++ Source templates contain the directory symlink `Server/lua/Common` → `../../Scripts/Common`. Use tools that preserve directory symlinks when copying or extracting the project. Moving or renaming the whole project keeps it valid. On Windows, Git needs `core.symlinks=true` and permission to create symbolic links.

The build checks the link and copies ordinary `.lua` files into `lua/Common/` for deployment. It skips `*.d.lua` declarations and rejects symbolic links inside `Scripts/Common/`.

The Empty template registers no remote modules, whereas Magic Tower and Bullet Hell add guest login and a top-ten leaderboard when created with **Include Server**. On first use, the samples create a random guest identity and save its credentials to `Guest.json` in the application's user data directory, outside save slots; the server stores only a hash of the login token. Reconnecting signs in again without replaying a score submission. Each account retains its highest submitted HP or final score, and the samples trust client-reported scores.

## Deploy

Choose **Server** in the editor's packaging dialog. Supply the project name, project key and management password. Set **Game port** and **Management port** to distinct integers from 1 to 65535. The editor suggests 6666 and 3333. The project name identifies stored data, private Lua scripts and the archive. URLs contain only the scheme, host and optional port.

Deploy each project in a separate directory with its own process and data. On a shared machine, use two free ports per instance. For example, keep one project on 6666 and 3333 and package a second on 7100 and 7101. The archive contains the compiled service, project Lua modules, port numbers and credential hashes. On a host with **Node.js 24 or newer and npm**, start `MyGame` version `1.0.0` as follows.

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

For a build from source, initialise the deployment with `sh deploy.sh MyGame 'project-key' 'management-password' 7100 7101` or `deploy.bat MyGame "project-key" "management-password" 7100 7101`. The game port comes first. These commands can also rotate credentials or change ports for the same project. Stop the service first. Quote arguments for your shell and be aware that command history and process listings can contain credentials.

The deploy script runs `npm ci --omit=dev`, saves credential hashes in `config/project.json` and copies the Lua template modules into the project without overwriting existing scripts. The package already contains compiled backend JavaScript, built frontend assets and `start.sh` / `start.bat`, and Wasmoon ships its Lua VM as WebAssembly (no system Lua installation or native compiler is required). The start script supervises the backend and production management server together: `Ctrl+C` stops both, a failed service process stops the other, and occupied ports cause startup to fail.

| Purpose | Address |
| --- | --- |
| Read-only management website | `http://IP:7101/` |
| Ludork client server URL | `http://IP:7100` |
| Client WebSocket endpoint | `ws://IP:7100/api/v1/net` |

The table uses the example ports above. The single-project file `config/project.json` stores `project`, `gamePort`, `managementPort` and the deployment settings. Reconfiguring the same instance preserves data, private scripts, `luaEntry`, `trustedProxies` and `runtime`. Restart to apply changes. Keep the project name unchanged to continue using its data directory.

For a public client URL such as `https://game.example.com`, route `/api/v1/health` and the WebSocket upgrade at `/api/v1/net` to the project's game port without rewriting the paths. Open the dashboard at the root of the management port. For management access by domain, set `LUDORK_ALLOWED_HOSTS` to a comma-separated list of exact hostnames without schemes or ports. IP addresses, `localhost` and names ending in `.localhost` work directly. Both deployed services listen on all interfaces. Configure network access, TLS and automatic startup on the host.

Project names support 1–64 UTF-8 bytes, excluding control characters, slash, backslash, and the exact names `.` and `..`. Keys use 1–4096 visible ASCII characters without spaces. Passwords support 1–4096 UTF-8 bytes without control characters. There are no default credentials.

## Build from source

Both C++ Source templates include the editable server. Select **Include Server** when creating the project to keep it. Run the npm commands below in the project’s `Server/` directory. To build the base server from a fresh engine checkout, use the following commands.

```sh
git clone -c core.symlinks=true https://github.com/JasonLeon01/Ludork.git
cd Ludork/Game/Server
npm ci
npm run build
```

The fixed output is `dist/LudorkServer/`. Copy that directory to a separate deployment location, then run its deploy and start scripts as described above. Source checkout deploy/start commands reject direct execution. The build includes `lua/Main.lua` and project modules alongside the framework and shared code. It excludes private deployment settings and data. If the output directory already contains `config/`, `data/`, `projects/` or `logs/`, the build refuses to replace it. Move the deployed instance outside `dist` before building again.

The build compiles TypeScript, bundles React with Vite, copies Lua runtime files and declarations, and writes a production-only package manifest and lockfile. The deployable directory contains no TypeScript/TSX sources, development dependencies, `node_modules`, or private deployment data. Run `npm run typecheck` and `npm run lint` when changing source. Lua declarations and the standalone EmmyLua workspace describe the server-only language surface.

## Project Lua logic

Deployment creates `projects/<hex-project-name>/Main.lua`. The directory name is the lowercase hexadecimal encoding of the project's UTF-8 bytes; deployment prints the exact path. This private directory is ignored by Git. The per-project `luaEntry` configuration defaults to `Main.lua` and can select another relative `.lua` path within this directory. Redeployment never overwrites an existing entry.

The Empty entry simply loads `require("Framework.Net")`. It starts with no remotely accessible modules. Store your own modules next to the entry. The server reserves `lua/Framework/` and `lua/Common/` for the server framework and code shared with the game. Deployment copies project scripts into the private project directory, skipping those two directories, `stub/` and `*.d.lua` declarations. Server Lua uses ordinary Lua 5.4 without the client engine globals.

Register each module explicitly in your entry. For example, this profile module uses the connection's verified identity.

```lua
local Net = require("Framework.Net")
local Profile = {Rpc = {}, Send = {}}

function Profile.Snapshot(context)
    local name = context.Storage:ReadField(context.AccountId, "profile", "name")
    return {name = name.value or "New player"}
end

function Profile.Rpc.SetName(context, name)
    if type(name) ~= "string" or #name > 80 then
        error({code = "InvalidArgument", message = "Name must be at most 80 bytes."})
    end
    context.Storage:WriteField(context.AccountId, "profile", "name", name)
    return name
end

function Profile.Send.Ping(context, nonce)
    context:Notify("Pong", nonce)
end

Net.RegisterModule("Profile", Profile)
```

Module and handler names are case-sensitive, with 1–128 ASCII letters, digits, dots, underscores or hyphens. Duplicate registration fails startup. The host dispatches only the named handlers of the matching kind. The same connection executes in order. Other connections and timers can run while a coroutine waits for a host operation. Keep contexts local to their handler.

### Player identity

A project key admits a connection. A new connection has no `AccountId`. Remote access to a module requires a binding unless the definition explicitly sets `AllowAnonymous = true` for **all** its remote handlers. Put your login endpoint in a separate public module. Verify the supplied credential in project logic before calling `context:BindAccount(accountId)` in a main VM RPC. The binding takes effect immediately, persists through VM reset and cannot be replaced with another identity. Actual disconnection removes it. Decide in Lua whether to allow simultaneous logins.

Use `context.AccountId` for the verified owner. Project logic authorises any cross-account operation. `context.Crypto` provides `RandomBytes(length)`, `PasswordHash(password)`, `PasswordVerify(password, hash)`, `TimingSafeEqual(left, right)` and `HmacSha256(keyName, message)`. Passwords and random byte requests support 1–4096 bytes. The host uses salted asynchronous scrypt, caps concurrent password operations and rate-limits attempts per project and client address.

For HMAC, set `LUDORK_SERVER_HMAC_<PROJECT_HEX>_<NAME>` in the server environment. Encode the project's UTF-8 bytes in uppercase hexadecimal, use a 1–64 character uppercase ASCII name starting with a letter and containing only letters, digits and underscores, and supply 32–64 key bytes as hex. Lua receives the raw 32-byte MAC. Keep the key out of project files and logs.

`context.PeerAddress` is the TCP peer. `context.ClientAddress` uses that peer unless the project lists trusted proxy IPs or CIDRs in `trustedProxies` in `config/project.json`. The server only follows `X-Forwarded-For` from trusted hops, from right to left. Trust only your own proxies and have the edge proxy overwrite untrusted forwarding headers. The default list is empty.

### Events and channels

Call context methods with `:`. Use `Notify(event, ...)` for the caller, `Send(sessionId, event, ...)` for one session, `Multicast(ids, event, ...)` for an array and `Broadcast(event, ...)` for all sessions visible to the VM. Join or leave with `JoinChannel(name, sessionId?)` and `LeaveChannel(name, sessionId?)`, defaulting to the caller. `Publish(name, event, ...)` and `PublishMany(names, event, ...)` deduplicate channel recipients. A child can send only to its bound sessions.

Handlers commit channel operations and events in order on success. RPC results precede their events. Events use the current module, have no offline backlog and never update client data automatically. A failed handler discards queued events and membership changes. Completed host operations and Lua table edits remain in effect. An ordinary error yields `ServerFailure`. A structured error can supply a string `code`, string `message` and optional positive integer `retryAfterSeconds`.

### Lifecycle, timers and rooms

Add optional callbacks to the same definition as `Rpc`. The framework maintains a session table for each VM. `Net.GetSession(id)` returns a copy of the visible `{SessionId, AccountId, PeerAddress, ClientAddress}` record or nil. `Net.ListSessions()` returns an array of copies.

- `OnStart(context, data)` runs after initialising the session table. The main VM receives nil.
- `OnConnect(context)` runs after authentication or child binding. `OnDisconnect(context, reason)` runs after removal. Recovery restores records without repeating connection callbacks.
- `OnTick(context, deltaSeconds)` runs every `TickIntervalMs` (default 50 ms) and receives actual monotonic elapsed time. Ticks for one module skip missed periods and never overlap.
- `context:After(ms, callback)` and `context:Every(ms, callback)` return an ID for `context:CancelTimer(id)`. A callback receives a fresh context without a calling session. Capture a session ID if needed.
- Snapshots cannot change storage or runtime state or send notifications. Server scripts cannot load native libraries or use `io`, `os`, `debug`, `load`, `loadfile` or `dofile`.

For a room in the current VM, require `Framework.Room` and call `Room.New(channel)`. The optional `Framework.AOI` module provides `AOI.New(cellSize)`. Update the grid with `grid:Update(sessionId, mapId, x, y)` to obtain the arrays of entering and leaving neighbours. `grid:Nearby(sessionId)` selects other sessions in the same map's 3×3 neighbourhood for multicast. Clean up both Lua containers on disconnect.

To use a separate CPU core, the main VM calls `context:CreateVM(id, entry, modules, data)`, then `context:BindSession(id, sessionId)`. The entry is project-relative and registers the listed modules. The host routes those modules directly to the child over the original WebSocket. Each connection binds to at most one child. All other modules still run on the main VM.

`context:Post(id, module, data)` queues a message for `OnMessage(context, sourceId, data)`. Use the empty string for the main VM. Send settlement results there because child VMs cannot persist writes. Await explicit business confirmation before `context:UnbindSession(id, sessionId)` and `context:DestroyVM(id)`. Unexpected child loss calls `OnVMLost(context, id)` in the main VM.

## Client snapshots and RPC

Use **Run Local Server** for local Play. When packaging the client, set the service URL and project key in the editor. Standalone projects use the connection compiled into the runtime. Both native and WebGL clients support HTTP/WS and HTTPS/WSS. Terminate TLS at your reverse proxy and forward both health and WebSocket upgrade requests. Use HTTPS for credentials. HTTPS game pages require WSS. Native clients check certificates and reject redirects and automatic downgrade.

- Register a network module with `Global.Net.DefineModule(name, proxyClass?)`. `module.CallAsync(name, callback, ...)` calls a server `Rpc` function and returns an AsyncOperation. Pass nil for a callback if you only need the operation. Successful `result.values` uses an explicit `n` count to preserve all positions including trailing nils.
- `module.Send(name, ...)` selects the separate `Send` table. It has no request ID, operation, result or server error reply. Use it for non-critical one-way actions. Local submission failures use error subscriptions.
- `Net.GetProxy(moduleName, params, callback)` fetches a new proxy. `proxy:Sync(callback)` explicitly fetches a full replacement. Apply events or RPC results locally with `proxy:SetValue(key, value)` or `proxy:ReplaceSnapshot(snapshot)`. Nil removes a field. Project Lua owns revisions, stale event rejection and coalescing of missing-data refreshes.
- `Net.SubscribeReady(handler)` reports successful initial connections and reconnects. Authenticate again on new connections. Connection failures use jittered exponential backoff from 1 to 30 seconds, reset after 30 seconds of stable connectivity. A rejected project key stops automatic retries.

## Server-only storage

`context.Storage` provides `AccountExists(account)`, `ListAccounts(sampleCount, categoryFilter)`, `ListAccountsPage(categoryFilter, after, limit)`, `ReadField(account, category, field)`, `ListFields(account, category, beforeKey, limit)`, `WriteField(account, category, field, value)` and `WriteBatch(changes)`. Only the main VM can write, and snapshots remain read-only. No generic storage API is exposed to players.

Account, category and field names occupy 1–64 UTF-8 bytes, excluding control characters and the exact names `.` and `..`. Missing fields return `{found=false}`. Nil deletes a field without deleting the account or category. Each encoded field is limited to 1 MiB. Categories can span multiple snapshot shards. Account pages use ascending UTF-8 byte order, field pages descending. Start with a nil cursor, then pass the returned `nextCursor` until absent. The default page size is 50, range 1–100.

Use `context:WithLocks(keys, callback)` around read-modify-write operations. Acquire 1–64 keys together. They remain locked within that VM during I/O and nested acquisitions are rejected. `WriteBatch` takes an array of 1–256 distinct `{account, category, field, value}` records across up to 64 account/category pairs and 2 MiB of arguments. Each batch commits atomically in one project.

Use one backend and a local SSD. Each project appends binary transactions to its log immediately. Submissions arriving during I/O share a subsequent flush, up to 256 transactions or 4 MiB per group. The writer synchronises the log before making changes visible and reporting success. A failed flush blocks further writes. A timeout or disconnect can follow a successful commit, so check business state before retrying.

The server rebuilds indexes from the current checkpoint and complete log records on startup. It isolates a recognised torn log tail and refuses damaged or incompatible data. There is no legacy reader or migration. Preserve old data separately and use a fresh directory for a new installation. Back up the entire stopped data directory with its manifest, logs and shards.

## Network protocol

Connect to `/api/v1/net` on the game port. Send a UTF-8 JSON text frame `{"type":"auth","key":"<project-key>"}` within 10 seconds. Wait for `{"type":"ready","version":1}`. Invalid authentication closes with 4401. Business messages use binary frames, one application payload per WebSocket message, without compression. The [protocol reference](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=06%2F03) documents the byte layout. Lua data preserves full signed 64-bit integers, finite doubles, raw bytes and ordinary acyclic tables with mixed primitive keys.

A main VM failure clears all channels and child VMs. The server keeps authenticated connections and rebuilds their basic session records. A child failure clears only that VM and its bindings. The server sends an independent reset control frame after project recovery or to affected sessions after child loss.

```text
server → client  {"type":"reset","scope":"project","token":"<uuid>","modules":[]}
client → server  {"type":"reset_ack","token":"<uuid>"}
```

A child reset uses `"scope":"child"` and lists the routed modules. Echo the token within 10 seconds to resume affected requests. The native client acknowledges automatically and retains subscriptions. `Global.Net.SubscribeReset(handler)` receives `{scope, modules}` on the logic thread. Rejoin channels or fetch snapshots explicitly. Remove the listener with `Global.Net.UnsubscribeReset(token)`. Deploy the matching client and server together. A Node.js restart still drops connections.

IDs must be unique among a connection's pending snapshots and RPCs. `GET /api/v1/health` returns `{"service":"LudorkServer","project":"<project>"}` without credentials. Only the deployed public health endpoint permits cross-origin requests.

Messages are limited to 2 MiB, data to 64 levels of nesting and 65,536 value nodes. Each connection allows 256 outstanding requests and 8 MiB each of incoming and outgoing data. Each invocation has a 10-second overall deadline including queue time, and a 500 ms cumulative synchronous execution budget. Slow connections are closed. WebSocket ping/pong checks remove dead connections.

Set project limits under `runtime` in `config/project.json` and restart. For local Play the same JSON object can be supplied in `LUDORK_LOCAL_RUNTIME`. Defaults are shown below.

```json
{
  "maxRequests": 4096,
  "maxRequestBytes": 33554432,
  "maxInFlight": 64,
  "mainMemoryMiB": 128,
  "childMemoryMiB": 64,
  "maxChildren": 4,
  "cacheMiB": 64,
  "maxEvents": 1024,
  "maxEventBytes": 8388608
}
```

Project request budgets count queued and active work. Concurrency is per VM. Logical event budgets apply to each invocation, including channel operations. A multicast counts once. Pending deliveries in one VM are bounded at 65,536 recipients and 64 MiB after fan-out. A single commit examines at most 262,144 candidates. Split large updates by interest group and batch related state in one event.

Stable server failures include `InvalidArgument`, `AuthenticationRequired`, `AuthenticationFailed`, `RateLimited`, `StorageFailure`, `ServerFailure` and `Timeout`. Clients additionally distinguish local disabled, connectivity and malformed-response failures. Use codes rather than message wording.

## Read-only management and operations

Open the management URL (for example, `http://host:7101/`) and supply the project key and management password. Password hashes use scrypt with a per-project random salt. The HttpOnly, SameSite=Strict cookie is named for the project and management port, scoped to `/api/v1/admin`, and expires after eight hours. Restarting invalidates sessions. Login/logout require a custom header, and the server does not enable CORS.

The read-only dashboard shows VM, connection, identity, message and storage counters. The inspector pages through accounts, categories and fields. Its filters and Lua export operate on the displayed page. Global Query performs bounded cross-account searches. The management service serves built frontend assets and proxies management API calls. It never serves project code or private configuration. Management data endpoints require the project's session.

```text
backend/                   Compiled JavaScript networking and host services
lua/Main.lua               Default project entry
lua/Framework/             Server framework
lua/Common/                Shared game and server modules
frontend/                  Built management page and static assets
projects/<project-hex>/     Private project Lua source (ignored)
config/project.json        Project settings, ports and credential hashes (ignored)
data/<project-hex>/         CURRENT, .wal logs and .ldata snapshot shards (ignored)
data/.server.lock          Single-backend lock (ignored)
start.sh / start.bat       Packaged service launchers
```

Back up private project logic, configuration and data through your operational process. Restrict filesystem access to the service administrator. The instance lock detects a live recorded PID without killing it; an exited process's stale lock can be recovered. For malformed locks or reused PIDs, confirm no backend is running before manually removing the lock.

Project archives contain project Lua source and credential hashes, so keep them private. They exclude local test data and installed dependencies, and their runtime package manifest and lockfile install only the required production dependencies.

Copyright and licence texts for Wasmoon, its embedded Lua runtime, ws and the bundled React components are included in [Third-party notices](third-party/README.md).
