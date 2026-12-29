# Run, Debug and Package

Build, export, run, live-debug and package Ludork projects from the main editor toolbar or command-line tools. This guide covers desktop, mobile and WebGL builds, Windows compiler management, Lua hot reload and release signing.

## Construct, Export and Play

The main toolbar orders its workflow actions as **Construct → Export → Play**. Standalone projects hide **Construct**.

| Action | What it does | When to run |
|---|---|---|
| **Construct** | Saves the project and builds the Debug executable, native bindings and preview runtime without launching the game. | C++ Source projects before the first Play, and after native C++ or binding changes. |
| **Export** | Saves the project, runs Export plug-in hooks and generates runtime Lua, declarations and material programs from saved project data. | Before the first Play, and after changes to Blueprints, materials, Common Functions, node metadata, General Data, animations, particles, UI assets, localisation workbooks, exported files or the generator. |
| **Play** / **Stop** | Launches the game after validation. Becomes **Stop** while preparing or running to cancel preparation or terminate the game. | After the first successful Export (and Debug build for C++ Source). |

A bare CMake build does not enable **Play**; build Debug through **Construct** or `ludork-toolchain build native-build`. A failed or cancelled Export does not count as a successful export, and any export failure blocks **Play**, game packaging and Standalone conversion until the first validation, hook or generation error is resolved.

