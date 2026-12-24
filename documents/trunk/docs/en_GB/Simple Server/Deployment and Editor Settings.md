# Simple Server: Deployment and Editor Settings

Ludork Server is an optional Node.js service. Project Lua modules provide explicit snapshots, asynchronous RPCs, one-way messages and online events over WebSocket. Game code decides when to fetch, update or persist state. The server does not automatically synchronise players or replace local saves. The management website provides read-only access to project data.

A **C++ Source** project can include its own editable server for local Play and for building a deployment archive, or connect to a separately deployed service; players never need Node.js installed locally. A converted **Standalone** project retains any Release server connection compiled into its runtime.

## Obtain the server package

For a project created with [Include Server](<../Getting Started/Project Templates.md#template-targets>), open **File → Pack Project → Server**. Check the **Release Version** and **Project Name**. The name defaults to the project directory name. It identifies the project's scripts and stored data. Keep it unchanged when updating the same project. The editor applies the [reserved name rules](<../Getting Started/Project Templates.md#template-reference>) to **Project Name** on every platform.

Set **Game port** (default `6666`) and **Management port** (default `3333`) to two different available ports. Enter a non-empty **Key** and **Management password**. The editor builds the project's `Server/` directory with Node.js 24 or newer and npm. The first build requires access to the locked npm packages.

For `MyGame` version `1.0.0`, the output is `dist/MyGame-Server-1.0.0.tar.gz`. It contains the compiled backend, management website, project Lua scripts, locked production dependency manifests, notices and startup scripts. The file `config/project.json` contains the project name, both ports and credential hashes. The editor keeps credentials out of `Main.proj` and only replaces an existing archive after a successful build. Use the project key when [configuring the client](#configure-a-packaged-client).

To build manually, open the project's `Server/` directory or the engine repository's [Game/Server/ directory](https://github.com/JasonLeon01/Ludork/blob/main/Game/Server/README.md). With Node.js 24 or newer and npm, run `npm ci` and then `npm run build` to compile the backend and bundle the management website with Vite. Copy `dist/LudorkServer/` to a separate deployment directory and initialise the project with the deploy script below.

> **Important:** Deploy and start scripts refuse to run inside a source checkout, and rebuilding refuses to overwrite output containing `config/`, `data/`, `projects/` or `logs/`. Always keep deployed instances outside `dist/LudorkServer`.

## Deploy and start

Each instance serves **one project**. Use a separate deployment directory, data directory and pair of free ports for every project on the same machine. For example, one instance can use `7100` for the game and `7101` for management while another uses `7200` and `7201`. Start and stop each instance independently.

Install **Node.js 24 or newer with npm** on the host. An editor-built archive is already configured. Extract it into the project's deployment directory, enter `LudorkServer/` and run `npm ci --omit=dev`, then `sh start.sh` (or `start.bat` on Windows).

For a manual build, initialise the instance and start it with the following commands.

```sh
sh deploy.sh MyGame 'project-key' 'management-password' 7100 7101
sh start.sh
```

Use the equivalent scripts in Windows Command Prompt.

```bat
deploy.bat MyGame "project-key" "management-password" 7100 7101
start.bat
```

The five arguments are the project name, project key, management password, game port and management port, in that order. Quote and escape them for your shell, especially `$`, `%`, `!`, `&` and quotation marks. Command arguments can persist in shell history and process listings. Never put real credentials in checked-in scripts.

The deploy script runs `npm ci --omit=dev` to install locked production dependencies, stores credential hashes and creates a project Lua entry. The backend and website are already built. The pinned Wasmoon dependency includes Lua 5.4.5 in WebAssembly, so you need no system Lua installation or native compiler.

The start script runs the backend and management website together. If either port is occupied, startup fails. If one service exits, the other stops. Press `Ctrl+C` to stop both. Deployment does not install a system service or configure automatic startup.

| Purpose | Address with the example ports |
|---|---|
| Management website | `http://host:7101/` |
| Game client URL | `http://host:7100` |
| Derived WebSocket endpoint | `ws://host:7100/api/v1/net` |

The game port serves the project directly. Leave the project name out of all URLs. When a reverse proxy exposes several games through HTTPS, route each public hostname to the corresponding instance's game port. Keep the management website on its own endpoint.

Stop the instance before running the deploy script again. The script requires the same project name. It lets you change ports and credentials while retaining the existing data, Lua scripts and runtime settings. In `config/project.json`, `gamePort` and `managementPort` are top-level fields. Restart the instance after editing the configuration or Lua scripts.

The management website accepts IP addresses, `localhost` and its subdomains. To allow a custom management domain, set `LUDORK_ALLOWED_HOSTS=admin.example.com` before startup. Separate multiple exact hostnames with commas and omit schemes and ports. Configure DNS and firewall rules separately.

| Field | Constraints |
|---|---|
| Project name | A valid directory name of 1–64 UTF-8 bytes, excluding control characters, `/`, `\` and the exact names `.` and `..`. Chinese names are supported. |
| Game and management ports | Two different integers from `1` to `65535` inclusive. |
| Project key | 1–4096 visible ASCII characters without spaces. No default is supplied. |
| Management password | 1–4096 UTF-8 bytes without control characters. No default is supplied. |

## Project Lua entry

Each project starts one main Lua virtual machine (VM) in its own process. It handles connections and owns storage writes. The main VM can start child VMs in separate processes, for example to run independent matches. Each has its own Lua state and entry script.

In an editable project, write the main entry in `Server/lua/Main.lua` and place project modules and child VM entry scripts beside it or in subdirectories. Reserve `Framework/` and `Common/` for shared modules and `stub/` for declarations. Local Play loads scripts from this tree, and the editor's **Server** packaging target copies project scripts into the deployment's private project directory.

When deploying a project using the default `Main.lua` entry, the deploy script copies project scripts from `lua/` into `projects/<hex-project-name>/` without overwriting existing files. The **Empty** template loads only `Framework.Net`, while **Magic Tower** and **Bullet Hell** register [guest login and leaderboard modules](<../Game Templates/Overview.md#online-leaderboards>). Storage is available only to server Lua through `context.Storage`. The directory name is the lowercase hexadecimal encoding of the project's UTF-8 bytes (printed during deployment). Place project-owned Lua modules there: the server loads framework and shared `Common` modules from `lua/` and project modules from this private directory, and never sends project source to game clients or serves it from the management website.

In `config/project.json`, set the top-level `luaEntry` field (defaulting to `Main.lua`) to a relative `.lua` path within that project's directory using `/` separators. Absolute paths, empty segments, `.` or `..`, backslashes, colons, control characters and paths over 512 UTF-8 bytes are rejected. Redeployment preserves both `luaEntry` and existing project scripts. Restart the server after changing source or `luaEntry`.

Server Lua uses ordinary Lua 5.4 with no client Standard, `Engine` or `GlobalCore` modules. Public declarations live under `lua/stub` with a server-specific `.emmyrc.json`; declaration files and `stub` directories are excluded at runtime. See [Server Lua modules](<HTTP Protocol.md#server-lua-modules>) for module registration, context services and execution limits.

### Shared Lua modules

Keep code shared between client and server in `Scripts/Common/`. For example, define and return a table of constants in `Scripts/Common/Enums/NetRpc.lua`, then load it on either side with `local NetRpc = require("Common.Enums.NetRpc")`. Use plain Lua 5.4 without client-only globals or native modules. Each side loads its own copy into memory, so mutating a table on one side never affects the other.

Both C++ Source templates include the directory symlink `Server/lua/Common` with the relative target `../../Scripts/Common`. With **Include Server** selected, copying or extracting the template preserves this link. It remains valid when you move or rename the whole project.

If you extract the archive manually, use a tool that preserves directory symlinks. The project volume must support symbolic links and your account must have permission to create them. When using Git on Windows, set `core.symlinks=true` before checking out the project. Otherwise Git writes the target path to a text file and the server build rejects it.

Edit the files under `Scripts/Common/` and restart Play to pick up changes. Because shared scripts are packaged into the client, keep credentials and server-only logic outside this directory.

Server builds copy ordinary `.lua` files into `lua/Common/`, so deployments work without the development link. The build skips `*.d.lua` declarations and rejects symbolic links inside `Scripts/Common/`. Package and deploy the client and server together whenever shared definitions change.

## Configure runtime limits

In `config/project.json`, edit the top-level `runtime` object. Omitted fields use the defaults below. Redeployment preserves the settings. Restart the server to apply changes.

| Field | Default | Applies to |
|---|---:|---|
| `maxRequests` | 4096 | Queued and active calls across the project |
| `maxRequestBytes` | 33554432 | Combined bytes of those calls (32 MiB) |
| `maxInFlight` | 64 | Concurrent calls per VM, including calls waiting for the host |
| `mainMemoryMiB` | 128 | Lua allocator in the main VM, in MiB |
| `childMemoryMiB` | 64 | Lua allocator in each child VM, in MiB |
| `cacheMiB` | 64 | Hot storage values per project, in MiB, up to 262144 fields |
| `maxChildren` | 4 | Child VMs per project, with `0` disabling creation |
| `maxEvents` | 1024 | Events and channel membership changes queued by one handler |
| `maxEventBytes` | 8388608 | Bytes of encoded event frames and target names or IDs queued by one handler (8 MiB) |

Use integer values from `1` to `2147483647`, with a maximum of `2048` for all three MiB settings. Only `maxChildren` accepts zero. Unknown fields or invalid values in `runtime` prevent startup. The Lua allocator limits apply per VM. Budget separately for the storage cache, field index, Node.js, WebAssembly and network buffers. Startup, disconnect and VM loss callbacks have a shared reserve of 1024 calls and 1 MiB beyond the ordinary project limits.

Local Play reads the same fields from the JSON object in `LUDORK_LOCAL_RUNTIME`. Set it in the editor's environment before launch, or start a local session from `Server/` with a project directory name. This example uses a POSIX shell and disables child VMs.

```sh
LUDORK_LOCAL_RUNTIME='{"maxChildren":0}' node tools/project.mjs local MyGame
```

Wait for `LUDORK_SERVER_READY` before connecting. Keep standard input open for the session and close it to stop both services. Local overrides apply only to that process and stay out of the deployment archive.

## Trusted proxies and HMAC keys

If a reverse proxy terminates player connections, set `trustedProxies` at the top level of `config/project.json`. For example, use this fragment when the only proxy connects from the IPv4 loopback address.

```json
{"trustedProxies":["127.0.0.1"]}
```

List up to 256 IPv4 or IPv6 addresses or CIDR blocks. Include only proxies you control. Configure the edge proxy to replace any client-supplied `X-Forwarded-For` header. The server checks the TCP peer first. For a trusted peer, it reads the chain from right to left through trusted proxies, stopping at the first untrusted address or the leftmost address. It rejects chains longer than 32 addresses and invalid addresses encountered during this check. By default the list is empty. Untrusted peers and local Play cannot supply a forwarded address. Redeployment preserves the list. Restart after editing it.

`context.PeerAddress` always identifies the TCP peer. The server uses `context.ClientAddress` for connection and password rate limits. Without a trusted proxy chain, players behind the same proxy share these limits.

For `context.Crypto:HmacSha256(name, message)`, supply the secret through the backend environment variable `LUDORK_SERVER_HMAC_<PROJECT_HEX>_<NAME>` before starting the service. Encode the project's UTF-8 bytes in **uppercase** hexadecimal. The key name starts with an uppercase ASCII letter and contains up to 64 uppercase ASCII letters, digits or underscores. For project `MyGame` and name `LOGIN`, use `LUDORK_SERVER_HMAC_4D7947616D65_LOGIN`. Its value must encode 32–64 random bytes as 64–128 hexadecimal digits. Keep secrets out of scripts, client builds, project files and logs.

## Configure the development client

In a project with a server, click the arrow beside **Construct** to toggle **Run Local Server**. The editor saves the choice immediately in [Main.proj](<../Editor User Guide/Project Settings and Asset Layout.md#mainproj>). Changing this toggle updates the Debug connection and requires a rebuild via **Construct** or **Build and Play**. With the option off, Debug server integration is disabled and Play launches only the client.

After build and Export checks succeed, **Play** prepares the server in `Server/`: it installs locked npm dependencies on first use or when required, rebuilds modified sources and waits until the project Lua entry, backend and management website are ready before launching the game. If startup fails (for example, because port `6666` or `3333` is already in use), the game does not launch. **Stop**, cancellation and game exit stop the server started for that session; restart Play to load script changes. Construct and Export alone never start the server.

Local Play always uses the loopback address and its own fixed ports, independently of the deployment settings. The Debug client connects to `http://127.0.0.1:6666` with an empty key. Open `http://127.0.0.1:3333/` and submit both login fields empty. Test data persists in `Server/data/` across runs. Keep production data separate because other local processes can reach this service.

## Configure a packaged client

For a **C++ Source** game target in **File → Pack Project**, select **Enable Ludork Server** and enter the production URL and key; this connects to any deployed service even if the project has no `Server/` directory. Each newly opened dialog starts with this option unchecked and both fields empty. Server archives and client packages are built separately.

Enter only the scheme, hostname or IP address and optional port. For example, `https://game.example.com` selects secure WebSocket (WSS), and `http://host:7100` selects unencrypted WS. Use the public game address even if the proxy connects on a different port. Omit the project name, `/api/v1`, credentials, query parameters and fragments.

For WebGL, point the game at a browser-accessible public port such as HTTPS port 443. The browser blocks direct health requests to port `6666` under the [Fetch port rules](https://fetch.spec.whatwg.org/#port-blocking). Forward requests and WebSocket upgrades from the public port to the backend.

Terminate TLS at the reverse proxy. Forward `/api/v1/health` and WebSocket upgrades at `/api/v1/net` to the game port without adding a project prefix. Configure the final public URL and a valid certificate chain for its hostname. Native clients reject redirects and certificate failures without downgrading. A game served over HTTPS requires HTTPS/WSS even for `localhost`.

Native clients require CRLF line endings in HTTP health-check and WebSocket upgrade response headers, rejecting invalid field names, whitespace before the colon and folded continuation lines beginning with a space or tab.

Browser health checks are public requests without credentials and allow cross-origin access. Management APIs are restricted to their same-origin website. Native and browser clients both authenticate via the first WebSocket message in [WebSocket messages](<HTTP Protocol.md#websocket-messages>). Deploy matching client and server builds together. The handshake reports version `1`. Clients must support binary business frames and acknowledge the `reset` control frame with `reset_ack` during VM recovery.

[Standalone project conversion](<../Editor User Guide/Run Debug and Package.md#convert-source-to-a-standalone-project>) offers the same opt-in Release configuration. The converted editable project uses that compiled connection, which cannot be changed without another **C++ Source** build.

Direct client packaging always builds **Release**, including internal dev packages. For CLI or CI packaging, supply `LUDORK_SERVER_ENABLED=1`, `LUDORK_SERVER_URL` and `LUDORK_SERVER_KEY` in the process environment; omit `LUDORK_SERVER_ENABLED` or set it to `0` to disable integration. Fetch production values from a secret store rather than embedding literals in version-controlled commands.

For example, pass these environment variables to a GitHub Actions packaging step on Windows using repository secrets (never echo secret values):

```yaml
- name: Package game
  shell: cmd
  env:
    LUDORK_SERVER_ENABLED: '1'
    LUDORK_SERVER_URL: ${{ secrets.LUDORK_SERVER_URL }}
    LUDORK_SERVER_KEY: ${{ secrets.LUDORK_SERVER_KEY }}
  run: tools\pack_project.bat --release Game
```

An enabled build defines `LUDORK_SERVER_AVAILABLE` and embeds the transport, URL and key in the binary. When disabled, server calls print a diagnostic and return immediately; see [Disabled server integration](<Native Client API.md#disabled-server-integration>) for return values and local operations available when disabled.

### Server connections in Xcode

For an [exported Xcode project](<../Editor User Guide/Run Debug and Package.md#xcode-projects>), use the app's resolved bundle identifier from Xcode to create a directory on the build Mac at `~/Library/Application Support/Ludork/Xcode/<PRODUCT_BUNDLE_IDENTIFIER>/`. Select the iOS team first because it affects the identifier.

Create `Debug.json` for Run or `Release.json` for Archive in this directory. Each file holds a JSON object with two strings. Use the [public game address](#configure-a-packaged-client) as `url` and the project key as `key` (1–4096 visible ASCII characters without spaces).

```json
{"url":"https://game.example.com","key":"example-only"}
```

A missing file disables integration for that configuration. An invalid file stops the build. The settings stay outside the exported project and the build embeds the selected values in the client. Rebuild after a change. Direct packaging in Ludork continues to use the packaging settings.

## Management and operational limits

For a deployed service, open the management website and sign in with both the project key and management password. It provides a project runtime overview, paged account, category and field browsing, cross-account read-only search, typed Lua tree and formatted Lua views (including exact integers, escaped byte strings and category sizes and update times), auto-refresh, light/dark theme switching and logout. See [read-only management](<HTTP Protocol.md#http-health-and-read-only-management>) for management endpoints, cookie scope and session expiry.

The overview shows Lua memory, child VMs, tick delay, channels and sessions, including those with a bound account. Compare queued and active calls against the project limits. The site also reports calls waiting for the host, rejections, timeouts and failed one-way messages. The storage panel shows write queue depth, write-ahead log (WAL) size, commits, flushes, compactions and cache usage, including hits and misses. One flush can persist several commits.

Source templates and client packages omit private server state. An editor-built deployment archive includes the initial `config/project.json` and project Lua code, while omitting installed dependencies, logs and user data. Before replacing a deployment, stop the service and back up `config/`, `projects/` and the entire `data/` directory together. Restrict filesystem access to these directories.

Use a directly attached SSD on one host and run one instance per data directory. The `CURRENT` manifest in `data/<hex-project-name>/` identifies the binary `.ldata` snapshot shards and `.wal` segments required for recovery. Keep them together. Compaction publishes a new snapshot before retiring the files it replaces. Writes continue in another WAL segment.

Startup rebuilds the field index and replays complete transactions. It isolates an identifiable incomplete final record of the active WAL in a `tail-*` file. Unknown layouts, legacy category files and corrupt data prevent startup. The server does not migrate or remove these files. If the writer becomes read-only, preserve the whole directory, correct the storage problem and restart. A failed reply can follow a committed write. Inspect the stored result before retrying. See [Storage services](<HTTP Protocol.md#storage-services>).

The backend holds a data-directory instance lock. A stale lock from an exited process recovers automatically; for an incomplete lock or reused PID, confirm no instance is running before removing `data/.server.lock` manually.

> **Warning** — The project key in a distributed game can be extracted. It controls project access only. Project Lua must verify player credentials before binding an account and enforce permissions on each operation. Modules require a bound account unless explicitly marked `AllowAnonymous = true`. Protect both player and management traffic with TLS or a trusted network. Plain HTTP/WS exposes credentials and data.

Continue with the [Native Client API](<Native Client API.md>) and [Server Lua and Protocol](<HTTP Protocol.md>).
