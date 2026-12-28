# Build, export, play and diagnose

> Verify [feature] by [reproduction steps]. Observe [expected result], collect relevant diagnostics, and stop the test game when finished.

1. Call `ludork_project_status` and `ludork_project_validate`. Inspect the entire `ludork_project_changes` result. If saving is authorised, pass its current `revision` to `ludork_project_save`. A global save includes work in other editor windows for this project. On `save_required` or a version conflict, review the changes again.
2. Use `ludork_project_start` with one `operation` at a time. Choose `construct` for the first C++ Source build or changed native inputs. Standalone skips this step. Choose `export` for the first export and whenever saved inputs require it. Choose `play` after the required steps succeed.
   - On Windows or macOS, use `web-pack`, `macos-xcode` or `ios-xcode` to package a C++ Source project. Each runs Export and the package hooks, then writes to `dist` with the saved version and Dev setting. All three accept `compileLua`. Only `web-pack` and `ios-xcode` accept `enableVirtualJoystick`. Only `ios-xcode` accepts `enablePerformanceMonitor`. All optional flags default to false.
   - `macos-xcode` and `ios-xcode` export a project for Xcode and CMake on a Mac. They also accept `encryptShaders`, `encryptData`, `encryptSaves` and `useLdPak`. Leave signing and any Ludork Server configuration to the build Mac. Never pass credentials or output paths.
   - `web-pack` builds WebGL with server integration off. Only this operation accepts `enableH5motaApi`. Enable h5mota only when requested. The game's `APP_NAME` must match the work's registered name on h5mota. Use simulated responses for tests to avoid submitting real statistics or scores.
3. Check `ludork_task_status` with the returned `taskId` for progress, connection readiness and outcome. Read `ludork_task_logs` incrementally by passing `nextCursor` as the next `cursor`. Capture the first actionable error before starting another task, as only the latest task is retained. A task ID confirms acceptance only. On failure, examine the named resource, node or compiler input before retrying.
4. Exercise the requested behaviour if interaction is available. For plug-in tasks, use a connection authorised for the same plug-in and check the completed task's `output`. Use `ludork_task_cancel` for the specific running test or preparation task and confirm its final state. Keep unrelated sessions intact.
5. Report the operations that actually completed, observed results, useful log excerpts and any unverified steps. Omit credentials and private paths.

## Device performance

All performance tools require `run`. Use `ludork_performance_status` to inspect the shared Performance Monitor, including local Play. In Standalone projects, scan, attach and detach return `unsupported` even if the project has a `projectId`.

For C++ Source projects, use `ludork_performance_scan` to find running builds packaged with **Allow performance monitoring**. Windows supports Android. macOS supports Android, HarmonyOS and iOS. Scanning opens the monitor without installing or starting the game. A ready iOS device running no matching game adds no target or warning.

Pass the authorised device’s `targetId` to `ludork_performance_attach` within 60 seconds. Rescan on `stale_target`. If another monitor connects first, the call returns `busy`. Leave that session intact and rescan after it ends.

Check `ludork_performance_status` for the latest five seconds of samples and the dropped batch count. A `null` summary means that range has no valid frame interval. Report device and emulator measurements separately. End your subscription with `ludork_performance_detach` and the same `targetId`.

## Blueprint debugging

1. Read `ludork_blueprint_debug_status` for the current project session, connection, instance filter, hit counts, breakpoints and watches. The project's `EditorCache` retains breakpoints, their enabled states and rules, and pinned watches for the saved graph. A node added and then discarded has no saved target. Preserve the user's settings and remove only your temporary entries.
2. With run permission, use `ludork_blueprint_breakpoint` with the current `sessionId`, `runId` (empty before Play), graph, event and zero-based node. For a high-frequency event, enable the breakpoint with `hitMode` set to `nth` or `every` and a positive `hitEvery`. Counts combine matching instances and reset when the filter changes. Use the current `breakpointId` for an unbound entry. Temporary `mute` and `unmute` preserve individual settings. Use `enableAll`, `disableAll` or `clearAll` only for an explicit batch request.
3. Start the authorised Play task with `liveDebug: true` in Individual Window mode. This option applies to one run. Use Export to refresh outdated debug programs. Wait for `connected` and `synchronized`. With `ludork_blueprint_debug_control`, use `observe` for recent execution edges, `instance` to restrict debugging to one object, or `pause` with the run ID to stop at the next matching execution node. To catch errors, use `breakOnError` with the session ID, run ID and `enabled`.
4. At a pause, read `ludork_blueprint_debug_values` with the current run and pause IDs and an optional frame ID. Supply a returned positive `reference` to expand a value, then pass a positive `next` as `cursor` for another page. For additional roots, `rootOffset` gives the absolute index of the first row. Use `ludork_blueprint_debug_watch` to pin a root by absolute index or remove a watch by its current index.
5. Ordinary breakpoints stop after input evaluation and before the call. At an error pause, inspect `pauseError`, `errorStage`, `errorPin` and the stack. An error from another instance can stop at the selected caller when it propagates there. Unevaluated inputs differ from explicit nil values. Only `continue` is available and propagates the error. At other pauses use `continue`, `into`, `over` or `out` with the current run and pause IDs.
6. Read status again before acting. A resumed game invalidates outstanding value pages. On `project_closed` wait for the intended project to reopen. On `stale_session` check the new connection and its run ID. Never replay stale commands or reuse a previous pause's references.

## Live component members

While Play is running, wait for `liveEditable` in `ludork_blueprint_debug_status`. Use its `runId`, `mapContext` and the selected Actor's `instances[].id` as `instanceId` in `ludork_live_component_read`. Supply an exact `component` name and a list `member` (`instances` or `items`) for a page of 1–64 rows. Use the returned row IDs, including when two rows look identical.

With run permission, `ludork_live_component_edit` accepts one operation. To change an emitter, set `member` to `resource`, `operation` to `set` and `changes` to `{"resource":"Smoke"}` or `{"resource":""}`. To update a list row, supply `rowId` and one changed field such as `{"visible":false}`. Other list operations are `add` (no ID), `duplicate`, `up`, `down` and `remove`. Removing the last row returns an empty page with `selectedId` set to `0`. These operations affect live instances only. Normal game saves can still capture gameplay changes.

On `stale_session` or `actor_missing`, refresh `ludork_blueprint_debug_status` and verify the intended Actor. On `stale_item` or `selectionLost`, read the list again and choose a current ID. A failed read (`live_read_failed`) gives no current state. After `live_edit_failed`, cancellation, timeout or disconnection, a dispatched edit may already have taken effect. Inspect the target before deciding what to do and never replay an uncertain write automatically.
