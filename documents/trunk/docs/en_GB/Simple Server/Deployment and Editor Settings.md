# Simple Server: Deployment and Editor Settings

Ludork Server is an optional Node.js service with a Lua logic layer providing explicit data snapshots, void RPCs and online events over WebSocket. Account data is stored in data-only `.ldata` category files and viewed through a read-only management website; gameplay code decides what to fetch, refresh or write, and the service neither synchronises multiplayer state automatically nor replaces local saves.

A **C++ Source** project can include its own editable server for local Play and for building a deployment archive, or connect to a separately deployed service; players never need Node.js installed locally. A converted **Standalone** project retains any Release server connection compiled into its runtime.

## Obtain the server package

For a project created with [Include Server](<../Getting Started/Project Templates.md#template-targets>), open **File → Pack Project → Server**. Confirm the **Release Version** and **Project Name** (which defaults to the project directory name and must be a valid directory name within the constraints below; **Access path** previews the resulting URL-encoded path), then enter a non-empty **Key** and **Management password**. The editor uses Node.js 24 or newer and npm to build the server from the project's `Server/` directory; the first build requires access to the locked npm packages.

For `MyGame` version `1.0.0`, the output is `dist/MyGame-Server-1.0.0.tar.gz`. It contains the compiled backend, management website, project Lua scripts, credential hashes in `config/projects.json`, locked production dependency manifests, notices and startup scripts. The editor never writes credentials to `Main.proj` and replaces an existing archive of the same name only after packaging succeeds. Use the same project name and key when [configuring the client](#configure-a-packaged-client).

[GitHub Releases](https://github.com/JasonLeon01/Ludork/releases) distributes the **source template** as `LudorkServer-<editor-version>.tar.gz` (temporary CI archives use the repository commit SHA in place of the version). To build manually, extract the template and enter `LudorkServer/` — or work directly in the repository's [Server directory](https://github.com/JasonLeon01/Ludork/blob/main/Server/README.md) — then run `npm ci` and `npm run build` with Node.js 24 or newer to compile the backend and bundle the management website with Vite. Copy `dist/LudorkServer/` to a separate deployment directory and initialise a project with the deploy script below.

> **Important:** Deploy and start scripts refuse to run inside a source checkout, and rebuilding refuses to overwrite output containing `config/`, `data/`, `projects/` or `logs/`. Always keep deployed instances outside `dist/LudorkServer`.

## Deploy and start

Install **Node.js 24 or newer with npm** on the deployment host. Because an editor-built archive is already configured, extract it into a separate directory, enter `LudorkServer/` and run `npm ci --omit=dev` followed by `sh start.sh` (or `start.bat` on Windows).

For a manual build, run the following commands to initialise a project and start the service; the same deploy script also adds a project or rotates credentials on a stopped instance.

```sh
sh deploy.sh MyGame 'project-key' 'management-password'
sh start.sh
```

Windows Command Prompt uses the equivalent scripts:

```bat
deploy.bat MyGame "project-key" "management-password"
start.bat
```

The three arguments are the project name, project key and management password. Quote and escape them for your shell, especially `$`, `%`, `!`, `&` and quotation marks. Command arguments can persist in shell history and process listings; never place real credentials in checked-in scripts.

- **Dependencies and runtime:** Deployment runs `npm ci --omit=dev` to install locked production dependencies, stores credential hashes and creates a project Lua entry without compiling the backend or rebuilding the website. The pinned Wasmoon dependency includes Lua 5.4.5 in WebAssembly, so no system Lua installation or native compiler is required.
- **Ports and lifecycle:** Node.js runs the compiled backend on port `6666` and serves the built management website on port `3333`. Start launches both services, fails if either port is occupied and stops the sibling service if one fails; press `Ctrl+C` to stop both. Deployment does not install a system service or configure automatic startup.

| Purpose | Address |
|---|---|
| Management website | `http://IP:3333/MyGame/` |
| Game client URL | `http://IP:6666/MyGame` |
| Derived WebSocket endpoint | `ws://IP:6666/MyGame/api/v1/net` |

All projects in one server instance share ports **3333** and **6666** while keeping separate keys, passwords, data, Lua processes and management sessions. Run deploy again with another project name to add a project, or redeploy an existing name to rotate credentials while preserving its data, Lua source and project settings.

Deploy sequentially, stop the instance while reinstalling dependencies and restart it to load configuration or Lua source changes.

IP addresses, `localhost` and its subdomains work directly, alongside any [bound project domain](#bind-a-project-domain). To access the management website via another domain, set `LUDORK_ALLOWED_HOSTS=games.example.com` before starting (multiple permitted hostnames are comma-separated, exact-matched and omit scheme and port). Configure DNS and firewall rules separately.

| Field | Constraints |
|---|---|
| Project name | 1–64 UTF-8 bytes; no control characters, `/`, `\` or the exact names `.` and `..`. Encode as one URL path segment; Chinese names are supported. |
| Project key | 1–4096 visible ASCII characters without spaces. No default is supplied. |
| Management password | 1–4096 UTF-8 bytes without control characters. No default is supplied. |

## Project Lua entry

In an editable project, write server gameplay logic in `Server/lua/templates/Main.lua` and place project modules alongside it; local Play loads this entry directly, while the editor's **Server** packaging target copies these scripts into the deployment's private project directory.

The deploy script creates `projects/<hex-project-name>/Main.lua`, initially registering `Modules.Storage`. The directory name is the lowercase hexadecimal encoding of the project's UTF-8 bytes (printed during deployment). Place project-owned Lua modules there: the server loads framework modules from `lua/` and project modules from this private directory, and never sends project source to game clients or serves it from the management website.

Each project object in `config/projects.json` may set `luaEntry` (defaulting to `Main.lua`) to a relative `.lua` path within that project's directory using `/` separators. Absolute paths, empty segments, `.` or `..`, backslashes, colons, control characters and paths over 512 UTF-8 bytes are rejected. Redeployment preserves both `luaEntry` and any existing entry file. Restart the server after changing source or `luaEntry`.

Server Lua uses ordinary Lua 5.4 with no client Standard, `Engine` or `GlobalCore` modules. Public declarations live under `lua/stub` with a server-specific `.emmyrc.json`; declaration files and `stub` directories are excluded at runtime. See [Server Lua modules](<HTTP Protocol.md#server-lua-modules>) for module registration, context services and execution limits.

## Configure the write interval

Each project has an `ipWriteIntervalSeconds` field in `config/projects.json` (under `projects["MyGame"]` for the example project). New deployments set it to **180 seconds**, and omitting it selects 180. Edit this field inside the existing project object while preserving credential hashes and other projects:

```json
{"ipWriteIntervalSeconds":180}
```

This is a project-object fragment rather than a replacement file. Set `0` to disable the interval, or a non-negative integer up to `9007199254740991` to choose another duration; fractional values, strings, `null` and negative numbers are rejected. Redeploying a project preserves its interval and data. **Restart the server after editing** because the running process does not reload configuration automatically.

The interval applies only to the supplied `Storage.WriteField` RPC and is shared across writes from the same TCP client IP to the same project (users behind a shared NAT or reverse proxy share one allowance). Custom RPCs implement their own business rules and do not inherit it, and other projects have independent allowances.

See [write rate limits](<HTTP Protocol.md#write-rate-limits>) for admission, failure and restart behaviour, and [RPC lifecycle](<Native Client API.md#call-rpcs-and-receive-events>) for handling uncertain outcomes.

## Bind a project domain

A project object in `config/projects.json` may list hostnames in `hosts` so a domain such as `mygame.example.com` identifies the project without a project path segment:

```json
{"hosts":["mygame.example.com"]}
```

This is a project-object fragment like `ipWriteIntervalSeconds`. Each entry must be an exact lowercase hostname without scheme or port, and a hostname can belong to only one project; invalid or duplicate entries prevent the server from starting. Omitting `hosts` binds no domain. Redeploying preserves the list. **Restart the server after editing.**

For a request whose `Host` header matches a bound hostname, the backend serves `/api/v1/...` (including the WebSocket endpoint) as that project's `/<project>/api/v1/...`, letting game clients use `http://mygame.example.com:6666`. Explicit project paths work on every host, whereas unbound hosts expose no project at `/api/v1`.

The management website accepts bound hostnames at `http://mygame.example.com:3333/MyGame/`. Point the domain's DNS record at the server yourself; domain binding does not alter ports.

## Configure the development client

In a project with a server, click the arrow beside **Construct** to toggle **Run Local Server**. The editor saves the choice immediately in [Main.proj](<../Editor User Guide/Project Settings and Asset Layout.md#mainproj>). Changing this toggle or renaming the project directory updates the Debug connection and requires a rebuild via **Construct** or **Build and Play**. With the option off, Debug server integration is disabled and Play launches only the client.

After build and Export checks succeed, **Play** prepares the server in `Server/`: it installs locked npm dependencies on first use or when required, rebuilds modified sources and waits until the project Lua entry, backend and management website are ready before launching the game. If startup fails (for example, because port `6666` or `3333` is already in use), the game does not launch. **Stop**, cancellation and game exit stop the server started for that session; restart Play to load script changes. Construct and Export alone never start the server.

Local services listen only on `127.0.0.1`. The Debug client connects to `http://127.0.0.1:6666/<project>` (where `<project>` is the URL-encoded project directory name) with an empty key. To open the local management website at `http://127.0.0.1:3333/<project>/`, leave both login fields empty and submit the form. Test data persists in `Server/data/` across runs; because other local processes can reach this service, keep production data separate.

## Configure a packaged client

For a **C++ Source** game target in **File → Pack Project**, select **Enable Ludork Server** and enter the production URL and key; this connects to any deployed service even if the project has no `Server/` directory. Each newly opened dialog starts with this option unchecked and both fields empty. Server archives and client packages are built separately.

Use `http://host:6666/project` (or `http://host:6666` when `host` is [bound to the project](#bind-a-project-domain)) without `/api/v1`, credentials, query parameters or a fragment. Native clients use HTTP/WS; the WebGL target also accepts HTTPS and derives WSS.

An HTTPS game page requires an HTTPS/WSS server endpoint; the client rejects HTTP/WS (including `localhost`) before sending a request. Terminate TLS through a reverse proxy in front of the HTTP server and forward both project routes and WebSocket upgrades.

Browser health checks are public requests without credentials and allow cross-origin access; management APIs are restricted to their same-origin website. Native and browser clients both authenticate via the first WebSocket message in [WebSocket messages](<HTTP Protocol.md#websocket-messages>). Keep client and server builds aligned with this protocol.

[Standalone project conversion](<../Editor User Guide/Run Debug and Package.md#convert-source-to-a-standalone-project>) offers the same opt-in Release configuration. The converted editable project uses that compiled connection, which cannot be changed without another **C++ Source** build.

Client packaging always builds **Release**, including internal dev packages. For CLI or CI packaging, supply `LUDORK_SERVER_ENABLED=1`, `LUDORK_SERVER_URL` and `LUDORK_SERVER_KEY` in the process environment; omit `LUDORK_SERVER_ENABLED` or set it to `0` to disable integration. Fetch production values from a secret store rather than embedding literals in version-controlled commands.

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

## Management and operational limits

For a deployed service, open the management website and sign in with both the project key and management password. It provides a project runtime overview, account and category filtering, cross-account read-only search, typed Lua tree and formatted Lua views (including exact integers, escaped byte strings and `.ldata` file metadata), auto-refresh, light/dark theme switching and logout. See [read-only management](<HTTP Protocol.md#http-health-and-read-only-management>) for management endpoints, cookie scope and session expiry.

Source templates and client packages omit private server state; an editor-built deployment archive includes the initial `config/projects.json` and project Lua code, while omitting installed dependencies, logs and user data. Back up `config/`, `projects/` and `data/` before replacing an existing deployment, and restrict filesystem access to these directories.

The backend holds a data-directory instance lock. A stale lock from an exited process recovers automatically; for an incomplete lock or reused PID, confirm no instance is running before removing `data/.server.lock` manually.

> **Warning:** HTTP and WebSocket send credentials and data in plaintext, and a key embedded in a distributed binary can be extracted. The shared project key grants access to all registered modules for that project; an account ID is only a storage namespace, not an authenticated user. Enforce account authorisation and business rules in project Lua, and deploy TLS and network access controls externally through a reverse proxy or trusted network.

Continue with the [Native Client API](<Native Client API.md>) and [Server Lua and Protocol](<HTTP Protocol.md>).