- **Save** writes changes to the project's source files, including the Game Variable Manager's Lua pair. **Export** refreshes runtime modules and embeds generated Lua in the corresponding JSON files; see [Blueprint compilation](<../Lua and Blueprint Scripting/Blueprint Scripting/Execution Flow Events and Variables.md#blueprint-compilation>).
- For a full export from the command line, run `Ludork --export-project <project-directory>` after saving your source files. This runs the configured Export hooks and writes the editor export record on success. The lower-level `ui-assets generate` command generates UI files only.
- For AI clients, [run a project with MCP](<Connecting AI tools with MCP.md#run-a-project>) describes how to start operations on saved data and follow their logs.
- **Materials and previews:** Export generates GLSL for each material; see [Exporting materials](<Materials.md#exporting-materials>). Preview runtime setup is covered in [PreviewHost: Build, Publish and Troubleshooting](<../PreviewHost/Build Publish and Troubleshooting.md>).

### Automatic preparation on project open

When opening a C++ Source project, the editor checks generated native bindings, build and preview outputs, and exported project data, UI and plug-in files before validating project data. Missing files or preparation records automatically trigger a Debug build followed by Export using the files already on disk, without saving partially loaded project data. The editor also rebuilds and exports if the Debug record lacks a boolean `standalone` field or its value is `true`.

If those files are present and the last Export succeeded, the editor repairs missing or damaged `compiledContent` by running **Export** alone whenever the saved inputs and dependencies still match that export. If you edited a graph or dependency, open the project and run **Export** manually when ready. With current native outputs and a successful Export record, a material parse error alone does not trigger **Construct**.

A progress dialog tracks the active step, and full logs are written to `~/Ludork/Log/<project-key>/Ludork.log` (keyed by the project's absolute path).

If a Blueprint or material graph fails to compile during automatic Export, the editor reports the error and opens the project so you can fix the graph and export again. It skips unreadable material JSON files and leaves them untouched. Build and export tool failures stop the project from opening and show the log path.

Source edits alone do not trigger automatic rebuilding on open. **Deleting `EditorCache` also deletes the project's [breakpoints and watches](#debugger-settings).** C++ Source projects repeat preparation the next time you open them. Standalone projects require an explicit Export before Play.

If generated files exist but Blueprint fields or map Actor overrides fail schema validation, the editor offers **Rebuild and Export Project**. Confirm to rebuild, export, reload and validate once more; choose **Cancel** to exit the application. Errors persisting after that attempt appear in the standard invalid-data dialog without repeating the prompt. Invalid JSON alone does not trigger this recovery.

### Incremental Play, locks and window modes

After the first successful build and export, **Play** offers **Build and Play** or **Export and Play** when relevant files have changed; cancelling or failing either step aborts launch. Lua, UI JSON, game data and localisation edits require no native build.

- **Editing locks:** Construct, Export and Play preparation disable repeated actions, open document editing, Undo/Redo and editing shortcuts until completion. Natural exit, cancellation and failures restore editing; closing the project cancels active preparation.
- **Progress feedback:** An animated indicator appears on the toolbar during preparation, Construct, Export and Pack (hover for the active step) without switching away from the active tab; open **Console** manually to view logs. Saving and reference checks use the shared [editing progress dialog](<Start Page Workspace and Shortcuts.md#editing-and-saving>).
- **Individual Window:** Opens a separate game window while keeping the selected map or world visible in the editor. Project editing stays locked during Play. [Live Debug](#live-debug) permits Blueprint debugging and changes to the running game. Console, [Performance Monitor](<Start Page Workspace and Shortcuts.md#read-frame-timings>) and Help remain available.
- **Embedded mode (Windows only):** Displays the runtime inside the editor and locks the game viewport layout. Other platforms always use an individual window. An unavailable Windows embedded handle fails with `EmbeddedHandleUnavailable`.

In either window mode, **Play** automatically loads the [desktop bridge](<../Native C++ Development/Build and Module Layout.md#module-architecture>) (`LudorkEditorBridge`), enabling Console commands, Lua hot reload and local performance monitoring even with Live Debug off. Starting the game directly loads neither the bridge nor the debugger.

If a required module is missing or incompatible, **Play** cannot start: run **Construct** for a C++ Source project, or update the runtime and its modules together for a Standalone project.

## Windows project compiler

Windows C++ Source projects store their native compiler in [Main.proj](<Project Settings and Asset Layout.md#mainproj>). Click the arrow beside **Construct** and choose **Change project compiler**. The same selector appears in **New Project** and when packaging for Windows or converting Source to Standalone on Windows. Standalone projects neither require nor show compiler selection.

### Supported toolchains and detection

| Toolchain | Detection and requirements |
|---|---|
| **MSVC** | Requires Visual Studio 2022 C++ build tools (including Build Tools installations), not the IDE alone. |
| **MinGW** | Detected from Ludork user data (labelled with its source in parentheses) and saved user/system `PATH`. Requires no specific GCC version, C runtime, thread model or exception model. |
| **LLVM Clang** | Detected from saved user/system `PATH`. Uses `clang-cl.exe` targeting Windows x64 with the MSVC ABI (install separately; the editor provides no download action). See [Build the project](<../Native C++ Development/Build and Module Layout.md#build-the-project>) for required tools. |

Hover over a list entry to inspect its executable path; each compiler appears once. A valid project-configured MinGW or LLVM Clang stays selectable even if removed from `PATH`. Listing reads paths, versions and target architectures without initialising a build environment or compiling a test program. Project creation, compiler switches and builds validate the toolchain and its dependencies; MinGW and LLVM Clang must compile and run a C++20 program.

**New Project** and **Change project compiler** both offer **Get MinGW**, even when another compiler is installed. It downloads the fixed [WinLibs UCRT GCC 14.2.0, 64-bit, POSIX threads, SEH build](https://github.com/brechtsanders/winlibs_mingw/releases/download/14.2.0posix-19.1.1-12.0.0-ucrt-r2/winlibs-x86_64-posix-seh-gcc-14.2.0-mingw-w64ucrt-12.0.0-r2.7z) into `~/Ludork/Toolchains/WinLibs-14.2.0-ucrt-r2/mingw64/`, verifies SHA-256, extracts and validates it, and refreshes the list.

A valid installation shows **Installed**. Cancellation or failure removes only unfinished download and extraction files while preserving any existing installation for retry. Downloading neither changes an existing project's compiler nor modifies system or user `PATH`.

### Switching compilers and build outputs

Switching an existing project's compiler (including via **Pack Project** or between two installations of the same compiler) is unavailable while a build, Export or Pack is running and requires a second confirmation displaying both choices. Cancelling stops no processes, deletes no files and does not save. Initial new-project selection and re-selecting the active compiler skip cleanup confirmation.

1. After confirmation, the editor stops the project's game and all preview hosts, waits for process and file handles to release, and blocks restarts during cleanup.
2. It invalidates native build and preview records and deletes the Windows desktop CMake cache, intermediate native objects, dependency build outputs, launcher and Debug/Release binaries. Sources, assets, saves, existing distribution packages and other platform build directories stay intact.
3. Only successful cleanup writes the new compiler to `Main.proj`. A normal switch requires a fresh **Construct**; a switch confirmed via **Pack Project** continues building and packaging with the new compiler. Preview resumes once fresh build outputs are valid.

> **Warning:** If a locked file or error interrupts cleanup, the editor reports the path without terminating unrelated applications; close the holding application and retry. On cleanup or save failure, `Main.proj` keeps the previous compiler, but deleted build outputs are not restored and must be rebuilt. Closing the dialog after cleanup begins cannot bypass these checks or continue packaging.

All compilers share the same output paths: `build` (CMake), `bin/Debug` and `bin/Release` (executable and runtime libraries), and `build/launcher/<configuration>/Main.exe` (package launcher).

Compiler identity is part of the build state: when the configured compiler disagrees with an existing cache, the editor triggers the same confirmation and cleanup, whereas CLI builds fail rather than silently switching compilers or deleting files. See [Build the project](<../Native C++ Development/Build and Module Layout.md#build-the-project>).

## Server connections

In a C++ Source project created with **Include Server**, click the arrow beside **Construct** to toggle [Run Local Server](<../Simple Server/Deployment and Editor Settings.md#configure-the-development-client>) (checked by default; rebuild Debug after changing it). For game packages and Standalone conversions, [Enable Ludork Server](<../Simple Server/Deployment and Editor Settings.md#configure-a-packaged-client>) configures the Release client connection independently.

## Live Debug

Enable **Edit → Development Tools and Settings → Live Debug** before **Play** to follow Blueprint execution and edit the live map. It is off by default and requires **Individual Window**. Switching to embedded mode clears and disables it. You cannot change the setting during preparation or Play. Construct, Export and Play preparation keep their usual editing locks.

With Live Debug enabled, **Play** loads `LudorkLiveDebug` after the bridge. If the Blueprint debug cache is missing or out of date, run [Export](<../Lua and Blueprint Scripting/Blueprint Scripting/Execution Flow Events and Variables.md#blueprint-compilation>) again.

Opening an existing project does not migrate it automatically. If packaging reports a legacy Live Debug implementation, update the project scripts and native runtime together: delete the old debugging scripts, remove their registration calls from the entry script and map scenes, and move any custom behaviour to the [optional scene and Actor methods](<../Lua and Blueprint Scripting/Lua Runtime and Modules.md#live-debug>).

**File Explorer** lets you browse and locate resources and open Blueprints, Common Functions and General Data for debugging. You cannot create, rename, move, delete or edit project files during Play.

Each Live Debug response is capped at 32 MiB of UTF-8 data, split on character boundaries into at most 4,098 chunks of up to 8 KiB each. The game's outgoing queue enforces a separate 32 MiB cap that counts chunk envelopes, escaping, line breaks and any queued responses, so a response within the per-response limit can still fail to fit in the queue.

### Blueprint debugger

The debugger follows Blueprint event graphs, Common Functions and General Data member ability graphs. It does not step through handwritten Lua or C++ source.

Set a breakpoint before **Play** to catch a startup event, or add one while the game runs. Breakpoint changes take effect without another Export. The editor sends existing breakpoints before the entry script starts. A startup connection failure or a 10-second timeout stops the launch. Debugging works even when no map is editable.

- **Open a graph:** Use an existing graph window or double-click a resource in **File Explorer**. The main window also offers **Database → Common Functions** (`F8`) and **Database → General Data** (`F10`). For a member, choose **Open ability graph**. You can pan and zoom the read-only canvas.
- **Choose an instance:** During execution, opening a resource from **File Explorer** selects **All instances**. **Open** in **Actor Info** selects that live Actor. The instance filter applies to highlights, breakpoints, call stack frames and watched values in all graph windows. If the object disappears, the filter stays on the unavailable instance until you choose another object or **All instances**.
- **Follow execution:** The canvas briefly highlights the nodes and execution wires used, then fades the highlights. **Last executed node** centres the latest matching node in this graph without pausing the game. The button is disabled if no matching trace remains from the last 1.5 seconds.

#### Breakpoints and stepping

To pause without setting a breakpoint, click **Pause** in the main window's Live Debug banner or the graph toolbar. The game runs until the next matching execution node has its inputs ready. This is a one-off request, even if no graph is open. A loop inside a Lua or C++ function that never returns may prevent the game from reaching that node.

Right-click a reachable node with an execution input and choose **Add breakpoint**, or select that node alone and press `F9` to toggle it. A filled dot marks an enabled breakpoint and a hollow dot marks a disabled one. Use the node menu or **Debugger → Breakpoints** to disable, enable or remove it.

An event must be able to reach the node through execution wires or by using its result as an input. The event entry and pure data nodes have no execution input. To inspect a pure result, stop at the node that uses it.

For a breakpoint or a manual pause, the editor opens the graph defining the event and marks the current node with an arrow. **The game pauses after preparing the inputs and before calling the node.** At `IF`, for example, the condition is available before either branch runs. Continuing uses the prepared inputs. Reusing a cached result does not count as another hit.

| Graph window | Shortcut | Behaviour |
|---|---|---|
| **Continue** | `F5` | Resume execution. At an error pause, propagate the original error. |
| **Step over** | `F10` | Run this node and stop at the next execution node in the same call or its caller. |
| **Step into** | `F11` | Enter a called graph, such as a Common Function or parent event. Calls with no graph, including Script Mixins, handwritten Lua and C++, run as one step. |
| **Step out** | `Shift+F11` | Stop at the next execution node in the caller. Requires a visible caller in the current instance filter. |

When a step needs an asynchronous result, **Waiting for the next node** means the game is running while the call waits. An unrelated event cannot complete that step. Another matching breakpoint can interrupt it. The step ends if execution finishes or is cancelled.

While paused, game time stands still. Live map edits, instance changes and Console commands (including `$r`) are disabled. If you close the graph, the main window's pause banner still offers **Current node** and **Continue**. **Stop** ends Play. Losing the debugger connection releases the pause.

#### Hit counts and bulk actions

Right-click an existing breakpoint on the node or in **Debugger → Breakpoints** and choose **Hit count**. **Every hit** is the default. For **Nth hit only** or **Every N hits**, enter an integer from 1 to 2,147,483,647.

Each breakpoint counts actual calls across the selected instances. For example, if two Actors alternate calls, **Every N hits** with N = 3 and **All instances** stops on calls 3 and 6. Selecting just the first Actor counts only its own calls.

- Changing the instance filter, starting another run or reconnecting resets all counters. Changing one rule resets only its counter. Continuing execution and reopening a graph preserve counts.
- **Mute breakpoints** freezes all counters and skips breakpoint stops. **Unmute breakpoints** restores the individual settings. Muting leaves the current pause, manual pauses, stepping and error handling in effect.
- In **Breakpoints**, **Enable all** and **Disable all** change the individual settings throughout the project. Disabled breakpoints keep their counts. Confirming **Remove all** deletes all breakpoints and counts, keeping your watches.

#### Break on error

Enable **Break on error** in the graph toolbar before Play or during a run. During Live Debug you can also use the main window's banner. The option is off by default.

The debugger pauses once per error, before the failing call leaves the stack. This includes pure nodes, input evaluation, argument checks, node calls and resumed asynchronous execution. Check the message, the failing input if shown and the values already evaluated for this call. Input numbers in the error banner start at 1. **Continue** passes the error to the game's usual handler. Stepping is disabled at this pause. Normal cancellation does not trigger an error pause.

Suppose instance A calls B and B fails. With B or **All instances** selected, the debugger stops in B. With only A selected, it stops at A's call to B if the error reaches A. If B handles the error, A does not pause.

#### Inspect values

The **Debugger** panel opens on pause. Select a **Call stack** frame to see its graph and read-only **Variables**, including the current node's pins, event parameters, locals, object attributes and available game variables. **Current node** returns to the actual pause. Selecting a caller does not change where stepping resumes.

Hover over a data pin to see its captured value. **Not evaluated yet** differs from `nil`, `false` and `0`. Right-click a pin or a top-level variable and choose **Watch value** to follow it in **Watches**. A watch can be out of scope when its call is absent from the stack.

Expand a row in **Variables** or **Watches** to inspect a Lua table, a container, a long string or an Actor's own fields. Use **Load more** for further rows. Continuing, stepping, stopping the game, reaching a new pause or closing the project cancels pending page requests. With one instance selected, other Actors show only their identity. Unknown native objects show a summary. Inspection does not invoke custom getters or run nodes again.

The first page for a frame holds up to 512 values. Container previews show up to 12 entries. Further pages contain up to 100 rows. Each pause allows up to 65,536 expandable references. `…` indicates truncation, `<cycle>` a circular reference and `<unavailable>` a value that cannot be read.

Double-click a bound breakpoint or a watch on a node pin, or press `Enter` on its row, to locate the node. `Delete` removes the selected breakpoint or watch.

#### Debugger settings

Ludork saves breakpoints, enabled states, hit rules and pinned watches in the project's `EditorCache/BlueprintDebuggerSettings.json`. **Export** preserves these settings. These changes do not edit the graph, mark the project modified or require another Export. The file is separate from the [generated debugging code](<../Lua and Blueprint Scripting/Blueprint Scripting/Execution Flow Events and Variables.md#blueprint-compilation>). You can open the project even if the settings file is missing or unreadable. If the editor cannot write the file, changes take effect immediately but may be lost when you close the project.

When you reopen the project, Ludork restores breakpoints and pin watches using the last saved version of the graph. It skips nodes you added without saving and nodes whose deletion you saved. You can still undo a deletion while the project is open. Temporarily disconnected nodes keep their entries.

Moving nodes or editing unrelated branches keeps bindings intact. If a target becomes unreachable or the editor cannot distinguish identical nodes after an edit, the entry appears as **Unbound**. Restoring a connection or undoing the edit can restore the binding. If it remains unbound, remove the entry and add it again on the intended node or pin.

**Stop** clears instance IDs, the filter, hit counts, traces and captured values. **Mute breakpoints** and **Break on error** apply only while this project stays open.

### Live map editing

The editor follows the player's current ordinary map or active composite-world child. Manual map switching is disabled. The map is read-only during loading, in world holes, without a live player, when disconnected or while a Blueprint is paused. See [Map and World Previews](<../PreviewHost/Map and World Previews.md#viewport-options>) for viewport display rules.

| Area | Allowed in Live Debug | Locked / read-only |
|---|---|---|
| **Tiles** | Paint, erase, sample and fill on editable layers (same brush as [project map editing](<Tilesets Autotiles and Maps.md#layers-and-painting>)). | Layer structure, visibility, tileset assignment, map properties, world placements and hidden layers. |
| **Actors** | Select and delete live Actors (including the player, runtime-spawned Actors and child Actors); move top-level Actors (cancels active movement routes). | Adding, pasting or duplicating Actors; direct child-Actor movement (including **Actor Info** coordinates). |
| **Actor Info** | Inspect the Actor and its components. Edit supported variables and public component members, including `Optional[T]` when `T` is supported (`nil` or a value of the declared type). | Changing the component list or names, resetting instance overrides, changing the parent class, Blueprint identity or map tags. |

**Actor Info** marks Actor fields with `readOnly = true` or `Meta.ReadOnly = true` as read-only and shows a summary for unsupported Actor types. Select a component to edit its supported public members. Choose a particle resource or clear the selection to stop the effect. You can edit sprite instances and billboard text or images while the game runs.

Long lists show 32 entries per page. Use the page number or arrows to navigate. Right-click a row to duplicate, move or delete it. With the list focused, `Insert` appends a row, `Ctrl+D` (`Command+D` on macOS) duplicates the selection and `Delete` removes it. Moving a sprite preserves its [instance ID](<../Lua and Blueprint Scripting/Global and Core Modules/Core Modules/Engine/Gameplay Types.md#editing-instances>) and changes which sprite appears on top.

The last write applied by the game wins for each field. Changing a sprite’s colour preserves a position that game logic just updated. If the game removes the selected row or replaces the entire list, reselect the item. Language changes can rebuild billboard text.

Deleting the last row leaves the component in place. Use the add button to start a new list. If a refresh fails, the last page you saw may be out of date. Check the current list before repeating an edit.

- **Live synchronisation:** Actor positions, creation, destruction and inspected values track the running game. Deletion executes normal Actor destruction and lifecycle callbacks. Hidden Actors follow [map preview rules](<../PreviewHost/Map and World Previews.md#actor-and-layer-assistance>).
- **Child Actors:** **World Outliner** nests children under their current parents. Clicking or dragging a child on the map selects and moves its top-level owner and descendants. Select a child in **World Outliner** to inspect or edit ordinary variables, or delete it through its normal lifecycle.
- **Session scope:** Live edits have no Undo/Redo and never modify or mark project documents unsaved. Changes belong to the live map or Actor instance (including dormant world instances) and do not replay onto rebuilt instances, which use project definitions and standard gameplay persistence.

> **Note:** Game saves function normally during Live Debug and can persist gameplay state modified by live edits. Live Debug protects project source data, not save slots.

Stopping, natural exit or launch failure restores the project map view and pre-Play selection and discards temporary snapshots. The game in an **Individual Window** continues running while the editor holds focus.

## Reload Lua while running

To hot-reload Lua functions without restarting the game:

1. Save modified Lua source files in your external editor.
2. Enter `$r` in **Console** and press `Enter` or click **Send**.

Hot reload updates existing functions while preserving the scene, objects and runtime state. The game must be launched from the editor using loose Lua sources. The Console reports the outcome; structural data or module changes can require a restart. See [Lua hot reload](<../Lua and Blueprint Scripting/Lua Runtime and Modules.md#lua-hot-reload>).

## Packaging

Choose **File → Pack Project** and select a target from the list on the left.

| Host OS | Available targets |
|---|---|
| **Windows** | Windows, [Linux](#linux) (C++ Source with WSL2), [macOS and iOS Xcode projects](#xcode-projects) (C++ Source), Android (C++ Source with Android Studio), WebGL (browser; C++ Source), Standalone project (C++ Source), Server (C++ Source with **Include Server**) |
| **macOS** | macOS, iOS (C++ Source), HarmonyOS (C++ Source with DevEco Studio), [macOS and iOS Xcode projects](#xcode-projects) (C++ Source), Android (C++ Source with Android Studio), WebGL (browser; C++ Source), Standalone project (C++ Source), Server (C++ Source with **Include Server**) |

**WebGL (browser)** appears immediately above [Standalone project conversion](#convert-source-to-a-standalone-project). Game packages provide release version and Lua compilation settings, C++ Source projects add optional server integration, and native game targets support encryption and `.ldpak` archiving.

Choose [Server](<../Simple Server/Deployment and Editor Settings.md#obtain-the-server-package>) to build a deployment archive from the project's saved server sources. Set **Game port** and **Management port** to different free ports on the deployment host. This target skips client Save, Export and before-Pack hooks, uses Node.js 24 or newer and npm, and needs no client compiler or signing configuration; its release version applies only to the server archive and leaves the game's packaging preferences unchanged.

The right pane shows the settings for the selected target. Native targets list **Release Version**, **Encrypt game data**, `.ldpak` archiving, **Enable Ludork Server**, **Enable Virtual Joystick**, **Allow performance monitoring** and device export in that order where supported. [WebGL](#webgl) shows **Compile scripts with luac** and **Enable h5mota API** below the version. Targets that require a Windows compiler show its selector alongside the release settings. Where supported, platform signing sits in a separate section below and expands when checked. Switching targets retains inputs entered during the current session, while **Confirm** applies only the selected target's settings and opens the build log window (showing an animated indicator until completion or failure, then enabling **Close**).

**Enable Virtual Joystick** is available when packaging a C++ Source game for Android, iOS (including iOS Xcode projects), HarmonyOS or WebGL, providing the [on-screen joystick](<../Lua and Blueprint Scripting/Default Gameplay/Windows Menus Input and Controls.md#virtual-joystick>) for mobile players (phones and tablets on HarmonyOS) as well as desktop and mobile browsers. The default templates show it only in map scenes. The checkbox resets to unchecked each time **Pack Project** opens. On the command line, pass `--enable-virtual-joystick` to `android-pack`, `ios-pack`, `xcode-project --platform ios`, `harmony-pack` or `web-pack` for that build.

Select **Allow performance monitoring** to [attach Performance Monitor to a running mobile game](<Start Page Workspace and Shortcuts.md#attach-to-a-mobile-game>). The checkbox resets to unchecked each time **Pack Project** opens and is independent of **Internal test package (dev)**. When unchecked, the mobile build excludes both the performance sampler and the monitoring listener; when enabled, the build listens only on the device's loopback address for performance queries and subscriptions and does not accept Console commands or input events over that connection.

On the command line for C++ Source projects, pass `--enable-performance-monitor` to `android-pack`, `harmony-pack`, `ios-pack` or `xcode-project --platform ios`. An iOS Xcode export applies the chosen setting to both **Run** (Debug) and **Archive** (Release) and includes the [project ID](<Project Settings and Asset Layout.md#mainproj>) when enabled. If packaging reports missing monitoring support, update the project's native runtime and CMake files before rebuilding.

On iOS, HarmonyOS and Android, checking the device export option immediately probes for a connected, compatible device; if none is ready, the editor clears and disables that checkbox without an alert until **Pack Project** is reopened.

### Prerequisites, identity and hooks

- **macOS Xcode check:** On macOS, C++ Source projects require a [full Xcode installation](<../Getting Started/Project Templates.md#template-reference>) for macOS, iOS and Standalone conversion. Pack Project checks once on open; if absent, those targets display **Get Xcode** instead of **Confirm** (opening Xcode on the Mac App Store without saving or packing). Close and reopen Pack Project after installation to recheck; switching targets or refocussing the window does not repeat the check. Xcode project exports, existing Standalone projects, Android and HarmonyOS skip this check.
- **`APP_NAME` validation:** Game packages require a valid entry script and compatible template. `Scripts/Entry.lua` (initialised by [New Project](<../Getting Started/Project Templates.md#template-reference>)) must contain one top-level `local APP_NAME` as a non-empty static string literal with no reassignment, decoding per Lua rules into valid UTF-8 and a single directory name (not `.` or `..`, and without `/`, `\`, `:` or control characters).
  - Syntax errors (malformed strings, long comments or numeric literals) report file, line and column. Pack Project checks on open and focus; missing, invalid or computed values disable **Confirm** (hover for the reason).
- **Display name vs. identity:** Linux, macOS and mobile display names use the raw `title.value` from `Data/Configs/System.json` (non-empty, no control characters; localisation keys are not resolved). `APP_NAME` supplies stable application/bundle identifiers and the sanitised `<game-name>` filename prefix. Changing title or version preserves installation identity; changing `APP_NAME` can require new signing or provisioning setup.
- **Export and hooks:** Before packaging a game, exporting an Xcode project or converting to Standalone, the editor runs one complete **Export** (including Export hooks and project data generation). Game packages and Xcode projects then run before-Pack hooks once. Command-line run and pack consume existing exported files without running Export.
- **Staging:** After Export, the packager applies bytecode conversion, encryption and archiving only to a staging copy. Preview registry rules are in [PreviewHost packaging rules](<../PreviewHost/Build Publish and Troubleshooting.md#editable-templates-and-final-packages>).
- **Mobile resource replacement:** Android and HarmonyOS replace prepared build resources only after conversion and validation succeed. Failure or cancellation beforehand keeps prior resources; failure during replacement that cannot restore them reports the retained recovery directory; cancellation or cleanup failure afterwards keeps the new resources (no rollback) and reports any leftover recovery or staging directory.

> **Tip:** If packaging reports access denied on an output path, close any running copy of the packaged game and File Explorer windows viewing the output folder, then retry. Language servers and antivirus scanners can also hold generated files open.

### Encryption, credentials and debug symbols

For native game packages, **Encrypt game data** controls script compilation plus shader, JSON and save encryption, displaying an indeterminate state when only a subset is checked. Of these settings, [WebGL](#webgl) supports only **Compile scripts with luac**.

- **Save encryption:** **Encrypt save contents** sets the native C++ Source runtime default; Standalone projects configure `SAVE_AS_LDC` in `Scripts/Entry.lua`. See [Saves](<../Lua and Blueprint Scripting/Default Gameplay/Runtime Data Configuration and Saves.md#save-format-encryption-and-ui-contract>).
- **Data encryption:** Converts staged JSON to compressed, obfuscated binary `.ldc` while keeping source JSON editable. Rebuild packages containing the legacy compressed-JSON LDC format.
- **Shader encryption:** Covers standalone shader files in `Assets/Shaders`. GLSL embedded in a material follows data encryption; enabling only shader encryption leaves materials as JSON files containing readable GLSL.
- **Runtime settings:** The packager writes `encryptShaders` and `encryptData` to `Data/RuntimeSettings.json` before data encryption and archiving so the game can prepare shader caches consistently. Both default to `false` when the file is absent, and invalid settings halt preparation. Editable projects and templates omit this file.

> **Important:** Keep signing keys, certificates, keystores and provisioning profiles outside the project and repository. Paths must be absolute, readable and free of NUL, CR and LF characters; aliases and passwords cannot contain NUL or line breaks.
>
> Saved profiles store only paths and aliases in `~/Ludork/<platform>-signing.json` (see [User data directory](<Start Page Workspace and Shortcuts.md#user-data-directory>)); passwords live in the OS credential store, are redacted from logs, and are never written to project or generated build files.

**Debug symbols:** Windows packages omit PDB files, Linux packages strip the player and installed native libraries during staging, and Android and HarmonyOS packages strip symbols from native libraries. Retain the matching native build outputs for post-mortem debugging.

#### Packaging Blueprint code

For all resources covered by [Blueprint compilation](<../Lua and Blueprint Scripting/Blueprint Scripting/Execution Flow Events and Variables.md#blueprint-compilation>), **Compile scripts with luac** (`--compile-lua`) operates only on the staging copy: the packager joins each `compiledContent` array (`lua` and `meta`) with LF (`\n`), compiles each chunk to bytecode and replaces each array with a single Base64 bytecode string that the game decodes directly. With compilation off, both fields retain their source line arrays.

Embedded Blueprint code is also compiled when a before-Pack hook calls `CompileLuaDirectory("Scripts")` or a command-line build lists `Scripts` in `LUDORK_PACK_COMPILE_LUA_DIRECTORIES` (one project-relative path per line); selecting only a subdirectory such as `Scripts/Source` compiles that directory alone. Data encryption (`--encrypt-data`) selects the file format independently:

| Compile Lua | Encrypt data | File | `lua` and `meta` |
|---|---|---|---|
| Off | Off | `.json` | Array of Lua source lines |
| On | Off | `.json` | One Base64 string per field |
| Off | On | `.ldc` | Array of Lua source lines |
| On | On | `.ldc` | One Base64 string per field |

Every player package removes editable graphs from the staging copy before data encryption and archiving. Blueprints lose `graph`, materials lose `graph` and `editor`, and Common Functions and General Data member graphs lose `nodeGraph` and `startNodes`. Each asset retains its existing `type`, other resource fields and `compiledContent` at the original location, including `members.<ID>._graph.compiledContent`. Editable projects and templates retain the graphs.

- **Targets and formats:** WebGL supports the two JSON combinations, editable Standalone conversions retain JSON with Lua source, and native `.ldpak` archiving runs after these transformations.
- **No symbolic links:** Keep `Data`, its `Blueprints`, `CommonFunctions`, `Materials` and `General` directories and all nested folders and files beneath them free of symbolic links and directory junctions. The same applies to `Data/DefaultMaterial.json`.
- **Pre-build validation:** The Windows, macOS, WebGL, Linux, Android, iOS and HarmonyOS packagers validate exported Blueprints and materials before building. Run `ludork-toolchain pack content validate-exports <project>` to check paths and generated field formats directly. On mobile platforms, failed export validation stops packaging with exit code `23`. `--check` on WebGL, Linux and mobile platforms and `--prepare` on Linux only inspect or prepare prerequisites, skipping export validation.

### Packaged and excluded files

Every target packages `Assets`, `Data` and `Scripts`. Windows, Linux, macOS, Android and HarmonyOS also copy `Licenses` and root `LICENSE.md`, `THIRD_PARTY_NOTICES.md` and `THIRD_PARTY_NOTICES_zh_CN.md` (iOS adds the same project files). Windows and macOS packages also include `ThirdPartySource`, as do Linux and WebGL packages with FFmpeg enabled.

The following entries are always excluded, and packaging fails if any of them (or any `.d.lua` file) remains after staging:

- `.DS_Store`, `.git`, `.vs`, `.idea`, `.vscode`, `.emmyrc.json`, `.luafmt.toml`, `.gitignore` and editor animation caches (`*.anim.json`) at any depth
- Project-root `EditorCache`, `Cache`, `Intermediate`, `Log` and `Scripts/stub`
- The entire `Data/Locale/` tree, including custom workbooks, editor catalogues and all subdirectories. Every game target excludes this directory, even on the command line or without a localisation plug-in; exported game catalogues in `Scripts/Source/Locale/` are still packaged as `.lua` or `.luac` according to the script compilation settings.
- [Map List order](<Tilesets Autotiles and Maps.md#map-list-and-composite-worlds>) files `Data/Maps/_info.json` and `Data/Maps/<world>/_info.json`
- Build tools, preview components, `LudorkEditorBridge`, `LudorkLiveDebug` and the Blueprint debug cache, including in internal test packages
- Files excluded by before-Pack hooks

Packaging also strips UI `editor` design data. UI asset keys stay extensionless and Controller references keep their logical Lua module paths across JSON, `.ldc` and `.ldpak`. Outside the excluded trees, directories named `EditorCache` or `Cache` inside `Assets`, `Data` or `Scripts`, and `_info.json` files elsewhere in `Data`, are packaged as ordinary project content.

### Linux

Linux packaging runs on Windows x64 for **C++ Source** projects using an installed x86_64 WSL2 distribution with Windows interoperability enabled (Standalone projects cannot build Linux runtimes). **Pack Project** checks WSL2 once on open — trying the default distribution first, then other eligible distributions (excluding Docker Desktop) — and lists **Linux** when one can start and invoke Windows commands. Selecting **Linux** shows which distribution will build the package; Windows compiler selection is not required. After installing or changing your WSL2 distribution, close and reopen **Pack Project** to recheck.

- **Environment preparation:** Confirming prepares the selected distribution before building. On Debian and Ubuntu (`/etc/os-release` `ID` of `debian` or `ubuntu`), the packer installs missing build dependencies with `apt-get` as `root`; on other distributions, install the equivalent packages reported in the log. First-time preparation downloads and verifies the AppImage tools, plus CMake `3.31.10` if the distribution lacks CMake `3.28` or newer, caching tools and per-project build state inside the distribution for subsequent builds. Existing projects require Linux build inputs (see [Linux player builds](<../Native C++ Development/Build and Module Layout.md#linux-player-builds>)) and an icon at `Assets/System/icon.png` or `Assets/System/icon.icns`. Only one Linux build may run per project at a time.
- **Output and features:** Produces a single `dist/<game-name>-<full-version>-linux-x86_64.AppImage` (a custom output directory replaces `dist`; outputs inside the project must sit beneath `dist`, and linked paths are rejected). Packaging verifies the AppImage before atomically replacing the destination, preserving any previous file on failure or cancellation. Its desktop entry uses the game's display name and `Assets/System/icon.png` (converting `icon.icns` when PNG is absent). Supports release/dev metadata, before-Pack hooks, Lua compilation, shader/data/save encryption, `.ldpak`, FFmpeg video playback and optional Ludork Server integration, with no signing options, and bundles AppImage runtime and Linux system-library notices alongside project licences.
- **Running and compatibility:** Copy the AppImage to an x86_64 Linux desktop, make it executable with `chmod +x` and launch it. The player renders with the desktop OpenGL driver. The build log records the distribution and glibc version used; because the player and bundled libraries depend on that distribution's glibc and system ABI, build on the oldest distribution you intend to support.
- **Command line:** On Windows, run `ludork-toolchain pack linux-pack <project> [dist]` after running editor Export. Use `--probe` on its own to print the selected distribution, `--prepare <project>` to set up dependencies and cached tools without building, or `--check <project>` to inspect prerequisites without installing or building. Add `--distribution "<name>"` to select a specific registered WSL2 distribution.

### WebGL

WebGL packaging requires a C++ Source project, Emscripten SDK **7.0.0**, CMake and Ninja. Point to the SDK via `EMSDK`, its compiler on `PATH`, or CLI `--emsdk <directory>`. The packer reports missing prerequisites without installing tools or replacing dependencies. Existing projects require a JSPI-capable SFML-ME along with matching LuaSF and LuaGlue sources (see [third-party source dependencies](<../Native C++ Development/Build and Module Layout.md#third-party-source-dependencies>) for local SFML replacement and binding regeneration). Standalone projects cannot produce Web runtimes.

Select **Enable h5mota API** (CLI `--enable-h5mota-api`) to include [h5mota statistics and score submission](<h5mota API Integration.md>). This WebGL-only checkbox resets to unchecked each time **Pack Project** opens and works without Ludork Server. See [h5mota API Integration](<h5mota API Integration.md>) for `APP_NAME` requirements, difficulty and floor metadata, local testing caveats and the Lua API.

- The **output directory** `dist/<game-name>-<full-version>-webgl` (a custom output directory replaces `dist`) contains `index.html`, `Main.<hash>.js`, `Main.<hash>.wasm`, `Main.<hash>.data` and available licence materials. With h5mota enabled, `index.html` loads a fixed lowercase `main.js` entry first; deploy it alongside the hashed runtime files and any generated `project/` directory. Build and validation finish before publication, preserving the previous package on failure or cancellation.
- **Resources:** Emscripten embeds the staged `Assets`, `Data` and runtime `Scripts` directory trees directly in `Main.<hash>.data`, keeping JSON data and shader sources unencrypted. While `Main.<hash>.wasm` initialises, the loader streams `Main.<hash>.data` into a single buffer outside the Wasm heap and verifies its decoded byte length before mounting, offering **Restart** if loading fails. Because the browser downloads and mounts the entire bundle before Lua starts, first playback of a packaged video or first access to any large asset reads directly from local bytes. Select **Compile scripts with luac** (CLI `--compile-lua`) to precompile Lua scripts. `.ldpak` archiving and shader, data and save encryption are unavailable on WebGL.
- **Browser tab icon:** The packager copies the PNG selected under **System** (`icon.value` in `Data/Configs/System.json`) to `favicon.<hash>.png` beside `index.html`. Deploy both files together, including when hosting the game in a subdirectory. Leaving the icon blank omits the favicon.
- **WebGL exclusions:** In addition to the [common exclusions](#packaged-and-excluded-files), WebGL packaging omits the desktop icons `Assets/System/icon.icns` and `Assets/System/icon.ico` (matching both paths exactly, including case).
- **Package features:** Supports release/dev version metadata, before-Pack hooks and optional Ludork Server integration, with no signing settings. FFmpeg-enabled projects support [local video playback](<../Lua and Blueprint Scripting/Default Gameplay/Resources Audio Video and Effects.md#video>).
- **Hosting and runtime constraints:**
  - Serve the complete directory over HTTP or HTTPS with the generated filenames intact (opening `index.html` via `file://` cannot start the game). Static servers and CDNs may negotiate gzip or Brotli on the same URLs via the request's `Accept-Encoding` header, returning `Content-Encoding: gzip` or `Content-Encoding: br` as appropriate, while serving `Main.<hash>.wasm` with `Content-Type: application/wasm` for both compressed and uncompressed responses. Cross-origin isolation headers (COOP and COEP) are optional.
  - Use HTTPS for public deployments. On iOS 27, WebKit can disable just-in-time compilation of JavaScript and WebAssembly on plain HTTP pages, slowing gameplay and map loading. Open the HTTPS address directly in a new tab. HTTP and HTTPS use separate IndexedDB storage, so players must return to the original address to access saves made there.
  - The single Web runtime requires WebAssembly JavaScript Promise Integration (JSPI), supported in Chrome and Edge 137+, Firefox 153+, and Safari 27+ on macOS and iOS; unsupported browsers display the version requirements before downloading the game.
  - Runs WebGL 2 on a single canvas. In a portrait browser window, the landscape frame rotates 90° clockwise; taps, drags and mouse clicks map to the displayed control positions even when device orientation lock is enabled, and switching between portrait and landscape preserves the running scene. See [Web input](<../Lua and Blueprint Scripting/Global and Core Modules/Core Modules/Engine/Input and Services.md#web-input>) for keyboard, gamepad and text entry support.
  - Starts automatically after loading (`SceneInit` → title screen) and continues running when the canvas loses focus or the page is hidden, subject to browser scheduling. If the browser blocks audio autoplay, the game runs silently until the first normal click or tap unlocks audio (see [scene focus and suspension](<../Lua and Blueprint Scripting/Global and Core Modules/Core Modules/GlobalCore/Scenes and System.md#scenebase>)).
  - Browsers govern fullscreen, background throttling and storage. Both orientations share the hosting page's origin, storing standard [save slots](<../Lua and Blueprint Scripting/Default Gameplay/Runtime Data Configuration and Saves.md#save-format-encryption-and-ui-contract>) as plain `.json` files in the same IndexedDB; losing the graphics context requires reloading the page.
  - [`Engine.OpenWebView(url)`](<../Lua and Blueprint Scripting/Global and Core Modules/Core Modules/Engine/Events and Module Root.md#webgl>) requests a new tab while the game stays in its original tab. WebGL has no embedded WebView. Browser pop-up policies can cause the call to return `false`.
  - Geometry shaders, custom image cursors, editor Console connections and Live Debug are unavailable. The game uses system cursors and writes runtime output to the browser console.
- **Command line:** On Windows or macOS, run editor Export first, then run `ludork-toolchain pack web-pack <project> [dist]`. Pass `--check` to validate prerequisites without building. Include `--enable-h5mota-api` in the check to validate h5mota support and metadata. Optionally pass `--initial-heap-mib <MiB>` (a positive integer) to set the initial dynamic Wasm heap size; omitting it uses the Emscripten SDK default, and the heap can grow in either case. See [browser user data](<Project Settings and Asset Layout.md#game-configuration>) and [server deployment](<../Simple Server/Deployment and Editor Settings.md#configure-a-packaged-client>).

### Convert Source to a Standalone project

With a C++ Source project open on Windows or macOS, select **Standalone project** in **Pack Project** to build a Release runtime and matching preview components for the host platform and output an editable project at `dist/<source-directory-name>-standalone`. The project's `Binaries/` directory contains both [desktop editor modules](<../Native C++ Development/Build and Module Layout.md#module-architecture>). If conversion reports a missing `Engine/EditorBridge/CMakeLists.txt`, update the project's native sources and build files together.

- **Export and content:** Saves and runs a complete Export (including Export hooks), skipping before-Pack hooks. Preserves editable `Assets`, `Data`, `Scripts`, exported runtime Lua, material graphs, UI design data, Lua declarations, the entire `Data/Locale/` tree (workbooks and editor catalogues included), licences, third-party source, `.emmyrc.json` and VS Code Lua/EmmyLua settings.
  - Excludes native sources, build directories, Git, saves, logs and local caches; `EditorCache` holds published preview metadata only.
- **`Main.proj` updates:** Copies `Main.proj`, sets `Cpp`, `IncludeServer`, `RunLocalServer` and `packaging.dev` to `false`, removes `compiler`, and preserves project version, FFmpeg flag, release version and other keys without modifying the source project's release/dev preferences (a confirmed Windows compiler switch updates the source project per [Windows project compiler](#windows-project-compiler)).
  - Release-version, dev, encryption, Lua compilation and `.ldpak` controls are hidden. Existing exports allow direct launch, but `EditorCache/ProjectExport.json` is neither copied nor fabricated, so the first editor Play can require Export.
- **Ludork Server:** **Enable Ludork Server** defaults to off. When enabled, the Release URL and key compile into the runtime and cannot be changed inside the resulting Standalone project ([server configuration](<../Simple Server/Deployment and Editor Settings.md#configure-a-packaged-client>)). The conversion excludes the project's `Server/` directory.
- **macOS signing:** Uses the same signing identity, certificate, password, environment and local credential storage as game packaging (ad-hoc when unconfigured). Signs runtime libraries, preview components and root `Main`, applies entitlements only to `Main`, and verifies the signed preview. The output stays an editable directory (not wrapped in an `.app` or directory-signed); notarisation is unavailable and saved notarisation settings are ignored.
- **Command line:** Run `ludork-toolchain pack standalone-pack <source-project> [standalone-directory]` on Windows or macOS. Supply the full output path to choose a destination and add `--check` to check prerequisites. For other settings, see [tool options](https://github.com/JasonLeon01/Ludork/blob/main/tools/README.md).
  - CLI checks existing UI exports (requiring editor Export if missing or outdated; no headless Export). Staging and validation finish before replacing the destination, preserving prior output on failure or cancellation; outputs cannot replace the source or its inputs, and linked paths are rejected.

### Release version and internal packages

For game packages, set **Release Version** (`packaging.version`, default `"1.0.0"`) and — for C++ Source projects — **Internal test package (dev)** (`packaging.dev`, default `false`) in Pack Options. Confirming valid options saves both settings to `Main.proj`; cancelling writes nothing. Standalone projects always save `packaging.dev=false`, even when an older project had `true`.

The base version must be three non-negative decimal components (such as `1.0.0` or `0.1.0`), up to 127 bytes, with no `v` prefix, leading zeros, date suffix or prerelease suffix. Version metadata is not defined in `Scripts/Entry.lua`.

All game packaging commands accept `--version 1.0.0` and `--release`; C++ Source projects also accept `--dev`. Command-line flags override `packaging.dev` for that invocation without writing back to `Main.proj`. Standalone projects always package as releases, ignore legacy `packaging.dev=true` and reject `--dev`.

The packer captures one UTC+8 build timestamp at startup and reuses it across all stages. Formal packages use the base version as their full identifier, whereas dev packages append `YYYYMMDDHH` (for example, `1.0.0` at `2026-01-01T07:00:00+08:00` becomes `1.0.0.2026010107`). Dev mode does not alter Release optimisation, signing, encryption or installation identity.

| Platform field | Value in both modes | Example (`2026-01-01T07:00:00+08:00`) |
|---|---|---|
| Android/HarmonyOS `versionName`; Apple `CFBundleShortVersionString` | Base version | `1.0.0` |
| Android/HarmonyOS `versionCode` | `YYMMDDHH` integer | `26010107` |
| iOS/macOS `CFBundleVersion` | `YYMM.DD.HH` | `2601.1.7` |

- **Date and rebuild limits:** Build dates must fall within `2000–2099`, and platform limits are checked before replacing output. Rebuilding within the same hour produces the same build number; wait until the next hour when a store requires a higher build number. Output names use `<game-name>-<full-version>` before platform, architecture, variant and signing suffixes; repacking the same identifier replaces only that artefact.
- **`Data/BuildInfo.json`:** Written into staging for both dev and release game packages with `version`, `fullVersion`, `dev` and `builtAt` (ISO 8601 with `+08:00`), without modifying source `Data`. Native packages process it through the selected Data encryption and `.ldpak` options, whereas WebGL embeds the plain JSON directly in `Main.data`. Application release versions are independent of the top-level [project compatibility version](<Project Settings and Asset Layout.md#mainproj>) and [save schema versions](<../Lua and Blueprint Scripting/Default Gameplay/Runtime Data Configuration and Saves.md#saves>).

### Loose and packed output

Native game packages default to loose `Assets`, `Data` and runtime `Scripts` directories (`.ldpak` archiving is clear by default). Enabling it packs the contents of each directory after exclusions into root `Assets.ldpak`, `Data.ldpak` and `Scripts.ldpak` while preserving relative paths and Lua module names. For WebGL resource layout, see [WebGL](#webgl).

Encryption and Lua compilation run before archiving; `.ldpak` itself does not encrypt contents. Mobile packages enforce the same contract, and Android and HarmonyOS do not recompress `.ldpak`. Packaging rejects symbolic links, case collisions, illegal paths, output conflicts, corrupt archives, missing roots, mixed loose/packed layouts and legacy per-group archives.

### Xcode projects

Choose **macOS Xcode project** or **iOS Xcode project** in **Pack Project** on Windows or macOS. Both require a **C++ Source** project with the current CMake files and `Engine/AppleProject/` scripts. Keep precompiled libraries and signing files out of the source directories. Export needs no Apple signing identity, connected device or Xcode installation. On a Mac, the **macOS** and **iOS** game targets build a temporary Xcode project in Release and deliver the `.app` or `.ipa`.

1. Copy the **whole** `dist/<game-name>-<full-version>-macos-xcode/` or `dist/<game-name>-<full-version>-ios-xcode/` directory to an Apple Silicon Mac. It contains the native sources, generated files and game resources prepared with the selected Lua, encryption and `.ldpak` options.
2. Open `Main.xcodeproj` with full Xcode and CMake 3.28 or later installed. The first build may download dependencies. If FFmpeg is enabled, CMake builds it from source on the Mac. You can build without Ludork or its BuildTools.
3. Select the **Main** scheme. For iOS, select a signing team and a physical device. The team and `APP_NAME` determine the bundle identifier. **Run** uses Debug with C++ breakpoints. **Archive** uses Release. Set up any [server connections on the Mac](<../Simple Server/Deployment and Editor Settings.md#server-connections-in-xcode>).

**Exporting again replaces the entire output directory.** Keep any local edits separately. You can rebuild changes to C++ function bodies in Xcode. To update generated Lua bindings, built-in shaders or packaged resources, change the original project and export the Xcode project again.

After the editor's **Export**, run `ludork-toolchain pack xcode-project --platform ios <project> [dist]` or use `--platform macos`. `--check` checks prerequisites without writing the project. Both targets accept the version options, `--compile-lua`, `--encrypt-shaders`, `--encrypt-data`, `--encrypt-saves` and `--use-ldpak`. Only `ios` accepts `--enable-virtual-joystick` and [`--enable-performance-monitor`](#packaging).

**Preview requirements.** Both `xcode-project` and `xcode-project --check` need a valid local PreviewHost and UI registry. Neither rebuilds them. If missing, run [**Construct** followed by **Export**](#construct-export-and-play). Changing only the Windows compiler does not invalidate an otherwise valid preview for this export. Platform, integrity and build-in-progress checks still apply.

**Direct macOS and iOS packaging from the command line** reuses a valid preview and can build PreviewHost if its files are missing. Its `--check` never builds. You still need **Construct** to generate native enum modules and **Export** to prepare game data.

### Windows and macOS

Windows outputs `dist/<game-name>-<full-version>/Main.exe` alongside its runtime files; macOS outputs `dist/<game-name>-<full-version>.app` using the System title as its display name. A custom output directory replaces `dist`. Neither the output directory nor its ancestors may be symbolic links or directory junctions.

Standalone uses the same prebuilt runtime for **Play** and for the packaged game; packaging [removes the editor modules](#packaged-and-excluded-files), leaving the loading and sampling hooks inactive. Desktop packages built from C++ Source omit these hooks at compile time.

Windows packages keep the launcher at the root and place the game executable and libraries in `Binaries`; macOS apps place the executable at `Contents/MacOS/Main` and the libraries in `Contents/Frameworks`. FFmpeg notices and source-offer files are included where applicable (see [FFmpeg option](<../Getting Started/Project Templates.md#ffmpeg-option>)).

#### macOS signing and notarisation

**Sign Application** is clear by default on macOS:

- **Unchecked:** Signs with environment variables (`LUDORK_MACOS_SIGNING_IDENTITY`, `LUDORK_MACOS_SIGNING_CERTIFICATE`, `LUDORK_MACOS_NOTARY_*`), or applies an ad-hoc signature when unset (no distributor certificate or notarisation).
- **Checked:** Accepts a `.p12` certificate and password, an optional signing identity, and optional notarisation using either an Apple ID (with team ID and app-specific password) or an App Store Connect key (with key ID and issuer ID). Form values override environment variables for that run, and selecting a previously saved certificate restores its settings from `~/Ludork/macos-signing.json`. Notarisation signs with a real identity, submits to Apple, waits for approval and staples the ticket; ad-hoc identities are rejected.

Certificate signing and notarisation (in the editor, CI and CLI; never for ad-hoc signing) retry transient network or service errors — including temporarily unavailable tickets after acceptance — after `5`, `15` and `30` seconds (up to four attempts per operation, retrying only the failed target with identical options). Invalid credentials, certificates, signatures, rejected submissions and revoked or invalid tickets fail immediately.

| Operation | Timeout | Retry notes |
|---|---|---|
| Signing, ticket attachment/validation, notary queries | 2 minutes per attempt | Up to 4 attempts (`5 s`, `15 s`, `30 s` backoff). |
| Credential validation | 5 minutes per attempt | Up to 4 attempts. |
| Submission upload | 15 minutes per attempt | Once a submission ID exists, retries wait on that ID instead of re-uploading. |
| Apple notarisation processing wait | 15 minutes per wait (max 4 waits) | Failed waits or ticket steps report the submission ID for manual querying. |

### iOS

Targeting iOS `16.3` or newer on macOS requires a C++ Source project, a full Xcode installation with the iPhoneOS SDK, and completed Xcode first-launch setup.

- **Sign Application (clear by default):** Leave clear to let Xcode sign automatically with the signed-in Apple Development team (`LUDORK_IOS_DEVELOPMENT_TEAM` when set). Select it to sign manually with a team ID, a `.p12` certificate and password, and a `.mobileprovision` provisioning profile (certificate and profile are required together; mismatched team or app IDs are rejected). Form values override environment variables for that run, and selecting a saved certificate restores its profile from `~/Ludork/ios-signing.json`.
- **Output and device export:** By default, packaging builds `dist/<game-name>-<full-version>.ipa` with no iPhone connected. Select **Export to iPhone** to install and launch on exactly one physical iPhoneOS device (iPhone or iPad) reported available by `xcdevice` (simulators do not qualify). Unlock, trust and Developer Mode prompts appear on the device; untrusted developer profiles currently surface as a signing error.

### HarmonyOS

HarmonyOS packaging requires a C++ Source project, Apple Silicon macOS and DevEco Studio with the OpenHarmony native SDK. It builds a single `arm64-v8a` HAP targeting HarmonyOS `6.0.2` / API `22` for phones, tablets and 2-in-1 devices using OpenGL ES 3.

- **Sign HAP (clear by default):** Leave clear to output `dist/<game-name>-<full-version>-harmony-unsigned.hap`. Select it to provide a `.p12` keystore, `.cer` certificate, `.p7b` Profile, key alias and passwords (key password defaults to keystore password) to produce `-signed.hap` without a connected device.
  - Saved settings live in `~/Ludork/harmony-signing.json` (passwords in macOS Keychain) and restore on selecting the same keystore; failed runs keep previous output. See [tools/README.md](https://github.com/JasonLeon01/Ludork/blob/main/tools/README.md) for CLI options.
- **Profiles and clipboard permission:** Both Debug and Release Profiles are supported and must be valid, signed and match the bundle name. The HAP declares `ohos.permission.READ_PASTEBOARD` only when the verified Profile grants it via `acls.allowed-acls` or has the `system_basic` or `system_core` access level; unsigned builds and builds lacking that authorisation omit the permission.
- **Device export:** Select **Export to connected HarmonyOS device** to sign, install and launch on one connected device with Developer Mode enabled. HDC accepts the reported device types `default`, `phone`, `tablet` and `2in1`, verifies Profile authorisation for the device, and aborts if the device type cannot be read. Installation failures include the device diagnostic.

### Android

For a **C++ Source** project, **Pack Project** shows **Android** when it detects Android Studio. On Windows x64 it checks the current-user and machine-wide Android Studio registry entries, then `%ProgramFiles%\Android\Android Studio`, for `bin\studio64.exe`. On Apple Silicon macOS it looks in `/Applications` and `~/Applications`. Packaging uses Studio's bundled Java runtime (JBR 17 or newer).

Install a stable SDK Platform from API `33` through `37.0` (including `36.1`), Build Tools `36.0.0` or newer, and NDK `r26` or newer. The packer selects the lowest complete, compatible installation of each component and lists its choices in the build log. Cross-compilation also requires host CMake `3.28` or newer and Ninja on Windows or Make on macOS. Windows projects with FFmpeg enabled additionally need Git Bash and GNU Make. See [Mobile and Web builds](<../Native C++ Development/Build and Module Layout.md#mobile-and-web-builds>) for native compiler details.

The selected SDK Platform supplies the Android APIs available at compile time. The APK targets API `36` and runs on Android `7.0` / API `24` or newer in either landscape orientation. By default, packaging writes the APK without requiring a connected device.

**Sign APK** is clear by default, publishing `dist/<game-name>-<full-version>-android-arm64-v8a-unsigned.apk`. Select it to publish only `dist/<game-name>-<full-version>-android-arm64-v8a-signed.apk` using either your own keystore or a temporary key:

- **Own keystore (default):** Leave **Use a temporary signing key** clear, select a JKS or PKCS12 keystore (`.jks`, `.keystore`, `.p12`, `.pfx` or `.pkcs12`; format is detected automatically), and enter its alias and passwords (the key password defaults to the keystore password). You can save the path and alias in `~/Ludork/android-signing.json` and restore them by selecting the same keystore again.
- **Temporary key:** Select **Use a temporary signing key** to skip the keystore fields. The editor generates a fresh key for that build and deletes the temporary keystore when packaging finishes, fails or is cancelled.
- **Device export:** Select **Export to connected Android device** (CLI `--export-to-device` with `--sign`) to sign, install and launch on one connected `arm64-v8a` device running Android `7.0` / API `24` or newer with Developer options and USB debugging enabled and authorised. Selecting a detected device enables and locks **Sign APK** (allowing either your own keystore or a temporary key) and uses `platform-tools/adb` from the selected Android SDK. If the device already has the game installed under a different signing key, installation stops with a signature-mismatch diagnostic without uninstalling existing app data.

> **Warning:** Android requires updates to an installed app to be signed with the same certificate. Devices reject updates signed with a different key, so an APK built with a temporary key cannot update a previously installed build.
