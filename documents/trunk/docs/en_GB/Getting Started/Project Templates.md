# Project Templates

Choose the project type for your platform, then select the starting game content. All game templates support Standalone and C++ Source projects with or without FFmpeg.

## Template reference

Under **Project type**, select **Standalone** or **C++ Source**. The horizontal **Game template** list selects the initial content independently. **Empty** is selected by default. It includes a title screen with New Game, Load and Settings, save and load windows, and an empty fullscreen map with a stationary Player Blueprint. [**Magic Tower**](<../Game Templates/Magic Tower/Overview.md>) adds the playable tower, movement, battles, inventory, shops and map HUD. [**Bullet Hell**](<../Game Templates/Bullet Hell.md>) adds a playable two-stage vertical shooter with free movement, timed weapon upgrades and boss encounters.

Both project types offer [Install AI development guide and MCP configuration](<../Editor User Guide/Connecting AI tools with MCP.md#connect-a-project>). Leave it off to omit the project guide, task prompts and local client settings.

Enter a project name for the new directory and a separate, required **APP_NAME** for the game. `APP_NAME` identifies the game's [user data directory](<../Editor User Guide/Project Settings and Asset Layout.md#game-configuration>) and [packaged application](<../Editor User Guide/Run Debug and Package.md#packaging>); choose a name dedicated to this game. An empty or invalid value keeps **Create** disabled, and renaming the project directory does not change `APP_NAME`.

On every platform, **New Project** rejects Windows reserved device names for both the project directory and `APP_NAME`. The editor takes the part before the first dot, trims trailing whitespace and ignores ASCII letter case. Reserved names are `CON`, `PRN`, `AUX`, `NUL`, `COM1`–`COM9` and `LPT1`–`LPT9`: for example, `con.txt` and `NUL .json` are rejected, whereas `COM0` and `LPT0` are allowed.

Project creation substitutes `APP_NAME` into the template's `Scripts/Entry.lua.in` and writes an ordinary, editable `Scripts/Entry.lua` without the `.in` template. Later changes to the application name belong in the static `local APP_NAME` declaration in `Scripts/Entry.lua`.

When developing the templates in the engine repository, edit `Game/Scripts/Entry.lua.in`. The local `Game/Scripts/Entry.lua` uses `LudorkSample` and is ignored by Git. Running `python tools/create_game_templates_local.py` gives the projects in `.GameTemplatesLocal/` their own entries with `LudorkSample_EMPTY`, `LudorkSample_MOTA` and `LudorkSample_STG`, so each sample has its own settings and save directory.

Creating or refreshing these C++ Source samples enables [FFmpeg video playback](#ffmpeg-option) automatically; after refreshing an older sample to add video support, run **Construct** and **Export** in the editor.

Each sample also includes its own `Server/` sources and local data, with `Server/lua/Common` linked to its `Scripts/Common`. [Run Local Server](<../Simple Server/Deployment and Editor Settings.md#configure-the-development-client>) is enabled by default, and refreshing preserves your choice if you turn it off in the editor.

| Template | Native source | Native compiler required | Use when |
|---|---|---|---|
| Standalone | No | No | Authoring Lua, Blueprint, data and assets with the prebuilt runtime. |
| C++ Source | Yes | Yes | Changing native services or bindings, or building for [Linux on Windows](<../Editor User Guide/Run Debug and Package.md#linux>), iOS, HarmonyOS, Android or WebGL. |

Each card and FFmpeg combination has its own template. To turn an existing **C++ Source** project into an editable **Standalone** project, use [Pack Project → Standalone project](<../Editor User Guide/Run Debug and Package.md#convert-source-to-a-standalone-project>); this creates a separate project that preserves the original export outputs rather than starting from a fresh template.

Before the first Play, run **Construct** and then **Export** for **C++ Source**; **Standalone** needs only **Export**. See [Run, Debug and Package](<../Editor User Guide/Run Debug and Package.md>) for subsequent builds and exports. Both templates include a project-root `.luafmt.toml` so EmmyLua preserves multiline enum tables and their trailing commas. **C++ Source** templates include a project-root `.clang-format` for native source formatting. On Windows, both Source variants include the Linux player's CMake install rules, and the FFmpeg variant also includes the Linux FFmpeg build script; older projects lacking these files need updated C++ sources before packaging for Linux.

- **Windows:** Selecting **C++ Source** displays **Compiler** and **Get MinGW**. Choose an available compiler before creating the project; without one, **Create** is disabled. Detection prefers MSVC, then Ludork's downloaded MinGW, then any compiler on `PATH` including LLVM Clang, and downloading a compiler refreshes this list without restarting the editor. **Standalone** requires no compiler. See [Windows project compiler](<../Editor User Guide/Run Debug and Package.md#windows-project-compiler>) for detection, downloads and later changes.
- **macOS:** **C++ Source** requires a full Xcode installation; Command Line Tools alone do not qualify. **New Project** checks once when the window opens; if Xcode is missing, selecting **C++ Source** shows **Get Xcode** (opening Xcode in the Mac App Store) and disables **Create**. After installing Xcode, close and reopen **New Project** to check again. **Standalone** does not require Xcode.

## Obtaining templates

The editor looks for a base under `Templates/` and gameplay content under `GameTemplates/`, then checks the versioned cache and matching GitHub Release for missing components. **Empty** needs only the base. **Magic Tower** uses `GameTemplates/MOTA/` or `GT_MOTA.tar.gz`, and **Bullet Hell** uses `GameTemplates/STG/` or `GT_STG.tar.gz`. Each gameplay archive works on both platforms. Matching files such as `Data/Maps/Map_01.json` are replaced in full; when the official localisation plug-in is installed, it merges matching locale workbooks by key instead.

With **Include Server** selected, the base must include the generated protocol file `Server/backend/net-protocol.generated.ts` and `Scripts/Common/.gitkeep`; otherwise, the editor skips an invalid local base or re-downloads an invalid cached archive. If `ludork-toolchain pack` cannot run, project creation stops and leaves the cached archive intact.

Both C++ Source archives work on Windows and macOS and include the editable `Server/` directory. Standalone archives contain platform-specific executables and omit `Server/`.

The full Windows development package (`.tar.gz`) includes both C++ Source templates as directories under `Templates/`. Use an extractor that preserves directory symlinks.

| Template | Windows x64 | macOS ARM64 |
|---|---|---|
| C++ Source | `game-source.tar.gz` | `game-source.tar.gz` |
| C++ Source with FFmpeg | `game-source-ffmpeg.tar.gz` | `game-source-ffmpeg.tar.gz` |
| Standalone | `game-standalone-windows-x64.tar.gz` | `game-standalone-macos-arm64.tar.gz` |
| Standalone with FFmpeg | `game-standalone-ffmpeg-windows-x64.tar.gz` | `game-standalone-ffmpeg-macos-arm64.tar.gz` |

Templates match the editor's complete version, including its patch number. If the matching release or template has not been published, **New Project** reports that it is unavailable.

Downloaded templates are cached under `~/Ludork/Templates/v<base-version>/` for validation and offline reuse on Windows and macOS, independently of the installation directory (see [User data directory](<../Editor User Guide/Start Page Workspace and Shortcuts.md#user-data-directory>) for the native path). Bundled development templates are read-only inputs.

**New Project** displays download or copy progress and extraction progress. Selecting **Cancel** or closing the window during creation cancels the operation and deletes the unfinished project and download files; completed, valid cache entries stay cached for later use.

**New Project** always creates the project version matching the editor's `major.minor` version (such as `v1.0` for any `1.0.x` editor) and provides no older-version creation option. Opening supported older projects is handled by the [project-version check](<../Editor User Guide/Project Settings and Asset Layout.md#mainproj>).

## FFmpeg option

**Enable video playback (FFmpeg)** adds local MOV and MP4 playback for H.264 video and AAC audio, increasing build size. Other codecs, network playback and hardware acceleration are not included.

Windows, Linux and macOS use shared FFmpeg libraries, whereas iOS, HarmonyOS, Android and WebGL use static libraries. Distribution requirements, including LGPL relinking materials for static builds, are detailed in `Licenses/FFmpeg/README.md`. On macOS, selecting FFmpeg displays a compatibility notice.

## Template targets

- **Include Server** is available only for **C++ Source** and is off by default. Install Node.js 24 or newer and npm to enable the checkbox. The project directory name must be valid and fit within 64 UTF-8 bytes, with no slashes, backslashes or control characters. If you select this option, the editor keeps `Server/` and its link to the [shared Lua modules](<../Simple Server/Deployment and Editor Settings.md#shared-lua-modules>), applies the selected game template’s server modules and enables [Run Local Server](<../Simple Server/Deployment and Editor Settings.md#configure-the-development-client>). Otherwise, the editor skips the link and server modules, then removes `Server/` from the new project after copying or extracting the base.
- **Packaging options:** Script compilation, shader encryption, data encryption, save encryption and **Archive Assets, Data and Scripts (.ldpak)** are packaging options rather than template types. See [Run, Debug and Package](<../Editor User Guide/Run Debug and Package.md>) for complete option behaviour.
- **Excluded generated outputs:** Templates omit the Lua modules and declarations exported from General Data, animations and particles, as well as UI and locale exports (`Scripts/Internal/UI/`, `Scripts/stub/Internal/UI/`, `Scripts/stub/Internal/UIWindows/`, generated locale Lua files and `EditorCache/ProjectExport.json`, all in `.gitignore`) and release `Data/RuntimeSettings.json`/`.ldc`. **C++ Source** also omits `build-web` and `dist`. Run **Export** to generate the project's Lua files.
- **Included authored sources:** Templates include UI JSON, authored material graphs under `Data/Materials`, handwritten Controllers and declarations, `Scripts/Source/Locale/Core.lua`, General Data JSON, the Game Variable Manager's Lua pair and native binding declarations. They keep editable graphs alongside their exported `compiledContent` and include `Data/DefaultMaterial.json`.
- **Language-tool declarations:** Templates include `Scripts/stub/**/*.d.lua` for Lua language tools; these declarations are stripped from [game packages](<../Editor User Guide/Run Debug and Package.md#loose-and-packed-output>).

Runtime licence texts live in `Licenses` (FFmpeg variants also include `Licenses/FFmpeg`), and asset notices sit beside their assets. Packaging copies available licence texts, but verifying completeness is the distributor's responsibility.
