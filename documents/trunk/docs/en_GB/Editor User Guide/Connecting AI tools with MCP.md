# Connecting AI tools with MCP

The Model Context Protocol (MCP) lets an AI client call the installed Ludork editor. Each local connection uses standard input and output (`stdio`) and targets one project. If the project is already open, the client sees the same working copy, including unsaved edits.

## Connect a project

In **New Project**, select **Install AI development guide and MCP configuration** for either project type. This optional setting defaults to off. It adds `AGENTS.md`, a `CLAUDE.md` symbolic link to it, task prompts in `AgentPrompts/` and read-only connection settings for Codex and Claude Code. If the volume or account prevents link creation, Ludork keeps the project and shows the command to create the link later.

For an existing project, add the relevant entry below to its client configuration. Preserve any other servers. Replace both absolute paths. On macOS use the executable inside the application bundle. On Windows use the installation's top-level `Ludork.exe`. The generated settings are ignored by Git because they contain local paths. Update them if you move the editor or project, then reconnect.

**Codex** uses `.codex/config.toml`.

```toml
[mcp_servers.ludork]
command = "/Applications/Ludork.app/Contents/MacOS/Ludork"
args = ["--mcp", "--project", "/Users/me/Games/Tower/Main.proj"]
```

**Claude Code** uses `.mcp.json`.

```json
{
  "mcpServers": {
    "ludork": {
      "type": "stdio",
      "command": "C:/Tools/Ludork/Ludork.exe",
      "args": ["--mcp", "--project", "C:/Games/Tower/Main.proj"]
    }
  }
}
```

After approving the local server in your client, try asking it to “Read the Title UI in this project and list its controls without changing anything.” The client can call `ludork_capabilities` to discover the version, permissions, sections and tools without opening a window. The first project call starts or connects to the desktop editor and opens `Main.proj` if needed. Check `ludork_project_status` to confirm the project.

## Choose permissions

By default the client can inspect the project, validate data, search code and documentation, read recent logs and inspect paused Blueprint values. Give access only to a trusted client. To enable more operations, append arguments to `args`, for example `"--allow", "edit,run"`, and reconnect.

| Option | Effect |
|---|---|
| `--allow edit` | Change resources, use history, manage files and save all project changes. |
| `--allow run` | Build, export, package for WebGL, export Xcode projects, launch or stop the game, monitor performance and control the Blueprint debugger. These actions can execute project code and plug-in hooks. |
| `--allow edit,delete` | Also preview and confirm file deletions. `delete` requires `edit`. |
| `--import-root <absolute-directory>` | Allow media imports from this directory with `edit`. Repeat for each source folder. |
| `--allow-plugin <id>` | Allow registered tools from this plug-in. Repeat for each exact manifest ID. Each tool still requires its operation permissions. |

When a C++ Source project needs generated files on opening, automatic preparation requires `run`. For `preparation_required`, open the project in Ludork to complete preparation or reconnect with that permission. Confirm compiler changes in the editor.

Plug-in tools are disabled by default. For example, add `"--allow-plugin", "Example.UiTools"` to `args` and reconnect to allow this plug-in's read tools. Add `"--allow", "edit"` for its editing tools. This also enables built-in edits and edits from other allowed plug-ins. Only allow trusted plug-ins. Their code runs with the editor's privileges.

