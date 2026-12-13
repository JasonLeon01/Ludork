---
name: ludork-server
description: Change or review Ludork Server, server-only Lua, the management website, Global.Net clients, networking, account binding, storage or server deployment. Use for end-to-end protocol work and server template packaging.
---

# Ludork project server

Read [Server/README.md](../../../Server/README.md). Use the [documentation worktree](../../../AGENTS.md#documentation-workflow) and load the affected pages under `documents/trunk/docs/en_GB/`.

| Concern | Owning code and contract |
|---|---|
| Server modules, registration, IPC and wire data | `Server/lua/Framework/`, `Server/lua/stub/`, `Server/backend/` and `Simple Server/HTTP Protocol.md` |
| Client calls, events, proxies and recovery | `Game/Scripts/Global/Net*.lua`, mirrored stubs, `Game/Engine/Source/Global/` and `Simple Server/Native Client API.md` |
| Management, local Play, URLs and packaging | `Server/frontend/`, `Server/tools/`, editor settings and `Toolchain/server_config.py`, `Simple Server/Deployment and Editor Settings.md` |

## Keep the boundary explicit

- Server Lua uses ordinary Lua 5.4 in Wasmoon. Format and diagnose with `Server/.emmyrc.json`. Never import client Standard, Engine or GlobalCore. The default `Server/lua/Main.lua` only loads `Framework.Net`. Edit project-specific logic in the owning project. Keep gameplay handlers in the owning template’s `Server/lua/` overlay. Reserve `Framework/`, `Common/` and `stub/` for the server framework, shared modules and declarations.
- Node owns transport, credentials, scheduling and persistence. Project Lua verifies credentials. A project key admits a connection. Every remote operation requires a bound account unless its module sets `AllowAnonymous = true`. Only a main VM RPC may bind its own connection. Use the host's `AccountId` and distinguish the TCP peer from the effective client behind configured trusted proxies.
- Preserve same-connection order and cross-connection progress during waits. Keep the main VM authoritative and route a bound session's selected modules directly to its child. Children cannot write storage or address unrelated sessions. On reset, fail affected old work, clear its channels and bindings to child VMs, retain verified player identity and require reset acknowledgement. A real reconnect starts anonymous.
- Trace changed messages across the client codec, Node framing, IPC payload and Lua stack. Keep game data binary, including arbitrary bytes, integer precision, key equivalence and positional nils. Keep JSON at control, management and configuration boundaries. `CallAsync` uses `Rpc`. Client `Send` selects only the separate `Send` table, with no ID or result. Server `context:Send` queues an event. Project Lua decides when to apply local changes or refresh a proxy.
- Keep `context.Storage` private to the server. Use `WithLocks` for shared read-modify-write operations and `WriteBatch` for atomic changes within one project. Preserve the instance lock, immediate group commit, log sync before visibility and acknowledgement, and checkpoint publication before reclaiming segments. Refuse incompatible data. Only a recognised incomplete active log tail may be isolated under the recovery contract.
- For changed settings check local defaults, loading, editor packaging and redeployment. Protect user data, private Lua, logs, credentials and `Main.proj`. Keep the service loopback-only for local Play. Preserve TLS certificate and hostname checks, redirect rejection and the absence of automatic downgrade.

## Verify the affected behaviour

Use [ludork-verify](../ludork-verify/SKILL.md) for source, generation and packaging commands. Pick probes for the changed risk.

- Test from a clean copy created by `ludork-pack server-template` or an isolated deployment. A project-root `Server` link may point to the repository service and its persistent data. Resolve the target before writing. Keep temporary accounts and fault injection out of the real instance.
- For local Play, launch `node tools/project.mjs local <project-directory-name>` from the isolated Server directory, keep stdin open through `LUDORK_SERVER_READY` and close stdin to stop. For native Debug, enable both `IncludeServer` and `RunLocalServer` in the isolated C++ Source project and rebuild. Exercise an actual client action. Keep temporary handlers in that copy. A transport-disabled build can compile without exercising networking.
- For reset recovery, interrupt only the isolated Lua process and check the same WebSocket, account and reset acknowledgement. Restarting Play or Node exercises a new connection. For TLS changes use a separate HTTPS/WSS endpoint and check trusted connections, hostname and certificate rejection, redirects and cancellation. Local Play exercises plain HTTP/WS.
- For protocol changes use the same success and rejection cases at both ends. Cover cancellation or reconnect when applicable. Count actual deliveries and reply frames for fan-out and one-way traffic. For storage changes check atomic visibility and recovery across the affected commit boundary. Distinguish process interruption from power failure.
- For performance work compare the same payloads and offered load. Include errors, latency percentiles and the relevant CPU, memory, network or disk cost. Separate cold and warm runs.
- Check management changes against paginated data and follow a search result to its field.
- Keep [the manifest](../../../Toolchain/server_template.py) aligned with tracked template inputs. New C++ Source projects receive independent copies. Keep the base server and generated links out of game templates. Exclude the full Server directory from player packages and Standalone conversions.
