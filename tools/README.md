# Game tools

Run the examples from the repository root on Windows 10 or newer (x64) or Apple Silicon macOS 13.3 or newer. The `ludork-*` commands below live in `.tools/Toolchain` in a checkout or `BuildTools/Toolchain` in an editor installation. Windows executables use the `.exe` suffix. For the remaining shell scripts, use `.bat` on Windows and `.sh` on macOS. macOS tools find CMake from `PATH` or `/Applications/CMake.app`.

The repository owns the sample entry as `Game/Scripts/Entry.lua.in`. `init` creates the ignored local `Game/Scripts/Entry.lua` with `APP_NAME = "LudorkSample"` when that file is missing and preserves an existing entry. To prepare only that file after building Toolchain, run `ludork-toolchain build sample-entry Game`. Source and Standalone templates retain only `Scripts/Entry.lua.in`; New Project expands its application-name placeholder into the new project's `Scripts/Entry.lua` and removes the template input. Game packages exclude the template input.

`DOTNET_SDK_VERSION` in `versions.conf` owns the editor SDK version. After preparing Python, `tools/init.bat` and `tools/init.sh` generate the root `global.json` with exact version selection and prerelease SDKs disabled. Editor CI generates it before setting up .NET. This file is ignored by Git and must not be edited or committed. Before using an IDE or invoking `dotnet` directly after a fresh checkout or SDK-version change, run initialisation or refresh just this configuration with `python tools/build_toolchain.py editor-sdk` (`python3` on macOS). Generation does not install the SDK locally; install the configured version separately. The managed build settings apply only to the editor and its two plug-in contract projects. `SERVER_*` entries pin the tools used to validate `Game/Server/` in pull requests.