Before the first project call, `tools/list` shows only built-in tools. After `ludork_project_status` connects, Ludork adds eligible tools from loaded global and current-project plug-ins and notifies the client if the list changed. If the client still shows the old list, check `ludork_capabilities` again on the same connection. Compare `allowedPlugins` (authorised IDs) with `tools` (available names and permissions), then ask the client to refresh `tools/list`. Reconnect to the project after an editor restart. See [Registering MCP tools](<../Plug-in Development and Installation/Registration and Hook Reference.md#mcp-tools>).

## Review and save edits

To check editable fields, call `ludork_resource_schema` with `{"section":"Particles"}`, for example. The result includes field types, constraints and an example. Supply an existing `key` to narrow the result. Without one, `Configs` and `TextConfigs` group their fields by configuration or type in `variants`. You can skip this lookup if you know the fields. Use `ludork_resource_validate` to check actual values.

For resources, assets and UI controls, `offset` starts at 0 and `limit` defaults to 50 (maximum 200). Search with `query`, then read the selected source `path` or documentation `key` from `startLine` (first line 1). Source search skips files larger than 1 MiB, the server directory and build outputs.

1. Find an entry with `ludork_resource_list`. For `Data/UI/Title.json`, pass `{"section":"UI","key":"Title"}` to `ludork_resource_read`. Use `ludork_ui_controls` for available controls, `ludork_api_search` for declarations and `ludork_source_search` for local examples or `ludork_docs_search` for the online manual matching the editor version and language.
2. Check proposed fields with `ludork_resource_validate`. Include the latest project `revision` with every edit, including file operations. Send `changes` to `ludork_resource_edit`. Omitted fields stay unchanged. Supply complete arrays and subtrees when replacing them. Use `ludork_resource_create` for a new resource or `ludork_resource_batch` for an ordered group that must succeed together.

   For [Actor component data](<../Lua and Blueprint Scripting/Blueprint Scripting/Metadata Schema and Decorators.md#named-actor-components>), call `ludork_resource_schema` with `{"section":"Blueprints"}`. Inspect the available types, members and uniqueness rules. Include the Blueprint `key` to see its effective components. Supply the full `components` array when adding or editing local entries. Use `componentOverrides` for inherited members. For a map Actor, send the full dictionary of member overrides under `overrides.componentOverrides` with `ludork_map_actors`. A member with `blueprintOnly: true` can be set in a Blueprint but cannot be overridden on a map instance.

   With `edit` permission, call `ludork_blueprint_component_rename` with `key`, `name`, `newName` and the current `revision`. For deletion, pass `key`, `name` and `revision` to `ludork_blueprint_component_delete_preview`. Review the child Blueprints and map instances that will lose overrides. Within two minutes, send those same three arguments and the single-use `confirmation` to `ludork_blueprint_component_delete` on the same connection. If the project changes, request a fresh preview. Both `ludork_resource_edit` and `ludork_resource_batch` must preserve each existing component’s name and type. They cannot rename, remove or change the type of an existing component by replacing the array.

   For `Particles`, submit the complete `tracks` array (including `distortion`, `curves.distortion`, `ribbon`, `curves.width` and `curves.progress` where used) and the complete `soundTracks` array when changing sound events. Keep track names unique across both arrays and use `/Game/Assets/` paths for images and audio; see [screen distortion](<Common Particles.md#screen-distortion>), [ribbons](<Common Particles.md#ribbons-and-trails>) and [sound tracks](<Common Particles.md#sound-tracks>).

   `ludork_resource_validate` and `ludork_resource_edit` validate the [path and image extension](<Common Particles.md#authoring>) of every non-empty texture (including `distortion.texture`), and verify that regular textures, audio files and enabled `texture`-mode displacement maps exist on disk. They also validate active curve references and types—`curve` for scalar channels and `vector4Curve` for gradients—including `curves.distortion` whenever a `distortion` object is present, even if disabled. Unresolved references in inactive colour modes do not block edits. Preview backgrounds, distortion comparison, guides, test motion and muting are local preview controls outside MCP resource edits.

   Edit `GameVariables` individually. `ludork_variable_delete` removes a variable in memory with `edit` permission. For map editing use `ludork_map_layers`, `ludork_map_paint`, `ludork_map_actors` and `ludork_world_place`. Removing a layer removes its tiles and Actors. Assign map materials through `Tilesets` and `AutoTiles`; edit material graphs in `Materials` and run **Export** to generate `compiledContent`.

   For [instanced sprites](<Actor Components/InstancedSprite.md>), declare an entry with `"name":"Trees"` and `"type":"Engine.InstancedSpriteComponent"` in `components`. Put the atlas, material and sprites in that entry’s `attrs`. To clear the list on a map Actor, set `"Trees":{"instances":[]}` inside `overrides.componentOverrides` and keep any other overrides. A replacement list must be complete. A 32 × 64 area at the atlas origin uses `"textureRect":[[0,0,32,64]]`. Omit runtime IDs. Validation checks atlas bounds and shared material parameters. Search for `Engine.Actor.findComponentByName` and `Cast.Engine.InstancedSpriteComponent` with `ludork_api_search`. Use the group name as the lookup argument and check the Cast result before using it as a method receiver.

   With `edit` permission, `ludork_map_replace_region` replaces terrain and Actors in one undoable edit to the working copy. Supply `revision`, map `key`, visible `terrainLayer` and `actorLayer` (they may match), the bound `tileset`, and `region` with zero-based `x`, `y`, `width` and `height`. Supply `tiles` as rows covering that rectangle, using `-1` to clear a tile. The operation clears AutoTiles there and **removes all Actors and their overrides in that region on the Actor layer**. Each entry in `placements` needs `blueprint` and absolute map coordinates `x`, `y`. An empty array leaves the region cleared of Actors.

   Optionally pass the preview’s map `baseRevision` to reject a stale candidate. With `requireOpenGround: true`, cleared cells must be open, adjacent cleared cells must allow movement between them, and painted cells must block movement. Success returns `key`, `region` and the number of Actors `placed`. Review and save separately.
3. Project calls return `revision` and `data` on success or `error` and `message` on failure. Read the new state after a `revision_conflict` or interrupted connection before retrying. For `ludork_history`, use `action` set to `undo` or `redo` and the `section` and `key` from the changes list. Editor history barriers still apply.
4. Run `ludork_project_validate` and review the full `ludork_project_changes` result. Pass its revision to `ludork_project_save` on the same connection. [Global Save](<Start Page Workspace and Shortcuts.md#editing-and-saving>) writes **all pending changes**, including other people's edits.

## Manage files

Browse each folder with `ludork_asset_list`. File tools take project-relative paths including extensions, such as `Assets/Icons/key.png`. Inside resource data the corresponding reference is `/Game/Assets/Icons/key.png`. Check `ludork_file_references` and search source for handwritten paths.

Use exact spelling and case for project paths. MCP rejects links, path traversal and path segments that start or end with a dot, contain surrounding whitespace, or match the [reserved name rules](<../Getting Started/Project Templates.md#template-reference>).

- `ludork_file_import` takes an authorised absolute `source` and an unused `path` under `Assets/`. Imports, media copies and `ludork_file_create_directory` write to disk immediately.
- `ludork_file_copy` and `ludork_file_move` take a single `path` and full `destination`. `ludork_file_rename` takes a filename in `name`. Keep the extension. Managed copies, moves, renames and recognised reference updates await Save.
- `ludork_file_delete_preview` checks current and saved references. Review the affected path and unsaved edits. Pass the same `path`, `revision` and single-use `confirmation` to `ludork_file_delete` within two minutes on that connection. **Deletion is immediate and cannot be undone in the editor.** It recycles the last saved file and discards unsaved edits. Never-saved resources have no recoverable copy. [File Explorer restrictions](<Start Page Workspace and Shortcuts.md#file-operations-deletion-and-reference-tree>) still apply. Delete maps and worlds through Map List.

## Run a project

`ludork_project_start` uses saved data. Resolve `save_required` before starting a task. Pass one `operation` at a time in [build order](<Run Debug and Package.md#construct-export-and-play>) — `construct` for C++ Source when needed, `export`, then `play`. A stale build or export stops Play with `BuildRequired` or `ExportRequired`.

For `play` only, `{"operation":"play","liveDebug":true}` enables [Live Debug](<Run Debug and Package.md#live-debug>) for one run in **Individual Window**. Set `liveDebug` to `false` to disable it for that run. Omitting it uses the project setting. Neither override changes `Main.proj`. Using `true` in embedded mode returns `unsupported`.

On Windows or macOS, `ludork_project_start` with `run` permission can package a C++ Source project. For example, `{"operation":"ios-xcode","enableVirtualJoystick":true}` exports an iOS project with the on-screen joystick. The editor runs Export and before-Pack hooks, then writes to the project's `dist` directory using the saved release version and Dev setting. Credentials and custom output paths are not accepted.

The following packaging operations accept `compileLua`. The optional packaging flags are boolean and default to `false`. Passing an unsupported flag returns `invalid_arguments`.

- [`web-pack`](<Run Debug and Package.md#webgl>) also accepts `enableVirtualJoystick` and `enableH5motaApi` for [h5mota integration](<h5mota API Integration.md>). Ludork Server stays disabled.
- [`macos-xcode` and `ios-xcode`](<Run Debug and Package.md#xcode-projects>) also accept `encryptShaders`, `encryptData`, `encryptSaves` and `useLdPak`. Of these two, only `ios-xcode` supports `enableVirtualJoystick` and `enablePerformanceMonitor`. Configure signing and any server connection on the build Mac.

Use the returned `taskId` with `ludork_task_status` and check `finished` and `success` for completion. During Play, `connected` indicates that the editor can communicate with the game. Read `ludork_task_logs` using `nextCursor` as the next `cursor`. The editor keeps the latest task and up to 2,000 recent lines of 4,096 characters each, returning up to 100 lines per page by default (maximum 500); `truncated` is true when earlier lines have dropped out of the buffer. Call `ludork_task_cancel` with that ID to cancel preparation or packaging, or to stop the game.

### Monitor a running game

All four tools require `run` and share the editor's [Performance Monitor](<Start Page Workspace and Shortcuts.md#attach-to-a-mobile-game>). Device monitoring works independently of a local Play task.

Only C++ Source projects support device monitoring. In Standalone projects, `ludork_performance_status` can inspect local Play, while scan, attach and detach return `unsupported` without opening the monitor or contacting devices.

1. `ludork_performance_scan` opens the monitor and returns `status`, `diagnostics` and `targets` for the current project. Each target provides `targetId`, `platform`, `device`, `applicationId` and `version`; use `targetId` to attach within 60 seconds and before another scan.
2. Pass the chosen `targetId` to `ludork_performance_attach` while the game is already running. It returns the current monitor status, or `stale_target` if the target expired or became unavailable (scan again).
3. `ludork_performance_status` reports `state` (`closed`, `local`, `pending`, `attached` or `detached`). While the monitor is open, it also returns `status`, `targetId`, `source`, `droppedBatches` and `summary`. After detaching, `targetId` becomes `null`, while `source` still identifies the device and game version shown in the graph.
4. Pass the active `targetId` from the status to `ludork_performance_detach` before scanning for another game. Detaching returns the updated status, keeps the game running and preserves the graph; passing an inactive or mismatched ID returns `stale_target`.

`summary` covers the latest five seconds of samples even when reviewing history, and is `null` if that window contains no valid interval. `frameCount` and `intervalCount` count frames and valid intervals respectively, and `averageFps`, `minimumFps` and `maximumFps` are computed over those valid intervals. For the latest complete interval, `summary` also reports `timeSeconds`, `fps`, `intervalMs`, `activeMs`, `memoryMiB` and `targetFps` (the last two are `null` when unavailable).

Scanning or attaching returns `busy` if the monitor is already connected to a device or processing another request; attaching also returns `busy` if another monitor connected to the game after the scan (wait for that session to end and scan again). Closing the monitor during a scan, attach or detach operation can return `monitor_closed`.

### Debug Blueprints

The tools share the editor's [Blueprint debugger](<Run Debug and Package.md#blueprint-debugger>). Breakpoints, hit rules and watches persist in the project’s [debugger settings](<Run Debug and Package.md#debugger-settings>). Use graph keys without `Data/` or `.json`, in the form `Blueprints/<key>`, `CommonFunctions/<key>` or `General/<type>/<member>`.

In `General/<type>/<member>`, keep the type path unchanged. Escape only the member ID. Write `%`, `/` and `\` as `%25`, `%2F` and `%5C` respectively. For IDs equal to `.` or `..`, use `%2E` or `%2E%2E`. For example, member `A/B` of type `Item` has the key `General/Item/A%2FB`.

Use the event's exact name and the zero-based node and pin indices in the current graph. For example, in Magic Tower's `General/Item/BreakWall` graph the `IF` node in `onUse` appears as `#4` in the debugger. Pass `node` as `3`.

| Tool | Permission | Required arguments for every call |
|---|---|---|
| `ludork_blueprint_debug_status` | `read` | None |
| `ludork_blueprint_breakpoint` | `run` | `sessionId`, `runId`, `action` |
| `ludork_blueprint_debug_control` | `run` | `runId`, `action` |
| `ludork_blueprint_debug_values` | `read` | `runId`, `pauseId` |
| `ludork_blueprint_debug_watch` | `run` | `sessionId`, `runId` |
| `ludork_live_component_read` | `read` | `runId`, `mapContext`, `instanceId` |
| `ludork_live_component_edit` | `run` | `runId`, `mapContext`, `instanceId`, `component`, `member`, `operation` |

Read status first. It returns the project `sessionId`, connection `runId` (empty before Play), instance filter, available instances, breakpoints with `hitMode`, `hitEvery` and `hitCount`, watches, pause state, stack and up to 100 recent execution edges.

The flags `muted`, `breakOnError` and `canPause` show which controls are active or available. Wait for `connected` and `synchronized` before triggering a breakpoint. Reconnecting changes `runId`. If the project closes during a pause, resume or step request, the tool returns `project_closed`. An obsolete `runId` gives `stale_session`. Read status again after a step or on `stale_session` or `stale_pause`. Preserve 64-bit integers for numeric IDs, references and cursors.

#### Inspect and edit live components

Wait for `liveEditable` in `ludork_blueprint_debug_status`. Use its `runId`, `mapContext` and an Actor’s `instances[].id` as `instanceId`. Pass these three arguments to `ludork_live_component_read` to get component names, types, supported values and list summaries. A map change invalidates the old context.

For a page, also pass `component` and `member` (`instances` for sprites or `items` for a billboard). Use a zero-based `offset` and a `limit` of 1–64, default 32. Each row has an `id` and a `value`. Pass that ID as `rowId` to locate the current page for that row.

`ludork_live_component_edit` affects the running game. To change an emitter, set `member` to `resource` and `operation` to `set`. Send `"changes":{"resource":"Smoke"}` or use `""` to clear it. For a list, `add` appends a default row without a row ID. The operations `set`, `duplicate`, `up`, `down` and `remove` require `rowId`. Only `set` takes `changes`, with exactly one field such as `{"visible":false}` or `{"text":"Market"}`.

Use the returned page and `selectedId` after an edit. Removing the last row keeps the component and returns `rows: []` with `count`, `offset` and `selectedId` all set to `0`.

If a read returns `selectionLost` or an edit fails with `stale_item`, read the list again and select a current row ID. For `stale_session` or `actor_missing`, refresh `ludork_blueprint_debug_status` and check the intended Actor.

A `live_read_failed` error means the current data could not be read. After `live_edit_failed`, cancellation, a timeout or a disconnect, an edit sent to the game may already have taken effect. Check its result before retrying. Repeating an unconfirmed insertion could add a second row.

#### Manage breakpoints

While idle, the editor applies pending input to the working copy before checking a node, without saving the project. For `enable`, `disable` or `remove`, supply either `graph`, `event` and `node`, or the current `breakpointId` from the entry's `id`. Use the ID for unbound entries.

To set a [hit rule](<Run Debug and Package.md#hit-counts-and-bulk-actions>), use `enable` or `disable` with a node. Omitting `hitMode` preserves the existing rule. Use `always` without `hitEvery`, or `nth` or `every` with `hitEvery` from 1 to 2,147,483,647. Read the new ID after changing a rule.

Use `mute`, `unmute`, `enableAll`, `disableAll` or `clearAll` without a target or rule. `clearAll` immediately removes every breakpoint in the project and keeps watches.

#### Control execution

| `action` | Additional arguments and effect |
|---|---|
| `pause` | None. When `canPause` is true, request a stop before the next matching execution node. Poll until `paused` is true. |
| `breakOnError` | Pass `sessionId` and the boolean `enabled`. Also available before Play. |
| `observe` | Set `graph` to trace one graph, or to an empty string to clear the MCP trace selection. |
| `instance` | While running, set `instanceId` to the selected entry’s `id` in `instances`, or to an empty string for all instances. |
| `continue`, `into`, `over`, `out` | Pass the current `pauseId`. Only `continue` resumes an error pause. |

At an [error pause](<Run Debug and Package.md#break-on-error>), the instance filter determines where execution stops. Status provides `pauseError`, `errorStage` (`input`, `call` or `execution`) and `errorPin` (zero-based, or `-1` if unknown). Continuing propagates the error.

#### Read and watch values

For `ludork_blueprint_debug_values`, omit `frameId` to inspect the innermost visible frame. The tools read captured values only and cannot evaluate Lua expressions.

- **Root values:** Use `offset` (default 0) and `limit` (default 100, range 1–200) to read rows already loaded. The response includes `total`, the number of rows currently loaded. A row with `unevaluated: true` has no computed value.
- **Expand a value:** Pass a positive `reference` from that frame, omitting `offset` and `limit`. A row with `scope: "more"` gives access to more roots. For another page, send a positive `next` as `cursor` with the same reference. Stop when `next` is 0. References and cursors are valid only for the current pause. Leaving that pause or disconnecting cancels pending page requests.
- **Watch a root:** With `ludork_blueprint_debug_watch`, supply `pauseId`, optional `frameId` and `valueIndex`. Add the row's zero-based position to the returned `offset` or, for additional roots, `rootOffset`. Rows with scope `item` or `more` cannot be pinned. To remove a watch, add only its zero-based `watchIndex` from status to the required arguments.
