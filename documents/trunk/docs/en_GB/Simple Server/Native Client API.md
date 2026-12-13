# Native Client API

Configure local Play or a packaged client's server URL and project key through [Deployment and Editor Settings](<Deployment and Editor Settings.md>). `Global.Net` supports snapshots, asynchronous RPCs, one-way messages and named events. C++ handles the WebSocket, binary encoding and delivery on the logic thread. The project key admits the connection. Your game must authenticate the player through a project-defined module before accessing protected handlers. `GlobalCore.Server.CheckConnectionAsync` is an independent HTTP or HTTPS health probe.

## Disabled server integration

Check `Net.IsEnabled()` (from `require("Global.Net")`) before displaying online features: it returns `true` when the running build includes server integration and `false` otherwise. The underlying `GlobalCore.NetTransport.IsEnabled()` performs the same local check. Neither call opens a connection, logs a diagnostic or probes server reachability.

When server integration is disabled in the build, each network operation below prints a diagnostic and returns immediately without connecting, sending or queueing requests, creating an asynchronous operation, registering listeners or polling, copying request parameters, modifying proxy state, invoking callbacks or publishing error events. The APIs are callable with these return values:

| Call | Disabled return value |
| --- | --- |
| `module.CallAsync`, `Net.GetProxy`, `proxy:Sync`, `Server.CheckConnectionAsync`, native `NetTransport.GetSnapshotAsync`, `NetTransport.CallAsync` | `nil` |
| `module.Subscribe`, `module.SubscribeError`, `Net.SubscribeReady`, `Net.SubscribeReset` | `0`, without a listener |
| `module.Unsubscribe`, `Net.UnsubscribeReady`, `Net.UnsubscribeReset` | `false` |
| `module.Send` | No values |

Check that an operation is not `nil` before waiting on it or calling its methods. A disabled call produces neither a `Disabled` failure result nor a `Disconnected` health result. `Net.DefineModule`, constructing a proxy from local data, `proxy:GetValue`, `proxy:SetValue`, `proxy:ReplaceSnapshot` and native `NetTransport.CloneValue` work as local operations. The request, callback and connection behaviour below applies when integration is enabled.

## Define a network module and proxy