| Entry point | Purpose |
|---|---|
| `tools/init` | Prepare the generator environment and native dependencies |
| `python tools/create_game_templates_local.py [template]` | Create or refresh editable local Source projects under `.GameTemplatesLocal/` |
| `python tools/create_vsc_workspace.py` | Create a local VS Code workspace for the project and the branch worktrees listed by the generator |
| `tools/setup_python` | Create `.venv` and install build-time Python requirements |
| `tools/build_toolchain_bundle.py` (with the repository `.venv` Python) | Build the executable bundle in `.tools/Toolchain` |
| `ludork-toolchain build dependencies <project> --repository-root .` | Prepare pinned C++ source dependencies |
| `python tools/luasf/initialize.py <project>` (checkout Python 3.12) | [Generate LuaSF and prepare LuaGlue](#native-dependency-preparation) from the project's installed SFML-ME headers |
| `dotnet run --project Ludork.csproj` | Start the editor |
| `dotnet run --project Ludork.csproj -- --export-project <project>` | Run project Export, including Blueprint compilation and the configured Export hooks |
| `ludork-toolchain assets animation-mp4` | Export animation JSON files to H.264/AAC MP4 |
| `ludork-toolchain build native-build <project> <Debug\|Release>` | Build a C++ project, preview and registry, and regenerate Core bindings, stubs and metadata |
| `ludork-toolchain build native-build <project> <Debug\|Release> --target PreviewHost` | Build and publish just the project's preview snapshot |
| `tools/build_standalone` | Build a desktop runtime with a root launcher and native code under `Binaries` |
| `ludork-toolchain pack create-templates --repository-root .` | Recreate all Cpp and Standalone templates, or one pair with `--variant plain` or `--variant ffmpeg` |
| `tools/pack_project` | Produce the desktop game distribution, with optional macOS signing and notarisation |
| `ludork-toolchain pack standalone-pack` | Convert an exported C++ Source project to an editable desktop Standalone project |
| `ludork-toolchain pack linux-pack` | Build a Linux x86_64 AppImage from a C++ Source project on Windows using WSL2 |
| `ludork-toolchain pack web-pack` | Build a C++ Source game as a WebGL 2 website with Emscripten |
| `ludork-toolchain pack ios-pack` | Build an iOS 16.3-or-newer IPA on macOS, unsigned by default with optional `--sign` automatic or manual signing |
| `ludork-toolchain pack xcode-project` | Export a [macOS or iOS Xcode project](#xcode-projects) on Windows or macOS |
| `ludork-toolchain pack harmony-pack` | Build a HarmonyOS API 22 arm64-v8a HAP on macOS, with optional signing and device export |
| `ludork-toolchain pack android-pack` | Build an Android arm64-v8a Release APK on Windows or macOS, unsigned by default with optional signing and device export |
| `ludork-toolchain editor package --repository-root .` | Publish and validate the self-contained Windows x64 editor or the macOS Apple Silicon editor DMG |
| `ludork-toolchain editor package-validate <directory> --platform windows --channel <dev\|release> --phase layout` | Check the directory layout of a Windows editor package |
| `tools/installer/build_installer.ps1 -Format msi` or `-Format exe` | Build Windows installers from the same release editor package |

For a checkout sample, create a [local Source project](#templates-and-editor-packages) with its own `Main.proj`. Build its native bindings before **Export**. Direct runs and command-line packaging consume the existing Export results, including embedded Blueprint code, material programs, UI and locale files.

```sh
./tools/init.sh
.venv/bin/python tools/create_game_templates_local.py Empty
./.tools/Toolchain/ludork-toolchain build native-build .GameTemplatesLocal/Empty Debug
dotnet run --project Ludork.csproj -- --export-project .GameTemplatesLocal/Empty
(cd .GameTemplatesLocal/Empty && ./bin/Debug/Main)
./tools/pack_project.sh .GameTemplatesLocal/Empty .GameTemplatesLocal/Empty/dist
./.tools/Toolchain/ludork-toolchain pack harmony-pack .GameTemplatesLocal/Empty
./.tools/Toolchain/ludork-toolchain pack android-pack .GameTemplatesLocal/Empty
./.tools/Toolchain/ludork-toolchain editor package --repository-root .
```

```bat
tools\init.bat
.venv\Scripts\python.exe tools\create_game_templates_local.py Empty
.tools\Toolchain\ludork-toolchain.exe build native-build .GameTemplatesLocal\Empty Debug
dotnet run --project Ludork.csproj -- --export-project .GameTemplatesLocal\Empty
pushd .GameTemplatesLocal\Empty
bin\Debug\Main.exe
popd
tools\pack_project.bat .GameTemplatesLocal\Empty
.tools\Toolchain\ludork-toolchain.exe pack android-pack .GameTemplatesLocal\Empty
.tools\Toolchain\ludork-toolchain.exe editor package --repository-root .
```

Start a compiled game with its project directory as the working directory. A C++ Source game runs `bin/<Debug|Release>/Main` and an editable Standalone game runs `Main` in its project root. On Windows run `Main.exe` or the project's configured executable name.

For project workflows, see [Run, Debug and Package](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=02%2F11), [Project Templates](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=01%2F02) and [Native Build and Module Layout](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=04%2F01). The sections below cover command-line and repository maintenance details.

Windows x64 game builds support MSVC, MinGW-w64 GCC and LLVM Clang (`clang-cl.exe`), including PreviewHost, FFmpeg and game packaging. The normal Windows build and pack entries read `Main.proj.compiler`: an absent field selects MSVC; MinGW and LLVM Clang values are absolute paths to `g++.exe` and `clang-cl.exe`, respectively. Use the editor's **Change project compiler** action to confirm shutdown and cleanup before changing an existing build. The tools reject a mismatched CMake cache or compiler build record without silently selecting another compiler or deleting files. All three toolchains retain `build`, `bin/Debug`, `bin/Release` and `build/launcher/<configuration>/Main.exe`; see [Windows project compiler](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=02%2F11#windows-project-compiler) and [Native build entry points](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=04%2F01#build-the-project). Prepared native sources, Toolchain, GNU Make and Git Bash are still required where used by the build. LLVM Clang uses Ninja from `PATH`, matching LLVM linker/archive tools and the Visual Studio 2022 C++/Windows SDK environment; it needs no Visual Studio ClangCL integration component. It appears in the existing compiler lists without a download action. Tool preparation and editor packaging retain their existing toolchain. MinGW outputs carry their WebView2 loader and compiler runtime DLLs into `Binaries` when packaged.

On macOS, the default editor build creates and ad-hoc signs `bin/<configuration>/net9.0/Ludork.app`. `dotnet run --project Ludork.csproj` launches its executable, so system notifications also work during development. Allow notifications for **Ludork Development** when macOS first requests permission; this development identity has separate notification settings from the installed **Ludork** application. IDE launch configurations must run `Ludork.app/Contents/MacOS/Ludork`; launching `Ludork.dll` through `dotnet` does not provide the required macOS application identity. Builds with an explicit runtime identifier or custom output directory retain their normal output layout and do not create this development bundle.

## Local MCP server

Launch the compiled editor with `--mcp --project <absolute-path-to-Main.proj>`. The packaged executable is `Ludork.exe` at the installation root on Windows or `Ludork.app/Contents/MacOS/Ludork` on macOS. The default connection can inspect one project. Enable selected operations with `--allow edit,run,delete` and repeat `--import-root <absolute-directory>` for allowed sources of imported media. Deletion also requires edit access. New Project can install the [project guides](../Editor/AgentTemplates/) and local read-only client settings. See [Connecting AI tools with MCP](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=02%2F15).

With `--allow run`, `ludork_project_start` accepts `web-pack`, `macos-xcode` and `ios-xcode` for a saved C++ Source project on Windows or macOS. The editor runs Export and the before-Pack hooks, uses the saved version and Dev setting, and writes to the project's `dist` directory without server credentials. Track the returned `taskId` with `ludork_task_status` and `ludork_task_logs`, or pass it to `ludork_task_cancel`.

For example, `{"operation":"ios-xcode","compileLua":true,"enableVirtualJoystick":true}` exports an iOS project with bytecode and an on-screen stick. All flags default to `false`. All three operations accept `compileLua`. WebGL and iOS accept `enableVirtualJoystick`. Only WebGL accepts `enableH5motaApi`. Both Xcode exports accept `encryptData`, `encryptShaders`, `encryptSaves` and `useLdPak`. Only `ios-xcode` accepts `enablePerformanceMonitor`.

The four performance tools require `--allow run` and use the current project’s Performance Monitor. `ludork_performance_scan` opens the window and returns matching running games. Pass a returned `targetId` to `ludork_performance_attach` within 60 seconds, before scanning again. Use `ludork_performance_status` for the current target, latest five seconds of engine FPS and missing batch count. Pass the attached `targetId` to `ludork_performance_detach` to stop sampling without stopping the game.

To expose a trusted plug-in's registered tools, repeat `--allow-plugin <exact-ID>` for each plug-in. Operation permissions still apply. Initial discovery lists built-ins without launching the desktop. Call `ludork_project_status` to connect, then refresh `tools/list` and compare it with `ludork_capabilities` on that connection. For resource fields and constraints, call `ludork_resource_schema` with a section and optionally an existing key.

After building, run `.venv/bin/python .github/scripts/mcp_check.py bin/Debug/net9.0/Ludork.app/Contents/MacOS/Ludork` on macOS or `.venv\Scripts\python.exe .github\scripts\mcp_check.py bin\Debug\net9.0\win-x64\Ludork.exe` for a Windows RID build. The check creates temporary projects, inspects installed agent files and tests real stdio tool discovery and permission enforcement. Use isolated projects for live edits and Play.

## Website and documentation

Website sources live on `gh-pages`; use a separate worktree and follow [AGENTS.md](../AGENTS.md#documentation-workflow). Maintain development documentation in `documents/trunk/docs` and original source images in `documents/trunk/images-raw` (converted to `documents/trunk/images` on build/commit). Numbered `documents/<major.minor>` directories are frozen release snapshots. The branch's README covers the frontend, dependencies, development server and build hooks.

Run `python tools/create_vsc_workspace.py` on Windows or `python3 tools/create_vsc_workspace.py` on macOS/Linux to generate `<project-directory-name>.code-workspace` in the project root. The script locates the project relative to itself and requires Git and Python 3. It can run before build-environment initialisation.

`WORKSPACE_BRANCHES` in the Python script lists the branches checked out beside the current project. It currently contains `gh-pages`. Append a branch name there to include another checkout. `WORKSPACE_SUBFOLDERS` lists project-relative subdirectories added as additional workspace roots; it currently contains `Game/Server` so VS Code loads the server’s TypeScript, ESLint and EmmyLua configuration directly. Repeated names are included once. New worktrees use the sibling directory `Ludork-<branch>`, such as `Ludork-gh-pages`, regardless of the project directory's name. Slashes and Windows-invalid filename characters in the branch name become hyphens in the directory name; the Git branch name is unchanged.

The script reuses an existing registered worktree for each listed branch without renaming it, even outside the project parent directory. Otherwise, it uses the local branch first, then tracks `origin/<branch>`; if that remote reference is missing, it fetches just that branch from `origin`. For a single-branch clone, it adds the missing branch fetch mapping to `origin` so upstream tracking works, retaining existing mappings. An occupied destination, invalid branch name, missing or invalid subfolder, duplicate workspace directory or invalid registered worktree stops the operation. It does not switch or update the current worktree's branch. When the current checkout is one of the listed branches, that folder supplies the branch and the workspace does not repeat it. The operation stops when no additional subfolder or separate branch worktree would be added.

Each successful run replaces the workspace file with the current project, each listed subfolder, and one folder for each listed branch checked out elsewhere. Paths are relative where possible and absolute across drives. Existing workspace settings are overwritten; `*.code-workspace` is ignored by Git for developer-local use. Open the generated file in VS Code.

Run `build_docs.bat` or `sh build_docs.sh` in that worktree to regenerate the site. Its pre-commit hook builds and includes generated output, rejecting failed builds and unstaged inputs. Edit Markdown and navigation sources, not generated pages or bundles. Configure GitHub Pages as `gh-pages / (root)` and retain `.nojekyll`; no deployment workflow is needed.

Run `build_docs_release.bat 1.0` or `sh build_docs_release.sh 1.0` to copy the complete `trunk` content into a new `1.0` snapshot and build the site. The command refuses an existing release version; continue editing `trunk` after creating a snapshot. See the documentation branch's README for the release workflow.

Public routes are `/Ludork/`, `/Ludork/docs/trunk/`, `/Ludork/docs/v<major.minor>/`, `/Ludork/about/` and `/Ludork/notices/`. Pages accept `lang=en_GB` or `lang=zh_CN`; documentation accepts `doc` or `path` with optional heading fragments. Development editors, including local builds, use `trunk`; formal releases use the first two components of `EDITOR_VERSION` in `versions.conf`, such as `1.0` for `1.0.7`. About and notices receive the same documentation version through `version`; the editor adds `embedded=1`. Blueprint AI searches the matching version and language without falling back to another snapshot. Project compatibility versions remain numeric, such as `v1.0`, in both editor channels. Editor packages contain local licence texts and runtime notices, but no website sources or generated site assets.

`ludork-toolchain pack legal-resources editor <repository-root> <output-root>` writes the editor licence, READMEs and licence indexes after resources are copied. `legal-resources template-index` takes the same arguments and writes only the two indexes, linked to the template's root runtime notices. Neither command modifies source documents.

## Animation MP4 export

After changing Toolchain sources, [rebuild the bundle](#toolchain-maintenance-commands). The exporter uses Pillow from the Python requirements, included in the built bundle. Install FFmpeg with `libx264` and AAC on `PATH`, place it at `.tools/ffmpeg/ffmpeg.exe` (Windows) or `.tools/ffmpeg/ffmpeg` (macOS), or pass `--ffmpeg <executable>`. Editor packaging does not bundle this executable.

```bat
.tools\Toolchain\ludork-toolchain.exe assets animation-mp4
.tools\Toolchain\ludork-toolchain.exe assets animation-mp4 .GameTemplatesLocal/MOTA --input .GameTemplatesLocal/MOTA/Data/Animations/watershot.json --output .GameTemplatesLocal/MOTA/EditorCache/watershot.mp4
.tools\Toolchain\ludork-toolchain.exe assets animation-mp4 Game --size 512x512 --background "#202020" --overwrite
```

On macOS use `./.tools/Toolchain/ludork-toolchain assets animation-mp4` with the same arguments. The project defaults to `Game`.

| Option | Behaviour |
|---|---|
| `--input <path>` | One source JSON or a recursively searched directory; default `<project>/Data/Animations`. |
| `--output <path>` | Default `<project>/EditorCache/AnimationMp4`; preserves relative subdirectories in a batch. A single input also accepts an `.mp4` filename. |
| `--size WIDTHxHEIGHT` | Even-sized canvas, without rescaling; crops content outside it. The automatic canvas contains all sampled frames with the animation origin centred. |
| `--background "#RRGGBB"` | Opaque background; black by default. |
| `--mute` | Removes audio without changing the timeline duration. |
| `--overwrite` | Allows replacing existing outputs. |
| `--ffmpeg <executable>` | Selects the local encoder. |

Relative input and output paths are resolved from the working directory. Inputs must be saved `type: animation` JSON and loose `/Game/Assets/...` files, not compressed caches or `.ldpak` packages. Export preserves frame rate, timeline order, linear transforms, horizontal flip and sound timing/trimming. It renders one playback through the last image or sound segment, rounded up to whole frames; sound-only tails show the background. Time tags are not video events.

Each output is published only after FFmpeg succeeds. Batch export continues after individual failures and exits nonzero if any file fails.

## Native build state

`ludork-toolchain build native-build` records successful builds in `EditorCache/NativeBuild-<configuration>.json`. A pending marker preserves the previous record while a build runs; failure, cancellation or changed inputs leaves the build out of date. Only successful completion with unchanged inputs clears it.

| `ludork-toolchain build native-build-state` command | Result |
|---|---|
| `check <project> <Debug\|Release> [--require-current]` | Prints JSON with `current` and `detail`. A current build exits 0. An outdated build exits 0 by default or 1 with `--require-current`. Invalid input or unreadable state exits 2. |
| `begin <project> <Debug\|Release>` | Starts the build record operation. |
| `complete <project> <Debug\|Release>` | Completes it; exits 1 if inputs changed during compilation. |

Checks compare first-party native sources (including built-in shaders under `Engine/Shaders`), CMake/resources, the `Main.proj` FFmpeg switch, Windows icon and executable/library identity. Lua, UI, locale, generated files and third-party trees are excluded. Records are specific to configuration, platform, architecture and build purpose. Use `--standalone` with `begin`, `complete` and `check` for a build made with `native-build --standalone`. When opening a Source project, the editor requires a Debug record with `standalone` set to the JSON boolean `false`. A missing or incompatible record triggers Construct and Export. Run `ludork-toolchain build native-build` after third-party or external CMake changes, or after a direct `cmake --build`, to publish the result for Play. Restoring unchanged source contents can reuse a successful record when no build is pending.

`ludork-toolchain build project-state-worker <project>` serves JSON Lines requests over stdin/stdout. Each request specifies an integer `id`, `version:1` and an `operation` (`ready`, `native-check` with `configuration` set to `Debug` or `Release`, `ui-manifest` or `preview`); responses echo `id` with `result` or `error`, and diagnostics go to stderr. The editor serialises requests, restarts the worker after bundle changes or process exit and stops it on cancellation or project close.

`preview` returns a validated snapshot with status `ready`, `unchanged` (reusing the previous snapshot in that session), `building`, `missing` or `invalid`. The worker writes no build or export records; for Standalone projects it may regenerate preview metadata from the installed host, whereas Source projects require a native build.

### IDE entry points

From a C++ Source project root, run `generate_vs2022.bat` to create `Main.sln`, or `generate_clion.bat` / `./generate_clion.sh` for CLion's **Ludork Play** target. These generators configure CMake. Set `LUDORK_TOOLS_DIR` to the installed editor's `BuildTools` directory if autodetection fails. IDE launches use the Debug `Main` target with the project root as working directory, without editor save handling, Before Run hooks, embedded viewport or editor bridges. See [Workspace and Shortcuts](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=02%2F01) for editor integration.

## Templates and editor packages

| Command or option | Contract |
|---|---|
| `ludork-toolchain pack create-templates --repository-root . --variant plain\|ffmpeg` | Build one Source/Standalone pair. Omitting `--variant` builds all four templates. |
| `ludork-toolchain pack create-templates --repository-root . --version X.Y.Z` | Override the editor base version for this invocation; generated `Main.proj` uses `v<major.minor>`. |
| `ludork-toolchain pack create-templates --repository-root . --native-cache <folder>` | Reuse native outputs by variant and Debug/Release configuration. Windows caches retain the matching MSVC build identity. Keep outside Game and template output; invalidate after native, binding, dependency or build-option changes. |
| `build_standalone --use-current-build` | Package matching `bin/<configuration>` and Windows `build/launcher/<configuration>` outputs. |
| `ludork-toolchain editor package --repository-root . --without-templates` | Skip embedding the four native project bases. Use this option without `--templates`. |
| `ludork-toolchain editor package --repository-root . --templates <folder>` | Copy an existing four-template set in development mode. Keep outside the recreated `obj/editor-package` staging directory. |
| `ludork-toolchain editor package --repository-root . --use-current-editor-build` | Restore NuGet and publish matching Release editor/contract outputs with `--no-build`; refresh Content and locale in clean staging. |
| `ludork-toolchain editor package --repository-root . --launcher <file>` | Use a prepared launcher outside staging. |
| `ludork-toolchain editor package --repository-root . --version <base-version> --dev\|--release` | Override package metadata for this invocation; default channel is dev. |

The repository's `Game/` is the empty game. The four native project bases are built from it. Each additional game has its own overlay in `GameTemplates/<name>/` and a matching 96 × 96 PNG under `Editor/Assets/GameTemplates/`. The packer writes each base’s `Main.proj` from the selected template parameters and declares `"gameTemplate": "EMPTY"` for base validation. The original PNG stem is the editor locale key. Folder matching ignores case. Release downloads use the uppercase key, for example `GT_STG.tar.gz`. `EMPTY.png` selects the base directly. At creation, the editor copies or extracts the selected base, replaces whole files at matching relative paths from the selected overlay (except matching locale workbooks, which the official localisation plug-in merges by key when installed), and then writes the application entry and project settings. Gameplay overlays exclude generated paths and extensions case-insensitively. They also exclude hidden files and directories except the root `.emmyrc.json` and empty placeholders in `Assets/Musics/` and `Scripts/Common/`. Each gameplay archive contains only the selected template's files. MOTA and STG each own their leaderboard scripts and `Scripts/Common/` enums. With [Include Server](#ludork-server) selected, the editor applies the gameplay overlay’s `Server/lua/` scripts to the base server. Use `Server/lua/Main.lua` as the entry and keep modules beside it or in subdirectories; `Framework`, `Common` and `stub` are reserved for the framework, shared modules and declarations. Development editors always include the gameplay overlays, including builds made with `--without-templates`. Release editors obtain them from versioned Release assets.

After preparing the checkout, run `python tools/create_game_templates_local.py` to create or refresh all local C++ Source projects, or pass `Empty`, `MOTA` or `STG` to target one. Each sample has an independent `Main.proj`, a copy of the prepared C++ sources, and a local `Scripts/Entry.lua` generated from `Entry.lua.in` with the uppercase template key (`LudorkSample_EMPTY`, `LudorkSample_MOTA` and `LudorkSample_STG`) so settings and save directories stay separate.

Creation and refresh enable video playback (`"ffmpeg": true`) and install the FFmpeg sources, matching source archive and licence files (if the checkout lacks the prepared sources or archive, run `./.tools/Toolchain/ludork-toolchain build dependencies Game --repository-root . --only ffmpeg` first). Run **Construct** and **Export** in the editor to build the game and preview. A refresh applies upstream changes while keeping local edits; if both sides changed the same file, it prints the relative path before writing changes for that project so you can reconcile them or restore one side.

Each local sample starts with `IncludeServer` and `RunLocalServer` enabled. Each project keeps its own server sources, dependencies, build cache and local data. Refresh preserves the editor's **Run Local Server** choice. Run one local server at a time because they share the same loopback ports.

Each sample inherits the [shared Lua link](#ludork-server) from `Game/`. Empty tracks only `.gitkeep` in `Scripts/Common/`. Local data and `Main.proj` stay out of write-back.

Project Export writes `compiledContent` (`lua` and `meta` arrays of LF-joined source lines, with empty strings for blank lines) into Blueprint and Common Function JSON files and each existing General Data member `_graph`. Keep both arrays alongside the editable definition, and rerun Export if an older project still stores either field as a single string.

Review local changes before write-back, which synchronises whole files. Write back shared changes through `--write-back Empty` first, then check the overlays for unintended overrides.

Use `python tools/create_game_templates_local.py --write-back MOTA` to return edits to `GameTemplates/MOTA/`, including new overrides for edited inherited files. `--write-back Empty` writes to `Game/`, including `Game/Server/`. Writing back MOTA or STG updates only that template, including its `Scripts/Common/` and `Server/lua/` modules. Deleting an overlay-only file removes its authoring source. A gameplay overlay cannot represent deletion of a path also supplied by Game. To restore the inherited file, remove its override from the authoring directory and refresh. Build output, separate generated declarations, local project settings, saves and runtime caches stay in the working copy. They are excluded from composition and write-back even when Git reports them as untracked source files. The synchronization record is under `.GameTemplatesLocal/.state/`.

Development packaging regenerates native project bases unless `--templates` or `--without-templates` is given. Release packaging always omits templates and rejects `--templates`. Both modes require the prepared Toolchain bundle and the host Lua compiler, plus GNU Make on Windows; template-free builds do not require Game dependencies or the FFmpeg source archive. Standalone templates must contain matched previews; Source templates contain preview source. Source templates omit unused SFML test fixtures whose filenames conflict with macOS filesystem normalisation.

Templates retain editable material graphs with their exported `compiledContent` and the built-in `Data/DefaultMaterial.json`. They exclude published `Data/RuntimeSettings.json`/`.ldc`. Native caches supply runtime binaries, the Windows launcher and generated bindings, enums and preview data. Current Game content is still copied and validated. See [Project Templates](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=01%2F02) for retained files, export exclusions and release downloads.

`EDITOR_VERSION` is the editor base version; `GAME_VERSIONS` lists supported project versions and must include the current `v<major.minor>`. New projects use that current version. These are separate from a game's `packaging.version`; see [project compatibility](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=02%2F02#mainproj).

```bat
.tools\Toolchain\ludork-toolchain.exe editor package --repository-root . --release
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools\installer\build_installer.ps1 -Format msi
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools\installer\build_installer.ps1 -Format exe
```

For a development package, use `.tools\Toolchain\ludork-toolchain.exe editor package --repository-root . --version 1.0.1 --dev` without the installer steps.

```sh
./.tools/Toolchain/ludork-toolchain editor package --repository-root . --release
```

Packers freeze `obj/editor-package-metadata/BuildInfo.json` for package filenames, MSI, EXE and macOS bundles. Dev full versions append the UTC+8 `YYYYMMDDHH` build hour. Assemblies embed only the base version, channel and supported game versions; published assembly versions contain no Git commit or build-hour suffix. Reused editor outputs must match the snapshot's base version and channel. Dev packages copy the snapshot to the Windows root or macOS `Contents/Resources`; **About** reads its full version from that location and rejects missing or invalid metadata, including a version, channel or hour inconsistent with the assembly or `builtAt`. Direct source runs without a snapshot default to dev and display the base version. Formal editors display the embedded base version and omit `BuildInfo.json`, as do template archives. The snapshot under `obj` is not uploaded.

Windows publishing restores the editor and its two plug-in contract projects in locked mode using their checked-in `packages.windows.lock.json` files; macOS does not rewrite these Windows dependency graphs. Update the affected lock files with the configured SDK when changing dependencies. Managed Release builds map the checkout root to a stable source path. With unchanged compilation inputs, versions, channel and toolchain, a new packaging hour or an unrelated Git commit does not require different editor assemblies. Distribution `.tar.gz` files, installers and signed macOS bundles can still differ because of package metadata, container details or signatures.

Windows packages place a native `Ludork.exe` launcher at the root and the self-contained editor under `Binaries`. Root resources include `Locale`, `Licenses`, `BuildTools/Toolchain`, official plug-in sources and optional development `Templates`. Development packages include `Plugins` and `plugins.json` at the root for direct loading; release packages keep their installation payload under `BuildTools/OfficialPlugins/{Plugins,plugins.json}`. Packaging uses repository plug-in sources and never copies user data from `~/Ludork`. The launcher forwards arguments, streams and exit status, using the installation root as the working directory. Packaging invokes `--compile-locale` through it, validates staging before replacing `dist`, and restores the previous package on replacement failure. MSI and EXE shortcuts and `.proj` associations target this launcher.

Both installer formats use the release `dist` and the pinned WiX or Inno Setup toolset. Pass `[output.msi]` or `[output.exe]` after the format to override the destination. The script accepts `--build-info <file>`, defaulting to `obj\editor-package-metadata\BuildInfo.json`; the snapshot must match the embedded editor metadata. Default outputs are `obj/installer/output/Ludork-<version>-windows-x64.msi` and `.exe`. Definitions, the English agreement and helper sources stay under `tools/installer`; tool caches stay in `.tools` and intermediate files in `obj/installer/msi` or `obj/installer/exe`. Installer inputs and user data are rejected from editor payloads.

Both formats request administrator permission and install for all users under the system `Program Files\Ludork` by default, with a selectable directory. They register `.proj` as `Ludork.Project`, using the quoted root launcher and project filename. Windows retains protected per-user default-app choices; choose Ludork in Windows Default Apps when another app was explicitly selected. EXE includes its own uninstaller and an entry in Installed apps. Uninstall removes Ludork's own association only while its open command belongs to that installation and preserves associations another app took over. **Delete user data** is selected by default and removes only the verified initiating user's `~/Ludork`; clear it to retain data. Projects outside that directory and other users' data are preserved. Silent MSI uses `REMOVE_USER_DATA=0/1`; the EXE uninstaller uses `/REMOVEUSERDATA=0/1`, both defaulting to `1`. MSI cleanup runs only for explicit full removal, excluding repair and major-upgrade removal; service or unverifiable identities must use `REMOVE_USER_DATA=0`. EXE preserves data and reports manual cleanup when it cannot verify the initiating user, including cross-account UAC. See [User data directory](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=02/01#user-data-directory) for scope and failure behaviour. Same-format upgrades are supported; downgrades and another-format or legacy per-user installations require uninstalling the existing installation first.

The EXE **Install Official Plug-ins** option is selected by default. MSI also installs them by default; use `INSTALL_OFFICIAL_PLUGINS=0` to skip. Installing official plug-ins replaces the entire user plug-in directory and registry, including third-party and project plug-ins and their data. Close Ludork and preserve anything needed first. Skipping installation or repairing the editor does not reset plug-ins; uninstall follows the user-data choice above. Installation uses the invoking user's identity rather than another administrator's profile supplied during UAC; service-account installations must skip user plug-ins. Explicitly starting setup as another account instead targets that account. The `install-current-user` command saves operation and recovery details to `~/Ludork/Log/OfficialPluginInstall.log` when that directory is writable; failure to save this diagnostic log does not undo a completed installation.

On macOS, `ludork-toolchain editor package --repository-root .` requires Apple Silicon, a logged-in Finder session, .NET 9 SDK, CMake and prepared tools. It writes `dist/Ludork-<version>-macos-arm64.dmg` for macOS 13.3+. Resources live under `Contents/Resources`, with tools in `Contents/Resources/BuildTools`; the native `Ludork` launcher, self-contained `LudorkEditor` executable and .NET dependencies live under `Contents/MacOS`. The DMG includes `Ludork.app`, an Applications link and **Install Official Plugins**. The installer validates and replaces `~/Ludork/Plugins` and `~/Ludork/plugins.json`, including third-party plug-ins and `Plugins/.data`; failure attempts rollback and reports recovery details if rollback fails. To unregister file associations before removing the app:

```sh
/Applications/Ludork.app/Contents/Resources/BuildTools/unregister_editor.sh
```

The DMG packer configures Finder's layout on a temporary writable image, then creates a fresh HFS+ UDRW image from that mounted volume, retaining the layout, hidden payload and signing attributes. It remounts the fresh image without opening Finder, restores the volume's custom-icon flag (`C`), synchronises it and requires a normal detach before converting it to UDZO with the default compression settings. Forced detach is permitted only for the discarded layout image or failure cleanup; a publication image that cannot detach normally fails packaging. If cleanup cannot detach an image, its files and work directory are retained for recovery. Final-image validation checks the mounted filesystem with `diskutil verifyVolume`, the payload and application signatures before publication.

`editor-official-plugins prepare <source> <output-root>` copies the fixed official plug-ins and generates their registry. `editor-official-plugins validate <output-root>` checks exact directories, manifests, index and excluded user/build files. `editor-official-plugins install-current-user <payload-root>` validates the prepared payload, requires Ludork to be closed, and replaces the current user's plug-ins with rollback on failure. A backup cleanup failure is reported separately. Ordinary editor startup never installs or replaces official plug-ins.

For a repository checkout, explicitly prepare and install the official plug-ins after building Toolchain:

```sh
.tools/Toolchain/ludork-toolchain editor editor-official-plugins prepare Plugins obj/official-plugins
.tools/Toolchain/ludork-toolchain editor editor-official-plugins install-current-user obj/official-plugins
```

On Windows, use `.tools\Toolchain\ludork-toolchain.exe editor` instead. Windows development archives load their bundled plug-ins directly when launched through the root `Ludork.exe`; no user-directory installation is needed. To retry a failed installer plug-in operation, run `BuildTools\Toolchain\ludork-toolchain.exe editor editor-official-plugins install-current-user BuildTools\OfficialPlugins` from the installed release directory. These commands replace all existing user plug-ins and their data; they are deliberate installation operations, not startup commands.

All editor modes on Windows and macOS, including repository runs, use the current user's `~/Ludork` directory for persistent data. Windows typically resolves this to `C:\Users\<user>\Ludork`. No editor operation needs write access to Program Files. The shared locations are:

| Data | User-directory path |
|---|---|
| Settings, recent projects and window layout | `Ludork.plist` on macOS; `Ludork.ini` on Windows |
| Plug-ins, registrations and retained data | `Plugins`, `plugins.json` |
| Downloaded project templates | `Templates/v<base-version>` |
| Signing profile indexes | `*-signing.json` |
| Editor console logs | `Log/<stable-project-key>` |
| Windows WebView2 profile | `WebView2` |

The macOS settings file is an XML property list. Existing INI settings on macOS are not imported automatically.

Template cache validation and offline reuse use that user directory. Bundled development templates remain read-only package inputs. Locale initialisation reads packaged resources without rewriting them; `--compile-locale` is an explicit packaging command. Project files, build output and `EditorCache`, game runtime saves, system credentials and system-managed WebKit data retain their existing locations. Old paths are not automatically read or migrated: with Ludork closed, copy any settings, plug-ins and cache you need into the matching new locations before removing an old installation.

## Ludork Server

Both C++ Source bases include [Game/Server](../Game/Server/README.md), which contains the Node.js backend, management website, Lua modules and project scripts. The packer uses Git to select tracked files and untracked files allowed by `.gitignore` under `Game/Server/`. Keep installed dependencies, build outputs, credentials, logs and local data out of the templates. Standalone bases omit `Server/`.

Git tracks `Game/Server/lua/Common` as a directory symlink to `../../Scripts/Common`. On Windows, [clone with `core.symlinks=true`](../Game/Server/README.md#build-from-source) and ensure the account can create symbolic links. Both C++ Source templates and their `.tar.gz` archives preserve the relative link. Use an extractor that supports directory symlinks when unpacking manually.

With **Include Server** selected, New Project keeps the template’s `Server/` directory and link. Otherwise it skips the link and removes `Server/` from the staged project after copying or extracting the base. Moving the whole project preserves the link. Server builds validate it and copy shared Lua files into `lua/Common/` for deployment.

Creating a C++ Source project with a server requires Node.js 24 or newer and npm, and records `IncludeServer` and `RunLocalServer` in `Main.proj`. When both are enabled, Play prepares the project's server and waits until it is listening on loopback before starting the game, then stops the server when the session ends. Client packages exclude `Server/`; use the **Server** packaging target to build a separate deployment archive from project sources. See [Simple Server](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=06%2F01) for deployment, editor settings and production environment variables; [Native Client API](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=06%2F02) and [HTTP Protocol](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=06%2F03) cover client use.

`ludork-toolchain pack server-config generate <directory> <configuration> [--project <project>]` creates private `LudorkGenerated/ServerConfig.hpp`. Debug builds with local Play enabled use `http://127.0.0.1:6666`. Release builds read the explicit packaging environment. Set `LUDORK_SERVER_URL` to the public game origin, such as `https://game.example.com` or `http://host:7100`, without a project path. Each instance serves one project. Choose distinct game and management ports when packaging the server. Enabled builds define `LUDORK_SERVER_AVAILABLE`; disabled builds retain the public API but only log a diagnostic and return without starting operations or invoking callbacks. `server-config cleanup <project>` removes generated Release headers after packaging or cancellation. Templates explicitly clear credentials and disable integration. Do not edit generated headers.

## Pull requests and automated packages

PR validation selects additive checks from added, changed, deleted and renamed paths:

| Changed inputs | Required check |
|---|---|
| Engine/native build or `tools/runtime_formats/` | Release plain and FFmpeg templates on Windows x64 and macOS ARM64. The Windows plain job also compares the C++ and Python binary codecs against fixed samples. |
| Editor and its project/resource/generator dependencies | Avalonia builds, MCP contract checks and optional agent template installation on both platforms. |
| Lua, EmmyLua configuration, gameplay overlays and previews, Blueprint and material compiler inputs, and source data for exported Lua and GLSL | Compose Empty and the gameplay Source projects, then Export each with `dotnet Ludork.dll --export-project <project>`. For each project run `ludork-toolchain assets ui-assets validate <project> --registry <Standalone>/EditorCache/UiPreview.registry.json`, `ludork-toolchain check impl-boundary-check <project>`, and pinned `emmylua_check <project> --warnings-as-errors`. The Windows plain-template build supplies the native stubs, matching control registry, PreviewHost and host `luac`. The CI job uses the Standalone preview and project configuration during Export, then restores the Source configuration. |
| Windows installer definitions, helpers, packers and tool versions | Parse PowerShell/WiX XML, compile native actions and compile the real Inno definition with `/O-` on Windows. Full WiX linking and product-payload validation run during release packaging. |
| Server sources, shared Lua and tool versions | Check the generated protocol constants. In `Game/Server/`, run `npm ci`, `npm run typecheck`, `npm run lint` and `npm run build` with the pinned Server tools. Check the relative `lua/Common` link and the deployed directory. |
| Shared build/CI inputs | Every affected category. |
| Every PR | GlobalFunctions declaration and module-scope `require` check. |

`PR Validation` requires all selected checks to succeed. Failed, cancelled or unexpectedly skipped checks block it; unselected checks may skip, and documentation-only changes need no builds. New commits cancel older runs for the same PR. In the existing `main` branch rule or ruleset, require the GitHub Actions `PR Validation` status while preserving other protections; workflow files do not configure branch protection.

Native source preparation uses the [dependency download policy](#native-dependency-preparation) below. macOS CI sets pip's connection retries to three and its socket timeout to 60 seconds. Artefact downloads retain the download action's built-in retries.

Install the local staged-file check once per clone:

```sh
git config --local core.hooksPath .githooks
```

The hook runs `python -m Toolchain.cli check global-functions . --staged` against the index. Omit `--staged` to check the worktree. Python 3.12+ is required. Lua modules under `Scripts/GlobalFunctions` must not occupy native function-group/root-function paths or call `require` at module scope; the check includes native declarations hidden from Blueprint metadata.

| Workflow | Development output |
|---|---|
| [Export BuildTools](../.github/workflows/export-buildtools.yml) | Windows x64 and macOS ARM64 BuildTools archives without building the editor or native project templates. |
| [Export Package](../.github/workflows/export-package.yml) | Both editors, the four native project bases per platform, BuildTools and the cross-platform gameplay overlays. |
| [Export Package Windows](../.github/workflows/export-package-windows.yml) / [macOS](../.github/workflows/export-package-macos.yml) | The same complete package for one platform. |
| [Export Editor](../.github/workflows/export-editor.yml) | Both platforms with `--without-templates`, without game package verification. |
| [Export Editor Windows](../.github/workflows/export-editor-windows.yml) / [macOS](../.github/workflows/export-editor-macos.yml) | The same template-free package for one platform. |
| [Game Package Check](../.github/workflows/game-packages.yml) | Unsigned Empty builds without FFmpeg on Windows, Linux AppImage, macOS, Android, WebGL, iOS and HarmonyOS. Windows and macOS also package an editable Standalone template and check both player variants for editor modules. The Linux check extracts the AppImage in WSL2 and checks `usr/game/Main` and `usr/game/Binaries` for editor files and protocol markers. The Android, iOS and HarmonyOS checks enable device monitoring and verify the project ID in the native executable. The workflow discards the game packages. |

Each workflow in the table supports manual dispatch. Three workflows also check pushes to `main` independently. A push that touches all three areas starts all three workflows. The `paths` lists in the linked workflows define the exact inputs.

| Push inputs | Workflow |
|---|---|
| Toolchain sources, entry points, Python dependencies, host Lua compiler, GNU Make preparation or distributed build and packaging scripts | Export BuildTools |
| Game C++ and Lua, server Lua, game data, assets, gameplay overlays or game build inputs | Game Package Check |
| Editor, plug-ins, locale, managed project inputs, launcher or DMG resources | Export Editor |

After all seven builds pass, Game Package Check runs the pinned EmmyLua checker on Empty. It then compares the push's before and after commits and checks each changed gameplay template still present under `GameTemplates/`. The job checks every gameplay template on manual runs or when the previous commit is missing from the checkout. Each check composes and exports the project and runs `emmylua_check --warnings-as-errors` separately on the client and server workspaces. Only Empty is packaged. PR Validation keeps its own selection rules and runs the shared Lua checks in its existing template validation job. HarmonyOS uses repository variables `HOS_DEVECO_PACKAGE` and `HOS_DEVECO_SHA256` and is skipped on fork PRs.

Export Editor and Export Package run at 02:00 and 14:00 UTC+8 (`0 6,18 * * *` UTC). Each serialises its temporary runs. Only scheduled runs skip an unchanged commit, using the latest successful dual-platform temporary build of that workflow on the default branch. Successful manual and eligible branch builds update the same baseline. Other refs, tag packages, failed, cancelled and skipped runs do not count.

Ordinary branch pushes do not start Export Package. Its scheduled, manual and release builds run independently of Game Package Check. Game verification results do not gate the package success record or the draft Release.

Exports use clean runners without dependency or build caches. Editor and native template jobs call Export BuildTools for their host environment. Editor-only runs prepare Toolchain, `luac` and Windows GNU Make without building native templates. Complete packages share one prepared environment per host between the plain and FFmpeg builds, taking `luac` from the plain build. Artefacts are shared only within the current run.

Temporary packages use `--dev` and expire after seven days:

| Artefact | Layout |
|---|---|
| `Ludork-editor-<fullVersion>-windows-x64.tar.gz` | Template-free Windows package. The filename is also the artefact name. |
| `Ludork-<fullVersion>-windows-x64.tar.gz` | Complete Windows package. |
| `Ludork-editor-macos-arm64-<sha>` | Template-free macOS DMG artefact. |
| `Ludork-macos-arm64-<sha>` | Complete macOS DMG artefact. |
| `Ludork-BuildTools-<platform>.tar.gz` | Standalone BuildTools archive for `windows-x64` or `macos-arm64`. |

The Windows workflow uses the system `tar.exe` to create and check each development archive. The archives contain `Ludork.exe` at the root and download without an outer ZIP. Extract the complete package with `tar -xzf <archive>` in an empty directory with permission to create symbolic links. Both `Templates/Cpp/` and `Templates/Cpp-ffmpeg/` contain the [shared Lua link](#ludork-server).

Template-free consumers select a successful target-platform job with a unique unexpired exact-name artefact, continuing to earlier runs if unavailable. Combined Package consumers also require `Record successful package (<repository-SHA>)`; an unchanged scheduled run may succeed without producing artefacts. Editor-only baselines use `Record successful editor (<repository-SHA>)`.

Export BuildTools publishes a seven-day archive for each platform. Editor and package exports use the same archive checks on the packaged `BuildTools/` directory, including the signed macOS tools and the Windows release plug-in payload. Extract it with `tar -xzf <archive>` to run the native build and packaging commands from `BuildTools/Toolchain/`. On macOS, `ludork-toolchain editor package --repository-root . --with-build-tools` also writes the signed tools archive beside the DMG.

Push `v<EDITOR_VERSION>` for a stable release or `v<EDITOR_VERSION>-rc.N` for a release candidate, where `N` is a positive integer without leading zeros. Both tags run Export Package with `--release` and create or update a **draft** Release under the full tag. New RC drafts are marked as prereleases. The draft has generated notes and one `GT_<PNG stem>.tar.gz` per gameplay overlay alongside Windows MSI and EXE, macOS DMG, six native project bases (two shared Source bases and four platform-specific Standalone bases) and two `Ludork-BuildTools-<EDITOR_VERSION>-<platform>.tar.gz` archives. Installers use the numeric `EDITOR_VERSION` and omit templates. The installed editor downloads uncached templates from the published Release at `v<EDITOR_VERSION>`.

Both Windows installers reuse the same release payload and BuildInfo snapshot, and each has a separate seven-day workflow artefact. Installer creation and upload are restricted to release tag runs. Reruns remove obsolete Windows installer, macOS DMG, Server and BuildTools attachments from the draft. Published releases are not overwritten, and drafts are never published automatically. Only the upload job has `contents: write`.

Export Package uploads these archives directly (Export Editor uploads none). Source bases are identical on both platforms and uploaded only by the Windows job:

| Template | Artefact |
|---|---|
| Source | `game-source.tar.gz` |
| Source + FFmpeg | `game-source-ffmpeg.tar.gz` |
| Standalone | `game-standalone-<windows-x64\|macos-arm64>.tar.gz` |
| Standalone + FFmpeg | `game-standalone-ffmpeg-<windows-x64\|macos-arm64>.tar.gz` |

Gameplay overlays are uploaded as the `GameTemplates` artefact containing `GT_<PNG stem>.tar.gz`. All archives are `.tar.gz`. Release assets keep these names, and the editor downloads them by exact name (case-sensitive).

Archive roots contain project files, hidden configuration, licences and matching preview data. Template archives use UTF-8 path ordering, fixed timestamps and canonical entry metadata; unchanged content and executable flags produce identical archive bytes with the same compression toolchain, regardless of file modification times or archive filenames. Keep archive output outside the editor payload; macOS preserves executable permissions and relative library links. Public downloads use [Release Assets](https://github.com/JasonLeon01/Ludork/releases). Local checks do not establish hosted workflow success or branch-protection configuration.

### CI signing configuration

Both macOS package modes use the same secrets. Set `MACOS_SIGNING_CERTIFICATE` to a base64 `.p12`, with `MACOS_SIGNING_CERTIFICATE_PASSWORD` and optional `MACOS_SIGNING_IDENTITY`. Notarisation uses either `MACOS_NOTARY_APPLE_ID`, `MACOS_NOTARY_TEAM_ID`, `MACOS_NOTARY_PASSWORD`, or a base64 `.p8` in `MACOS_NOTARY_KEY` with `MACOS_NOTARY_KEY_ID` and `MACOS_NOTARY_KEY_ISSUER`. Without signing secrets the package uses ad-hoc signing.

## Toolchain maintenance commands

After preparing `.venv` with the platform's `tools/setup_python` script, run `.venv\Scripts\python.exe tools\build_toolchain_bundle.py` on Windows or `.venv/bin/python tools/build_toolchain_bundle.py` on macOS. The builder compiles the Python sources under `Toolchain/` into a single Nuitka standalone executable (`ludork-toolchain.exe` on Windows, `ludork-toolchain` on macOS) with shared native libraries and extension modules stored in `.tools/Toolchain`. Six top-level role subcommands group the commands under that executable. Compiler output and `compilation-report.xml` stay under `.tools/build/Toolchain`. Installed editors and standalone BuildTools archives keep the same bundle at `BuildTools/Toolchain` and require no system Python. Copy, sign and publish the entire bundle together; the executable alone is not a distributable tool.

| Subcommand | Responsibility |
|---|---|
| `ludork-toolchain build` | Native builds, dependency preparation, compiler selection, preview publication and project state |
| `ludork-toolchain codegen` | Native bindings, enum modules and cross-language constants |
| `ludork-toolchain assets` | UI assets, Lua compilation, animation export and resource preflight |
| `ludork-toolchain pack` | Game packages, templates, package metadata, content rules and signing |
| `ludork-toolchain editor` | Complete editor packaging, editor metadata, official plug-ins and publish trimming |
| `ludork-toolchain check` | Source implementation boundaries, UI adapters and GlobalFunctions rules |

Use `.tools/Toolchain/ludork-toolchain` from the checkout, with `.exe` on Windows. Run `--help` to list role subcommands, or `<role> --help` to list the commands under a role; the tables below use `ludork-toolchain <role>` without its directory. `ludork-toolchain pack create-templates` and `ludork-toolchain editor package` share template and editor content rules with package validation. Build and packaging commands consume the prepared executable; Python 3.12 is needed for initialisation and rebuilding the bundle.

CMake takes the complete bundle directory through `LUDORK_TOOLCHAIN_DIRECTORY` and resolves `ludork-toolchain` within it. IDE generation accepts the same directory through `--toolchain-directory`. Development-only checks may run from source, for example `python -m Toolchain.cli check global-functions .`; installed editors run the compiled executable.

On Windows, bundle backup, publication, rollback and cleanup retry temporary access or sharing failures for up to ten seconds per operation. A failed publication or post-publication smoke check restores the previous bundle; if rollback also fails, the error reports both failures and the backup path. Persistent failures report the operation and affected paths. Close processes using the bundle before retrying `.venv\Scripts\python.exe tools\build_toolchain_bundle.py` or `tools\init.bat`.

`runtime-versions.txt` records build/dependency versions; `runtime-files.json` records contents and the single-entrypoint layout. `ludork-toolchain build runtime-bundle validate <bundle-directory>` checks the manifest, rejects a linked executable entry, and checks macOS dynamic-library paths. The builder rebuilds bundles whose manifest or source stamp fails validation and loads every command before publishing the complete bundle. Windows tool builds use deterministic MSVC compilation, `/Brepro`, disabled incremental linking and Nuitka `--reproducible=yes`; identical outputs require the same paths, sources, dependencies and toolchain. Editor-only and complete-package `luac` builds may differ; these settings do not make whole installers or signed macOS bundles byte-identical.

`Toolchain/generated_files.py` provides byte comparison, single-file replacement, existing-permission preservation and marker-checked deletion. Generators own their encoding, ownership markers and obsolete-output selection; the UI generator also owns batch installation and rollback. See [generated output maintenance](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=04%2F07#regeneration) for unchanged-file timestamps and the binding completion stamp.

`Toolchain/lua_syntax` owns Lua tokenisation, string literals and identifier rules for the Python tools. Import `tokenize` from `lexer`, `decode_string_literal` and `lua_string` from `literals`, and `is_identifier` and `lua_key` from `identifiers`. Tokens retain their complete source text, zero-based character spans with exclusive ends, and one-based lines/columns; decoded strings are separate byte values. The rules match the project's Lua 5.5 configuration, including `LUA_COMPAT_GLOBAL`. Consumers apply UTF-8 and business restrictions, and translate `LuaSyntaxError` into their own path-qualified diagnostics and exit codes. This layer neither executes Lua nor analyses business scopes.

`Toolchain/tool_process.py` owns child-process execution, captured or streamed output, timeouts, cancellation and process-tree cleanup. It returns the exit code and untrimmed output; `package_process.py` supplies packaging error interpretation. Callers retain JSON parsing, business exit codes, retry decisions and secret redaction. The editor uses `Editor/Services/ToolProcessRunner.cs` for the corresponding one-shot calls; `ProjectStateWorker` retains its persistent JSON Lines request protocol.

### Shared build tasks

Source checkouts and installed editors use `ludork-toolchain build native-build`. The editor launcher and host Lua compiler each have a separate repository build command for local and CI use:

| Command | Responsibility |
|---|---|
| `ludork-toolchain build native-build <project> <Debug\|Release> [--standalone] [--tools-directory <tools>]` | Configure CMake, build the selected desktop target and check its result; Main builds publish the [native build state](#native-build-state). |
| `ludork-toolchain build editor-launcher --repository-root <repository> --build-directory <build> --version <base-version>` | Build the host editor launcher from `Launcher/` in Release at `<build>/bin/Release/Ludork.exe` (Windows x64) or `<build>/bin/Release/Ludork` (macOS arm64). |
| `ludork-toolchain build lua-compiler --repository-root <repository> [--build-directory <build>] [--install-directory <output>]` | Build and install the host Lua compiler in Release from prepared Lua sources. Defaults are `obj/editor-luac` and `.tools/Lua` beneath the repository. |

`native-build` locates the checkout's `tools` or the installed `BuildTools` directory from its executable. Use `--tools-directory` to select another prepared tools directory. `--target` defaults to `Main`; `PreviewHost` builds and validates the preview, and Windows also accepts `LudorkLauncher` for the game-package launcher. `--repository-root` enables the source checkout's complete dependency-cache reuse for Unix Main builds, and `--luac-cache-file` selects where CMake publishes the host Lua compiler. The checkout command also infers the applicable repository root and Lua compiler cache path. Platform compiler selection and output directories follow the [native build contract](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=04%2F01#build-the-project).

Desktop Debug builds and `native-build --standalone` produce `LudorkEditorBridge` and `LudorkLiveDebug` next to `Main`. The latter command sets `LUDORK_BUILD_STANDALONE=ON` even in Release. Other builds reset that option to `OFF`. The editor requests the bridge for Play and loads Live Debug separately when enabled. A normal desktop Source Release omits both modules and the profiler.

Editor packaging calls the same launcher builder unless `--launcher` supplies a prepared executable. CI restores Toolchain before building the launcher and passes that output to packaging. Editor-only preparation runs `lua-compiler` after preparing Lua sources; it does not configure Game. CI continues to own environment setup and artefact handoffs.

### Native dependency preparation

In a source checkout, `tools/init.sh` and `tools/init.bat` prepare the native dependencies first, then call `tools/luasf/initialize.py <project>` directly with Python 3.12. The Windows and macOS prepare jobs in the [templates workflow](../.github/workflows/build-templates.yml) run the same two steps. The LuaSF generator is a checkout script, not a Nuitka Toolchain command. Template builds and exported C++ Source projects use the prepared LuaSF and LuaGlue sources directly; they do not need the generator or LLVM 18 to build those bindings.

To prepare dependencies separately after building Toolchain, run `ludork-toolchain build dependencies <project> --repository-root <repository>`. It reads `versions.conf` without executing it and prepares six dependencies concurrently. Repeat `--only` to select from `sfml`, `lua`, `lua_cjson`, `zlib`, `ixwebsocket` and `ffmpeg`; editor-only preparation selects `--only lua`. A successful full Windows invocation also prepares GNU Make; selected-dependency invocations do not.

Matching `.ludork-version` markers and required files allow installed sources to be reused. Lua archives must match `LUA_SHA256`. Set `SFML_SOURCE_ARCHIVE` only to [import a local SFML source archive](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=04%2F01#third-party-source-dependencies): this replaces the project's SFML tree without changing `versions.conf`. FFmpeg retains `ThirdPartySource/ffmpeg-<version>.tar.gz` for source distribution and re-extracts it on each invocation, checking the pinned commit's source root and the `RELEASE` value. Keep that archive with FFmpeg-enabled templates and distributions.

Downloads use curl 7.71 or newer on both platforms, with at most four attempts, a 15-second connection timeout, a five-minute limit per attempt and five seconds between retries. No new attempt starts after the 15-minute retry window. All curl transfer errors, including TLS connection resets, can retry; HTTP errors also use this bounded retry policy. Each retry replaces the partial archive written through curl's output-file option. Exhausted download failures and archive/hash validation failures stop preparation before publication. Sources are validated in staging before replacement. Failed replacement restores the previous dependency; failed rollback retains recovery files and reports their path. One dependency failure does not cancel independent preparations. Cancelling stops active download processes and cleans temporary files; overlapping preparation of the same project is rejected.

To regenerate bindings for a local SFML-ME development tree already installed at `<project>/Engine/ThirdParty/SFML`, run **only** the generator from the checkout root. Use the Python 3.12 environment prepared by `tools/setup_python` (`Game` is the sample project):

```sh
.venv/bin/python tools/luasf/initialize.py Game
```

```bat
.venv\Scripts\python.exe tools\luasf\initialize.py Game
```

The generator reads `SFML/include` without downloading or replacing SFML. It reuses the `LuaSF` and `LuaGlue` directories beside `SFML` when their files and markers match the host, generator and headers. Otherwise it validates both outputs before replacing the pair, including any local edits in them. The generator and LuaGlue sources come from [Jason Leon's LuaSF-AutoGenerator](https://github.com/JasonLeon01/LuaSF-AutoGenerator) (MIT).

When generation is needed, the script prepares its private `.tools/luasf-python` environment and installs the Python binding pinned in [`tools/luasf/requirements.txt`](luasf/requirements.txt) (`clang==18.1.8`). Supply LLVM 18 and the host C++ headers separately: on macOS use `llvm@18` and a macOS SDK discoverable by `xcrun`; on Windows use LLVM 18 with the MSVC C++ headers and Windows SDK. For a non-standard LLVM installation, set `LIBCLANG_PATH` to the absolute filename of `libclang.dylib` or `libclang.dll`, not its containing directory.

### Packaging metadata

`Toolchain/packaging_constants.py` owns shared lists and exit codes; `packaging_names.py` owns static `APP_NAME` parsing and filenames; `packaging_metadata.py` owns release settings and the per-invocation timestamp; `resource_constants.py` owns resource groups, prefixes and extensions. Rebuild Toolchain after editing these sources (or `editor_protocols.py` / `ui_schema.py`); MSBuild generates the corresponding C# constants in its intermediate directory.

Package metadata, content queries and output preparation have separate commands:

| Command | Purpose |
|---|---|
| `ludork-toolchain pack content list <name> [--separator space] [--windows]` | Print a list, one entry per line by default; optionally use one line or Windows path separators. |
| `ludork-toolchain pack metadata app-name <project-root> [--artifact]` | Print the static application name or its safe filename form. |
| `ludork-toolchain pack metadata check <project-root> [--version <version>] [--dev\|--release]` | Validate identity, System title and release settings; invalid or missing metadata exits 23. |
| `ludork-toolchain pack metadata release-version --version <version> [--dev\|--release]` | Print version-preview JSON without a project. |
| `ludork-toolchain pack metadata release-build-info <directory> --version <version> [--dev\|--release]` | Write `BuildInfo.json` and print its full version. |
| `ludork-toolchain pack metadata build-info <file> --field <name>` | Read a validated field, including `fullVersion`, `dev` or `appleBuildVersion`. |
| `ludork-toolchain pack metadata resolve <project-root> <output-json> [overrides]` | Freeze metadata once per packaging invocation. |
| `ludork-toolchain pack metadata package-name --metadata <snapshot-json>` | Print the versioned artefact name. |
| `ludork-toolchain pack output prepare <project-root> <dist-root> --metadata <snapshot-json>` | Prepare `<dist-root>/<game>-<full-version>`, preserving siblings; reject links/ancestors or protected-content overlap. |
| `ludork-toolchain pack metadata write-build-info <runtime-root> --metadata <snapshot-json>` | Write staged `Data/BuildInfo.json` before finalisation. |
| `ludork-toolchain codegen project-tool-constants <output.cs>` | Generate `Ludork.Services.ProjectToolConstants`. |

List names are `editor-cache-directory`, `package-cache-directories`, `resource-groups`, `runtime-legal-files`, `template-names`, `cpp-template-names`, `standalone-template-names`, `plain-template-names`, `ffmpeg-template-names` `native-lua-files` and `native-enum-directories`. Reuse one metadata snapshot throughout a pack; BuildInfo readers reject fields inconsistent with their version/time.

Additional Toolchain commands:

| Command | Purpose |
|---|---|
| `ludork-toolchain editor editor-build-metadata csharp <versions.conf> <output.cs> [--build-info <snapshot>]` | Generate assembly metadata; without a snapshot, use development metadata. |
| `ludork-toolchain editor editor-build-metadata validate-payload <root> --build-info <snapshot> [--content-root <directory>]` | Validate dev/release BuildInfo placement. |
| `ludork-toolchain pack game-template archive <repository> <output-directory>` | Archive each gameplay overlay once for all platforms. |
| `ludork-toolchain pack game-template validate-project <root> --template <name> --stage <stage> [--include-server]` | Validate a base template (`base`) or a staged project after applying a gameplay overlay (`composed`), returning the entry template as a JSON string and exiting with code 23 when invalid. |
| `ludork-toolchain pack game-template apply <overlay> <project>` | Copy gameplay files over a staged project by relative path. |
| `ludork-toolchain pack template-archive <templates-root> <output-directory> --platform windows\|macos` | Archive all four game templates. |
| `ludork-toolchain pack configure-project-template <Main.proj> <cpp:true\|false> <ffmpeg:true\|false> --versions-config <versions.conf> [--version X.Y.Z]` | Configure template version metadata. |
| `ludork-toolchain codegen engine-constants <EngineState.hpp> <output.cs>` | Generate editor constants during .NET builds; C++ owns the cell size. |
| `ludork-toolchain codegen runtime-constants csharp <output.cs>` | Generate `Ludork.Services.RuntimeConstants` during MSBuild from the shared resource, editor-protocol and UI-schema definitions. |
| `ludork-toolchain codegen runtime-constants cpp <project-root> <output-directory>` | Generate neutral headers under `LudorkGenerated`, including `NetProtocolConstants.hpp`, `EditorProtocolConstants.hpp`, `ResourceFileConstants.hpp` and `UiLimits.hpp`. |
| `ludork-toolchain codegen runtime-constants ts Game [--check]` | Generate `Game/Server/backend/net-protocol.generated.ts` from `Toolchain/runtime_formats.py`. Keep this file with the server sources. Pass `--check` to report missing or stale output without writing. |

`runtime_formats.py` owns archive, encrypted-payload, network-protocol and embedded material-analysis version definitions; `editor_protocols.py` owns Bridge, Profiler, PreviewHost and ProjectStateWorker constants; `ui_schema.py` owns native UI limits and the shared editor schema. Runtime constants also read the single decimal `LUDORK_MAX_SHADER_LIGHTS` definition (1–256) in `Engine/Shaders/Lighting/UnoccludedLightPass.frag`. CMake generates headers for game, preview and no-Lua builds under Intermediate, without rewriting identical output. Rebuild Toolchain and native code after changing Python definitions, and rebuild native code after changing built-in shaders or the light limit.

The same command embeds GLSL from `Engine/Shaders/<Module>/` into `LudorkGenerated/Shaders/<Module>.hpp`. Use PascalCase directory and file names. A `.vert` or `.frag` file becomes a `Vertex` or `Fragment` symbol in the module namespace. Nested directories add namespaces. Register complete programs explicitly and use shared fragments only when assembling their consumers. Project shaders under `Assets/Shaders` remain runtime assets.

### UI generation and previews

See [UI Authoring Workflow](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=03%2F04%2F01) for View/Controller ownership and [PreviewHost Build and Publication](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=07%2F05) for Source/Standalone lifecycle and package exclusions.

| Toolchain command | Purpose |
|---|---|
| `ludork-toolchain assets ui-assets generate <project-root> [--check]` | Generate Lua Views and window declarations; `--check` reports missing, stale or obsolete output without writing. |
| `ludork-toolchain assets ui-assets manifest <project-root>` | Read-only JSON of input paths/SHA-256 hashes and expected/existing output paths, including window modules and Controller declarations. |
| `ludork-toolchain assets ui-assets validate <project-root> [--registry <path>] [--structure-only]` | Validate UI assets; full validation requires source JSON for referenced data, whereas structural validation needs no preview registry. |
| `ludork-toolchain check ui-adapter-check <project-root>` | Check native adapter consistency. |
| `ludork-toolchain build preview validate <project-root>` | Check published preview artefacts. |
| `ludork-toolchain build preview ensure <project-root>` | Recover missing or mismatched Standalone preview JSON. |
| `ludork-toolchain build preview registry <project-root>` | Ensure and print the project registry path. |
| `ludork-toolchain build preview begin-build <project-root> <bin-directory> --configuration <Debug\|Release>` | Stop project preview connections and mark a build pending. |
| `ludork-toolchain build preview publish <project-root> <bin-directory> --configuration <Debug\|Release>` | Publish matched metadata after linking and dependency preparation. |
| `ludork-toolchain build preview copy <source-project> <target-project>` | Copy matched binaries to `Binaries` and preview JSON to `EditorCache`. |
| `ludork-toolchain build preview copy --runtime-directory bin/<configuration> <source> <target>` | Reuse copied native-cache outputs without another `Binaries` copy. |

UI generation reads assets and declarations without executing Lua or requiring a Host. Window modules need direct `require` imports and one final `return Ui.DefineWindow(...)`; the optional native base defaults to `Engine.Canvas`. Conflicts are checked before writes; unchanged files retain timestamps and only obsolete generator-marked files are removed. Neither `generate` nor `manifest` runs plug-in hooks or publishes a complete editor Export record. Low-level builds/run/pack commands consume existing project exports; mobile `--check` is preflight only.

System descriptors belong to the project's `Engine/Source/Core/include/UI/UiControlAdapterDescriptors.hpp` and are exported by `PreviewHost --describe`; tools read project JSON rather than an embedded control table. Publication combines `--describe` with `--build-info`, writing only `EditorCache/Preview.json` and `EditorCache/UiPreview.registry.json`. Both files use `formatVersion` 1; each registry property includes a `limits` object, and the manifest records a safe project-relative runtime directory, binary names, configuration and registry identity. The build ID hashes declared binaries and exact UTF-8 registry bytes, including the final LF under the fixed registry filename. Identical content is not rewritten.

Preview copy preserves unrelated cache content and identical shared libraries, rejecting dependency mismatches. Standalone recovery replaces only the two JSON files and is blocked by `Preview.building`; Source metadata requires a rebuild. Staging validation passes `--registry <source-project>/EditorCache/UiPreview.registry.json` explicitly. Native caches need current publication metadata before reuse; no old-path fallback is provided.

On macOS, preview binaries keep `@loader_path` and relative library links; publication checks dependencies/signatures without relocating shared libraries. Mobile packers prepare a local desktop registry and supply it to resource validation and cross-CMake; no mobile Host is executed or desktop preview included in the device package. Descriptors must be platform-independent.

Validate host-to-implementation dependencies with:

```sh
.tools/Toolchain/ludork-toolchain check impl-boundary-check Game
```

```bat
.tools\Toolchain\ludork-toolchain.exe check impl-boundary-check Game
```

The checker discovers same-name C++ host/directory and Lua host/module pairs, excluding Lua children with their own mirrored declarations. It reports reverse dependencies, host definitions in implementation folders, Lua partial-class/mixin reuse and Standard ClassRuntime layer violations. Private-header checks cover Engine (including EditorBridge and LiveDebug) and Application, including parent headers reached through include roots. First-party Engine C++ must not embed `Source.*` project Lua module paths or refer to those types in binding annotations; this check covers static strings and does not trace dynamically constructed paths. CMake exposes the incremental `ImplBoundaryValidate` target; its invalidation rules are documented under [Host and implementation sources](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=04%2F01#host-and-implementation-sources). Direct checker commands, including native CI's invocation, always run the full check.

### Material export

Run project **Export** to compile each graph into `compiledContent` in its material JSON and generate `Data/DefaultMaterial.json`. Keep the exported files in version control. PreviewHost compiles unsaved snapshots in memory. The game reads exported GLSL and prepares platform shaders at startup. See [Materials](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=02%2F14#exporting-materials).

The package finaliser writes `Data/RuntimeSettings.json` with `encryptShaders` and `encryptData` in staging before data encryption and archiving. The runtime uses these options to prepare platform shader caches. Without the settings file both default to false. Editable projects and templates omit it.

### Binary format checks

Run `python -m tools.runtime_formats.golden_test` to check the Python toolchain alone. To include native readers and writers, run these commands from the repository root in an MSVC developer shell on a prepared Windows checkout:

```sh
cmake -S tools/runtime_formats -B obj/runtime-formats -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build obj/runtime-formats --config Release --target LudorkRuntimeFormatsTest
python -X utf8 -m tools.runtime_formats.golden_test obj/runtime-formats/bin/Release/LudorkRuntimeFormatsTest.exe
```

The test builds the runtime without Lua and checks LDC data, shader payloads and LDPak archives against fixed vectors. When zlib versions produce different compressed bytes, it compares the header and uncompressed content independently. Review any vector changes against the format specification before editing; running the test never rewrites them.

## Game packaging options

For identity, release versions, output layouts, encryption and platform prerequisites, see [Run, Debug and Package](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=02%2F11). Run project **Export** first. Direct pack commands consume the generated modules, embedded Blueprint chunks and material programs. Editable Standalone conversions keep the original graphs and plaintext sources.

`Toolchain/package_resources.py` prepares mobile runtime resources by copying project inputs once into a temporary working directory and reusing the package's metadata and prepared UI registry. `finalize_package.py` owns the shared conversions and validation; the `finalize-package` command retains transactional cloning for existing input directories. `package_staging.py` publishes completed resource directories and owns recovery and cleanup; see [mobile resource preparation failures](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=02%2F11#packaging) for retained outputs and recovery files.

Desktop game preferences and saves use `~/<APP_NAME>/` in editor Play, IDE launches, direct runs and packaged games: `Main.plist` on macOS, `Main.ini` on Windows and Linux, and `Save/` on all three. Projects with the same `APP_NAME` share this data for the current user. `APP_NAME` remains the static declaration in `Scripts/Entry.lua`; changing it selects a different user directory without migrating files. iOS retains `~/Library/Application Support/<APP_NAME>/`, and Android and HarmonyOS retain their app-private user-data roots. The runtime launches an explicit command-line script or `Scripts/Entry.lua`; it does not read a project-local configuration to choose the entry. Templates and game packages continue to exclude local settings and saves. See [Game configuration](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=02%2F02#game-configuration) for the path APIs and configuration behaviour.

| Option | Behaviour |
|---|---|
| `--version <base-version>`, `--release` | Override project release settings for this invocation. |
| `--dev` | Append the UTC+8 build hour; C++ Source only, still a Release native build. |
| `--compile-lua` | Compile staged scripts to `.luac` with `luac -s`. Join and compile `compiledContent.lua` and `compiledContent.meta` separately, replacing each array with a single Base64 bytecode string in staging. Selecting the whole `Scripts` directory via a packaging hook compiles both fields as well, whereas compiling only a subdirectory leaves them as source lines. The game selects the loader from the field type and rejects mixed representations. |
| `--encrypt-data` | Convert staged JSON, including embedded material GLSL, to binary `.ldc` independently of Lua compilation. WebGL uses JSON. |
| `--encrypt-shaders` | Encrypt standalone shader files in `Assets/Shaders`. Materials remain readable JSON when data encryption is off. |
| `--enable-virtual-joystick` | Include the on-screen stick in `android-pack`, `ios-pack`, `xcode-project --platform ios`, `harmony-pack` or `web-pack` builds. Defaults to off. It is visible on title, menu and map screens on mobile devices and in browsers. The default game uses its four directions for map movement. |
| `--enable-performance-monitor` | Allow attachment to this running game in `android-pack`, `harmony-pack`, `ios-pack` or `xcode-project --platform ios`. Defaults to off on every build, independently of `--dev`. Requires a C++ Source runtime with monitoring support. |
| `--enable-h5mota-api` | Enable [h5mota integration](#webgl-game-packages) for this `web-pack` build. Defaults to off and works independently of Ludork Server. |
| `--encrypt-saves` | Build a native C++ Source player with `LUDORK_SAVE_AS_LDC=ON`; Standalone rejects this option. |
| `--use-ldpak` | Archive complete staged Assets/Data/pruned Scripts after encryption for native player packages. |

**Device performance monitoring.** New projects store a unique `projectId` in `Main.proj`. For an older project with an updated runtime, the first monitoring build or export adds it if absent. A preflight with `--check` leaves the project unchanged. Preserve the ID across checkouts of the same project. Use a fresh UUID for a copy that becomes a different game. Rebuild the game after changing its ID. The ID identifies the project and is not a secret.

Start the monitoring build and scan from the project's Performance Monitor. Android requires Android Studio and ADB on Windows or macOS. HarmonyOS requires DevEco Studio and HDC on macOS. iOS uses the macOS USB service directly. Only builds with `--enable-performance-monitor` compile the mobile profiler and listen on device loopback. Mobile builds omit the desktop command channel. Scanning does not install a package or start a game.

Every player package removes editor data from the staging copy before data encryption and archiving. The finaliser removes `graph` from Blueprints, `graph` and `editor` from materials, and `nodeGraph` and `startNodes` from Common Functions and General Data member graphs. It preserves existing `type` fields, other resource data and `compiledContent`.

Run `ludork-toolchain pack content validate-exports <project>` to check exported material programs and the structure of Blueprint, Common Function and General Data member chunks before packaging without comparing source hashes or regenerating code. Keep `Data`, `Data/DefaultMaterial.json`, the `Materials`, `Blueprints`, `CommonFunctions` and `General` directories and all entries beneath them free of symbolic links and directory junctions. Desktop, WebGL and mobile packagers run this validation before building (mobile packagers exit with code `23` on failure), whereas WebGL, Linux and mobile `--check` and Linux `--prepare` skip it.

To compile embedded Blueprint code without `--compile-lua`, call `CompileLuaDirectory("Scripts")` from a before-Pack plug-in or list `Scripts` in `LUDORK_PACK_COMPILE_LUA_DIRECTORIES` (one project-relative path per line); listing only a subdirectory such as `Scripts/Source` compiles that directory alone.

`ludork-toolchain assets validate-ldpak-source <runtime-root>` runs source preflight. Standalone save defaults use `SAVE_AS_LDC` before any `require` in Entry; see [Saves](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=03%2F05%2F06#saves). Retain matching unstripped native outputs and debug symbols for release diagnostics.

Final distribution symbol handling is platform-specific:

| Platform | Packaging step |
|---|---|
| Windows | Exclude separate PDB files; do not run a generic strip tool on EXE/DLL files. |
| Linux | Strip the staged native player during CMake installation into the AppDir. |
| macOS | Apply `strip -x` to staged Main and real dynamic libraries, skipping symlinks, then sign. Preserve source `bin`, templates and shared preview libraries. |
| iOS | The Release build phase runs `strip -x` on the staged executable before signing. Input static libraries remain intact. |
| Android | Apply NDK `llvm-strip --strip-unneeded` to staged `libludork.so` before Gradle packaging. |
| HarmonyOS | Hvigor strips Release native libraries before HAP signing; do not modify signed HAPs. |

### Linux AppImage CLI

Run the Windows pack tool against an exported C++ Source project. The optional second directory selects the destination for `<game-name>-<full-version>-linux-x86_64.AppImage`. It accepts the standard game packaging options above. For player startup and the compatibility baseline, see [Linux AppImage packaging](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=02%2F11#linux).

```powershell
.tools\Toolchain\ludork-toolchain.exe pack linux-pack --probe
.tools\Toolchain\ludork-toolchain.exe pack linux-pack --check --distribution Ubuntu .GameTemplatesLocal\Empty
.tools\Toolchain\ludork-toolchain.exe pack linux-pack .GameTemplatesLocal\Empty
```

`--probe` reports a usable x86_64 WSL2 distribution with Windows interoperability as JSON. `--distribution <name>` selects a registered distribution explicitly. `--check` inspects prerequisites. A normal build prepares missing dependencies automatically on Ubuntu and Debian. Use `--prepare` to run that preparation separately. The build log identifies the distribution and glibc version. Build products and verified AppImage tools are cached inside the distribution under `${XDG_CACHE_HOME:-$HOME/.cache}/ludork/linux-pack`.

### HarmonyOS and Android CLI

Both targets require a C++ Source project. HarmonyOS builds on Apple Silicon macOS. Android builds on Windows x64 or Apple Silicon macOS. See [HarmonyOS packaging](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=02%2F11#harmonyos) and [Android packaging](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=02%2F11#android) for Studio installation, platform requirements and output names.

```sh
./.tools/Toolchain/ludork-toolchain pack harmony-pack .GameTemplatesLocal/Empty
./.tools/Toolchain/ludork-toolchain pack android-pack --version 1.0.0 --release .GameTemplatesLocal/Empty
```

```bat
.tools\Toolchain\ludork-toolchain.exe pack android-pack --check .GameTemplatesLocal\Empty
.tools\Toolchain\ludork-toolchain.exe pack android-pack --version 1.0.0 --release .GameTemplatesLocal\Empty
```

HarmonyOS uses OpenGL ES 3 on phones, tablets and 2-in-1 devices. `ludork-toolchain pack harmony-pack` produces one API 22 `<game-name>-<full-version>-harmony-unsigned.hap`. Add `--sign --keystore <absolute-p12-path> --certificate <absolute-cer-path> --profile <absolute-p7b-path> --key-alias <alias>` for a signed HAP. Provide exactly two UTF-8 newline-delimited passwords on stdin: keystore password, then key password (repeat the value if equal).

```sh
printf '%s\n%s\n' "$HOS_STORE_PASSWORD" "$HOS_KEY_PASSWORD" |
  ./.tools/Toolchain/ludork-toolchain pack harmony-pack \
    --sign --keystore "$HOS_KEYSTORE" --certificate "$HOS_CERTIFICATE" \
    --profile "$HOS_PROFILE" --key-alias "$HOS_KEY_ALIAS" /absolute/path/to/game
```

A signed package requests system clipboard read access only when the verified Profile authorises `ohos.permission.READ_PASTEBOARD` by ACL or access level. Packaging without signing omits this permission.

Hvigor first builds unsigned. Signing invokes `hap-sign-tool.jar sign-app` with `localSign`, `SHA256withECDSA` and API 22, verifies signature/Profile/bundle/version/libraries, then atomically publishes the signed HAP. Failures retain existing successful output; temporary signing work is cleaned and credentials are not persisted. `--check` validates without building or publishing; with `--sign`, it consumes the same passwords and checks tools, key and valid matching Debug/Release Profile. Add `--export-to-device` with signing to install and launch; `--check --export-to-device --sign` checks device match/authorisation without installing.

Run `ludork-toolchain pack android-pack <project> [dist]` on Windows or macOS. The packer looks for the SDK under `ANDROID_SDK_ROOT`, then `ANDROID_HOME`, then `%LOCALAPPDATA%\Android\Sdk` on Windows or `~/Library/Android/sdk` on macOS. It uses the first existing directory. `--check` prints the selected SDK Platform, Build Tools, NDK, CMake and native build tool. For each Android SDK component, the packer selects the lowest complete stable version installed within the [supported range](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=02%2F11#android).

Set `LUDORK_CMAKE` to override the host CMake executable. Windows uses Ninja on `PATH` and macOS uses `/usr/bin/make`. Keep the Gradle wrapper, its JAR, configuration and notices under the project's `Engine/PlatformHosts/Android`. Windows templates include `gradlew.bat`, and macOS templates retain the executable `gradlew`. The wrapper uses Gradle 9.5.0 with Android Gradle Plugin 9.3.0.

Android signing uses `--sign --keystore <absolute-path> --key-alias <alias>` and the same two-password stdin protocol. `--check` validates without publishing. Signed output is verified before publication and credentials are not persisted. Add `--export-to-device` with `--sign` to install and launch the signed APK through `platform-tools/adb` on one connected, authorised `arm64-v8a` Android 7.0+ (API 24+) device (`--check --export-to-device --sign` checks device eligibility without building or installing); without `--export-to-device`, the command never installs or launches the APK. `ios-pack`, `harmony-pack` and `android-pack` also accept `--probe-device` without a project directory, printing `{"connected": true}` and exiting `0` when at least one eligible device is ready or exiting `21` otherwise. Reuse the same signing key for application updates.

## WebGL game packages

Run `ludork-toolchain pack web-pack <project> [dist]` on Windows or macOS. Use `--tools-directory <tools>` to override the checkout or installed tools directory. Before entering Lua, the Web host downloads the complete `Main.data` containing the staged `Assets`, `Data` and `Scripts`, including videos. The player uses plain save files. Choose `--release` or `--dev`, and optionally pass `--compile-lua` for Lua bytecode. Server settings use the existing process environment and Web targets accept HTTP or HTTPS. Use `--check` for prerequisite validation and `--emsdk <directory>` to select an installed SDK explicitly.

For [h5mota statistics and score submission](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=02%2F16), run `ludork-toolchain pack web-pack --enable-h5mota-api <project> [dist]`. The API uses the exact `APP_NAME` from `Scripts/Entry.lua` as the registered game name. Deploy the fixed lowercase `main.js` alongside the hashed runtime files and any generated `project/` files. Include the same flag with `--check` to validate the project's h5mota support and metadata before building.

Use `--initial-heap-mib 64`, for example, to reserve a 64 MiB dynamic Wasm heap at startup. Omitting the option selects the SDK default on each build. Static data and the main stack are additional, and memory can grow in either configuration.

The packer locates Emscripten SDK 7.0.0 through the explicit argument, `EMSDK`, then `emcc` on `PATH`. CMake and Ninja must also be available. FFmpeg projects additionally require Bash and GNU Make (Git Bash on Windows). Ludork enables `SFML_WEB_USE_JSPI` and uses native Wasm exceptions for C++ and Lua protected calls. Before packaging, [prepare a JSPI-capable SFML source tree and regenerate LuaSF and LuaGlue](#native-dependency-preparation). The prerequisite check identifies dependencies that need updating.

The native preview supplies the UI registry. Resources reuse `prepare_runtime_resources` and the common finaliser in `build-web/resources`; Web native builds use `build-web/bin/Release`. The final `dist/<game-name>-<full-version>-webgl` directory is published transactionally only after `index.html`, `Main.js`, `Main.wasm` and `Main.data` exist, preserving an earlier package on failure. The packer publishes `Main.js`, `Main.wasm` and `Main.data` with content-hashed filenames (`Main.<hash>.js`, `Main.<hash>.wasm`, `Main.<hash>.data`) referenced from `index.html` for safe static caching. When the project sets a system icon (`Data/Configs/System.json` → `icon.value`), deploy the generated `favicon.<hash>.png` alongside `index.html`. Available legal files and FFmpeg source/build materials accompany it. CLI callers must export beforehand. See [WebGL deployment and browser behaviour](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=02%2F11#webgl).

## Editable Standalone projects

Run `ludork-toolchain pack standalone-pack` on an exported C++ Source project. It builds the current desktop platform in Release through `build_standalone`, then publishes an editable project with its launcher, runtime libraries and matching preview. It does not create a game distribution or regenerate Export outputs.

The editable project's `Binaries/` must include both editor modules. When updating an older Source project, update the runtime sources and CMake files together before conversion. Packaging the resulting Standalone project reuses its single prebuilt runtime and excludes the editor modules and preview files. The player can start without those modules. Its frame hooks remain inactive.

Rebuilding PreviewHost during mobile or Web packaging can replace shared libraries in `bin/Release`. Rebuild with `native-build <project> Release --standalone` before reusing stale output with `build_standalone --use-current-build`. Normal conversion already rebuilds the runtime. An existing Standalone project keeps its own copy.

```sh
./.tools/Toolchain/ludork-toolchain pack standalone-pack --check /path/to/SourceProject
./.tools/Toolchain/ludork-toolchain pack standalone-pack /path/to/SourceProject /path/to/StandaloneProject
```

On Windows use `.tools\Toolchain\ludork-toolchain.exe pack standalone-pack <source-project> [standalone-directory]`. The optional destination is the exact project directory; its default is `<source-project>/dist/<source-directory-name>-standalone`. `--check` validates source configuration, existing UI exports, output paths and applicable signing materials without building or publishing. Use `--tools-directory <tools>` to override the inferred tools directory.

The output retains editable Assets, Data and Scripts, existing exported Lua modules, Lua declarations, the locale workbook, UI design data, editable material graphs with exported programs and `Data/DefaultMaterial.json`, licences and applicable third-party source material. It retains `.emmyrc.json` and `.luafmt.toml` when present and filters optional VS Code settings to Lua settings, EmmyLua attach configurations and the EmmyLua extension. `Main.proj` sets `Cpp`, `IncludeServer`, `RunLocalServer` and `packaging.dev` to `false` and drops the compiler path. The project server, native source/build trees, animation caches, published runtime settings, local saves/logs and Git are excluded. Only preview publication metadata is copied into `EditorCache`; no `ProjectExport.json` is copied or fabricated. Existing exported files can run directly, while editor Play may require a new Export.

Editor **Pack Project → Standalone project** saves and fully exports first, then calls this tool without before-Pack hooks. Conversion does not accept version/channel, encryption, Lua compilation or `.ldpak` options, and does not rewrite the source project's packaging preferences. CLI callers must export beforehand; missing or outdated UI outputs fail validation. `build_standalone` remains the lower-level runtime assembler used by templates and game packaging.

macOS always signs the native code. It accepts `--signing-identity`, `--certificate`, `--entitlements` and `--ignore-environment` with the same environment/profile precedence and certificate-password stdin protocol as game packaging. Without an identity it uses ad-hoc signatures. It does not create an `.app`, seal the project directory or allow notarisation options. Entitlements apply only to root `Main`; signatures and the refreshed preview build ID are verified before publication. `ludork-toolchain pack macos-sign --standalone <project-directory>` provides the same signing operation for an existing project.

Server integration is disabled by default. Explicit `LUDORK_SERVER_ENABLED=1`, `LUDORK_SERVER_URL` and `LUDORK_SERVER_KEY` compile the Release connection into the runtime; generated server configuration is cleaned up after the build. Changing that connection later requires another Source conversion. No signing or server secrets are written into project configuration.

Assembly and validation use a staging directory. Failed builds, signing or validation leave the previous successful output intact. Output paths cannot replace the source project or its ancestors, and outputs inside the source must be beneath `dist`. Output ancestors must not be symbolic links or junctions. Close running copies before replacing an existing output.

## Xcode projects

Run **Construct** and **Export** on a current C++ Source project. On Windows or macOS use the corresponding command from the installed Toolchain.

```sh
ludork-toolchain pack xcode-project --platform macos <project> [dist]
ludork-toolchain pack xcode-project --platform ios --enable-virtual-joystick <project> [dist]
```

The output is `<dist>/<package-name>-<platform>-xcode/Main.xcodeproj`. The default destination is the project's `dist`. Move the entire containing directory to the Mac. **Re-exporting replaces that directory**, including local Xcode edits. Save any changes elsewhere first.

Both export and `--check` require a valid local PreviewHost and its matching UI registry. Changing the Windows compiler alone does not invalidate them for Xcode export. If the preview is missing or invalid, run **Construct** and **Export** again. The `--check` option checks prerequisites and the output path without creating the project or checking signing credentials.

Both commands accept the [game packaging options](#game-packaging-options) for versions, Lua bytecode, encryption and archives. The iOS command also accepts `--enable-virtual-joystick` and `--enable-performance-monitor`. Export prepares the Lua bindings, built-in shaders, runtime constants and game resources. Re-export after changing their inputs. Ordinary C++ implementation changes can be built directly in Xcode.

Use Xcode and CMake 3.28 or newer on an Apple Silicon Mac. Install CMake in `/Applications/CMake.app` or make `cmake` available on the build path. The first build may download third-party source dependencies. The Mac builds FFmpeg from source when enabled. Select the shared **Main** scheme, choose a signing team for iOS and run on the Mac or a physical iOS device. Run uses Debug and Archive uses Release. No Ludork installation is required on the target Mac.

The exported project leaves Ludork Server disabled by default. To enable it for one configuration, create `~/Library/Application Support/Ludork/Xcode/<bundle-identifier>/Debug.json` or `Release.json` on the Mac with string fields `url` and `key`. Use the [packaged client settings](#ludork-server) for a reachable server. Rebuild after changing or removing the file. Each enabled build embeds the project key in its executable.

For direct C++ Source packaging, `tools/pack_project.sh` on macOS and `ludork-toolchain pack ios-pack` reuse a valid preview or build PreviewHost when its files are missing. This step requires the existing project Export and native enum modules. It does not run during `--check`. Both commands generate the same project in a temporary directory and run `xcodebuild` in Release. They use the existing packaging server settings independently of the Mac's local Xcode configuration. Standalone macOS packaging uses the prebuilt runtime.

## macOS signing and notarisation

On macOS, `pack_project.sh` and `ludork-toolchain editor package` use the same signing service as `ludork-toolchain pack macos-sign`. With no identity they apply ad-hoc signatures. With a real identity they sign nested code before sealing the bundle, with hardened runtime and secure timestamps. Entitlements apply to the main executable. `Contents/MacOS` non-Mach-O signatures use extended attributes that must survive distribution. Editor packaging verifies the complete app before/after DMG creation and on the mounted final image.

| Command line | Environment variable |
|---|---|
| `--signing-identity NAME` | `LUDORK_MACOS_SIGNING_IDENTITY` |
| `--certificate PATH.p12` | `LUDORK_MACOS_SIGNING_CERTIFICATE` |
| `--entitlements PATH.plist` | `LUDORK_MACOS_SIGNING_ENTITLEMENTS` |
| `--notary-apple-id EMAIL` | `LUDORK_MACOS_NOTARY_APPLE_ID` |
| `--notary-team-id TEAMID` | `LUDORK_MACOS_NOTARY_TEAM_ID` |
| `--notary-key PATH.p8` | `LUDORK_MACOS_NOTARY_KEY` |
| `--notary-key-id ID` | `LUDORK_MACOS_NOTARY_KEY_ID` |
| `--notary-key-issuer UUID` | `LUDORK_MACOS_NOTARY_KEY_ISSUER` |

Environment values override CLI options; `--ignore-environment` disables that lookup. `--notarize` is opt-in with no environment equivalent. A `.p12` is imported into a temporary keychain using the first stdin password. `--signing-identity` selects among identities and accepts a SHA-1 fingerprint. Apple's `security import` requires that password in its process arguments; other password handling stays on stdin.

Notarisation requires a real identity and either Apple ID/team plus the app-specific password as the second stdin password, or an App Store Connect key/ID/issuer. It submits the DMG or a temporary app ZIP with `notarytool`, waits and staples the ticket. `--check` validates materials and performs a notarisation round trip without building. Failed submissions report the notary log when available while retaining the original failure status and submission ID.

Signing, notarisation and ticket operations retry temporary network/service failures with bounded command timeouts. The same submission ID is retained when waiting for notarisation. See [macOS packaging](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=02%2F11#windows-and-macos) for retry counts, time limits and failure handling. DMG construction and detach requirements are described under [Templates and editor packages](#templates-and-editor-packages).

Packaging uses these additional signer options:

| Option | Packaging use |
|---|---|
| `--runtime-bundle <directory>` | Validate the original manifest, sign nested binaries, refresh hashes/sizes, then seal the app. Repeatable for resource bundles; not passed for a DMG. |
| `--preview-template <directory>` | Validate a bundled Standalone preview, sign its binaries, refresh its build ID and revalidate before sealing the editor. |
| `--templates <template-root>` | Sign independent templates and refresh Standalone previews before archiving. These archives are not separately notarised. |
| `--standalone <project-directory>` | Sign one editable Standalone project's native code and refresh/verify its preview, without an app bundle or notarisation. |

[Query macOS Notarization](../.github/workflows/macos-notary-status.yml) reuses `MACOS_NOTARY_*` secrets without a certificate. Leave `submission_id` empty to list submissions, or supply a UUID for status and completed logs. It does not submit, cancel or wait; workflow success confirms the query, not package acceptance.

## iOS signing

Without `--sign`, `ludork-toolchain pack ios-pack` builds an unsigned `<package-name>-unsigned.ipa` with `CODE_SIGNING_ALLOWED=NO` and skips team lookup and `codesign --verify`. Signing options and `--export-to-iphone` require `--sign`. With `--sign` and no certificate, `ludork-toolchain pack ios-pack` uses the signed-in Xcode account and automatic signing. Supplying `--sign` with a certificate and provisioning profile selects manual signing, imports a temporary keychain and installs the profile for the build, removing it afterwards only if newly installed. The certificate password comes from stdin. Team/application mismatches are rejected.

| Command line | Environment variable |
|---|---|
| `--team-id TEAMID` | `LUDORK_IOS_DEVELOPMENT_TEAM` |
| `--certificate PATH.p12` | `LUDORK_IOS_SIGNING_CERTIFICATE` |
| `--provisioning-profile PATH.mobileprovision` | `LUDORK_IOS_PROVISIONING_PROFILE` |
| `--signing-identity NAME` | `LUDORK_IOS_SIGNING_IDENTITY` |

Environment values override CLI options; use `--ignore-environment` for CLI-only settings. Manual signing requires the team, certificate and profile together. `--check` validates without building. See [iOS packaging](https://jasonleon01.github.io/Ludork/docs/trunk/?lang=en_GB&doc=02%2F11#ios) for SDK/device requirements.