A proxy is a local Lua object holding one server snapshot, whose getters read that snapshot without network I/O. Define a subclass of `Global.NetProxy` in its own module, then register it under the same network-module name as the server (see [Server Lua modules](<HTTP Protocol.md#server-lua-modules>)).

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

`Net.DefineModule(name, proxyClass?)` returns the module handle for RPCs, messages and subscriptions. Omit the class for an RPC-only module or to use `Global.NetProxy` directly. An explicit class must derive from it. Duplicate names are rejected. Registration does not connect. Require the definition before requesting a proxy.

A subclass overriding `init(moduleName, params, snapshot)` must call the base initialiser with those arguments; otherwise the inherited initialiser runs. See [Ludork classes](<../Getting Started/Ludork Lua Advanced.md#ludork-classes>) for class construction and mirrored declarations.

Module, RPC and event names are case-sensitive; their character set and length limit are defined in [Server Lua modules](<HTTP Protocol.md#server-lua-modules>). RPC function names refer to the server module's `Rpc` table rather than proxy getter names.

Public Net, proxy, getter and RPC functions use PascalCase (`GetProxy`, `Sync`, `GetName`, `SetName`), while the class constructor uses `init`.

## Fetch and refresh snapshots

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

- **`Net.GetProxy(moduleName, params, callback)`:** Always sends a new snapshot request and constructs a new proxy on success, even when name and parameters match an earlier call. Parameters are copied on request so later edits to the caller's table do not affect the query; separate proxies and snapshots are independent.
- **`proxy:Sync(callback)`:** Requests the same module with the proxy's captured parameters and refreshes the **existing object**, replacing its full snapshot only on success while pending, failed or cancelled syncs leave the previous snapshot readable. Multiple syncs on one proxy are serialised in call order (one request per call, never coalesced). Call `GetProxy` to query with different parameters.
- **`proxy:GetValue(key)`:** Returns a snapshot field; table values (including nested tables) are returned as independent copies so mutating a getter result cannot alter the snapshot or server. Business getters such as `GetName` should use `GetValue` instead of private fields. Neither RPCs nor server events refresh proxies automatically.

When integration is enabled, both fetch methods require a callback and return `Engine.AsyncOperation`. The callback receives an ordinary Lua result table:

| Field | Meaning |
| --- | --- |
| `ok` | Whether a snapshot was obtained and installed. |
| `code` | String error code; `"None"` on success. |
| `message` | Diagnostic text; empty on success. |
| `proxy` | The new proxy for `GetProxy`, or the same object for successful `Sync`; `nil` on failure. |
| `retryAfterSeconds` | Optional whole-second delay for a rate-limited request. |

The operation stores this result before invoking the callback, so `operation:getResult()` returns the **same table** passed to the callback. Failure completes normally with `ok == false`. Explicit cancellation suppresses proxy construction or replacement and skips the callback without undoing work already accepted by the server. Closing the game session cancels pending work and removes its listeners.

Requests have a **10-second deadline from submission**, including connection and queue time; responses processed after that deadline are rejected even if the logic thread was paused on arrival. `Global.Net` wrappers initialise latent-operation updates, but a running game update loop must pump them—callbacks do not run automatically in a bare script (see [asynchronous operation updates](<../Lua and Blueprint Scripting/Lua Runtime and Modules.md#asynchronous-operation-updates>)).

## Call RPCs and receive events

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

Use `module.CallAsync(name, callback, ...)` for handlers in the server's `Rpc` table. It returns an `Engine.AsyncOperation`. Pass `nil` as the callback to use the operation alone. Once completed, `operation:getResult()` returns the same table delivered to the callback. It contains `ok`, `code`, `message`, `requestId`, optional `retryAfterSeconds` and, only on success, `values`. Use `table.unpack(values, 1, values.n)` to preserve all return positions, including trailing `nil`. Zero results have `values.n == 0`. The snapshot deadline and cancellation rules apply to RPCs too.

`module.Send(name, ...)` targets only a function in the server's `Send` table. It returns nothing, creates no operation and receives no acknowledgement or error frame. Use an RPC when the outcome matters. Both methods preserve positional arguments, including nils, and pass a table as one argument.

`module.Subscribe(eventName, handler)` and `module.SubscribeError(handler)` return integer listener tokens, and `module.Unsubscribe(token)` returns whether it removed a listener from that module. Subscribe before issuing an RPC whose event matters. Listeners stay active until unsubscribed or the game session ends, and persist across connection recovery; unsubscribe them when their owning screen or object no longer needs them:

```lua
Profile.Unsubscribe(eventToken)
Profile.Unsubscribe(errorToken)
```

Events are delivered with positional arguments on the logic thread. Disconnected clients receive no backlog.

Event, error, ready and reset subscriptions use `EventBus`. An exception in a listener is logged and other listeners continue. Exceptions in completion callbacks propagate to the host after the operation stores the result.

Error subscribers receive connection errors and local failures to submit a one-way message. The table contains `code`, `message`, `module` and, where applicable, `functionName`, `requestId` and `retryAfterSeconds`. Snapshot and RPC failures go to their operation results. Invalid arguments or unsupported values raise programming errors at the call boundary.

All modules share one connection per game session. The first fetch, RPC, message or subscription opens it. `Net.SubscribeReady(handler)` returns an integer token. The handler runs without arguments after each successful handshake, including reconnections. Register it before starting the connection to authenticate the player there, then make protected requests after login completes. `Net.UnsubscribeReady(token)` removes it and returns whether it was present.

Losing the connection clears the player binding and fails pending work without replay. The client reconnects after a random delay with a ceiling of one second, doubling the ceiling after each failure up to 30 seconds. A connection stable for 30 seconds restores the initial ceiling. Project key rejection stops reconnection for the session. Correct the compiled settings and restart the game.

The client's pending request queue and its incoming notification queue each hold up to 256 entries and 8 MiB. A full request queue rejects the new call with `QueueFull`. If incoming notifications overflow, the client reports `QueueFull`, closes the connection and reconnects.

> **An RPC may already have committed a write when a timeout, disconnection or reset occurs.** Fetch a fresh snapshot before deciding whether to retry a business action. There is no automatic rollback or exactly-once replay.

### Apply changes in Lua

`proxy:SetValue(key, value)` copies a field into the local snapshot. Passing `nil` deletes it. `proxy:ReplaceSnapshot(snapshot)` validates and copies the full table. Neither operation sends a request or updates other proxies.

The following example uses a project-defined `revision` and a profile with only two fields. A consecutive event updates the local proxy. A gap starts one `Sync` and later gaps share that request. Because `Sync` replaces the snapshot before invoking its callback, keep a copy of the last applied state to restore if an older response arrives.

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

Call `watchProfile(proxy)` after the initial fetch and unsubscribe its token when leaving the screen. Failed refreshes and snapshots still behind the requested revision can be retried by the game. The framework maintains no revision history.

### Handle a server reset

When a VM fails, the host keeps the connection and its bound account. The native client acknowledges the [reset message](<HTTP Protocol.md#websocket-messages>) automatically, even with no listener. It does not emit ready again for this connection. If Node.js exits, normal reconnection applies.

`Net.SubscribeReset(handler)` returns an integer listener token. The handler runs on the logic thread and receives a table with two fields, `scope` and `modules`.

- For `scope == "project"`, the main VM restarted. All modules are affected and `modules` is an empty array.
- For `scope == "child"`, `modules` lists the module names served by the lost child VM for this session. Requests for other modules continue.

Before calling reset listeners, the client fails affected queued and in-flight requests with `ServerFailure`. Subscriptions survive and existing proxies retain their last snapshots. The client does not replay calls. Use the handler to rejoin channels, fetch fresh snapshots and restore the affected screens. `Net.UnsubscribeReset(token)` returns whether it removed a reset listener.

## Lua values and errors

Parameters and snapshot data accept ordinary Lua `nil`, booleans, finite numbers, byte strings and acyclic tables. Mixed and sparse boolean/number/string keys and signed 64-bit integers are preserved; functions, threads, userdata, class/native objects, metatables, cycles and table keys are rejected. See [Lua data and wire encoding](<HTTP Protocol.md#lua-data-and-wire-encoding>) for exact value and size rules (these values do not use the `RuntimeData` JSON conversion contract).

Network results use **string codes**, including `InvalidArgument`, `AuthenticationFailed`, `Timeout`, `ConnectionFailed`, `InvalidResponse`, `QueueFull`, `StorageFailure`, `ServerFailure` and `RateLimited`, plus any valid custom server codes. Branch on `code` and log `message` for diagnostics; when `retryAfterSeconds` is present, wait at least that many whole seconds before retrying.

## Network quality

When integration is enabled, the independent `GlobalCore.Server.CheckConnectionAsync(callback)` runs a 3-second HTTP health probe. Custom entry points must initialise `GlobalFunctions.NodeGraph.initLatent()` and pump operation updates. Its callback receives `GlobalCore.ServerConnectionResult`; narrow the generated nullable native-object declaration with `assert(result)`:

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

`Normal` indicates a valid configured-service health response within 300 ms, `Weak` indicates over 300 ms within 3 seconds and `Disconnected` indicates no valid response or a failed request. The result also exposes `ok`, `code` (`GlobalCore.ServerErrorCode`), `message` and `roundTripMs` when a valid response arrives. It returns an `Engine.AsyncOperation` with standard callback/result identity and cancellation semantics.

The health endpoint does not verify the project key, so a healthy result confirms neither RPC authentication nor general Internet connectivity. In native clients, system DNS resolution can stay blocked after cancellation and delay session shutdown; cancellation does not guarantee a hard DNS or shutdown deadline.
