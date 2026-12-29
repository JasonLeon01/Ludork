# Build and Module Layout

Use a C++ Source project when Lua and Blueprint APIs are insufficient, when adding a native UI adapter, or when building for Linux, iOS, HarmonyOS, Android or Web. The native runtime uses C++20, CMake and declaration-driven bindings.

## Requirements and build model

Building a C++ Source project requires:

- CMake, a C++20 toolchain and the platform dependencies for your target.
- A supported target platform:

| Target | Minimum OS / API | Architecture / graphics |
|---|---|---|
| Windows | Windows 10 | x64 |
| Linux | glibc and system ABI compatible with the build distribution | x86_64 |
| macOS | macOS 13.3 | Apple Silicon |
| iOS | iOS 16.3 | arm64 |
| HarmonyOS | HarmonyOS 6.0.2 / API 22 | arm64-v8a |
| Android | Android 7.0 / API 24 | arm64-v8a |
| Web | [Browser with JSPI support](<../Editor User Guide/Run Debug and Package.md#webgl>) | WebGL 2 |

Public headers contain ordinary C++ declarations plus `BIND_*` markers that expand to nothing at compile time. Core bindgen reads the module and shared Runtime declaration roots, then generates one stable LuaGlue source per class, one module aggregate and stub source, a LuaLS stub and editor metadata.

### Reproducible Windows Release builds

Windows Release builds use reproducible compilation and linking across Ludork, SFML, Lua and the separate FFmpeg build:

- **Compilers and linkers:** MSVC uses deterministic compilation; LLVM Clang uses `/Brepro` and maps source and build paths. Both link with `/Brepro` and incremental linking disabled. MinGW suppresses PE timestamps.
- **Hash stability:** With identical sources, dependencies, compiler, SDK, build settings and paths, clean rebuilds preserve EXE and DLL hashes when updating a Standalone project's `Binaries`.
- **Scope:** Changing those inputs can change the output. Reproducibility does not promise identical binaries across different compilers or project paths, or byte-identical installers. Distribution packages omit PDB files.

### Optional server integration

Enable the optional [`Global.Net` snapshot/RPC APIs and health probe](<../Simple Server/Native Client API.md>) through the [server build settings](<../Simple Server/Deployment and Editor Settings.md>). Toggling **Run Local Server** requires a Debug rebuild. Disabled builds keep the APIs, but server interactions print a diagnostic and return; see [Disabled server integration](<../Simple Server/Native Client API.md#disabled-server-integration>).

## Module architecture

| Module | Responsibility | Native dependency direction |
|---|---|---|
| `LudorkRuntime` | Values, VM/binding services, Blueprint execution, typed/component data, JSON and Asset/Data/Script stores, GPU particle simulation and drawing | Standard, SFML and private zlib, plus LuaSF in full mode; never Core modules |
| `Engine` | Engine types, services, state and gameplay foundations | LudorkRuntime and SFML |
| `GlobalCore` | Global game classes and services | Engine, Standard, SFML and LudorkVideo; IXWebSocket for enabled server transport; optional platform libraries |
| `GlobalFunctions` | `Components`, `UI`, `NodeGraph` and `Manager` free-function groups | GlobalCore and SFML |
| `LudorkVideo` | Shared video decoding, seeking and audio extraction (`Engine/Source/Media/include`) | LudorkRuntime, SFML and FFmpeg when enabled |
| `LudorkEditorBridge` | Console commands, Lua hot reload, input, stopping Play and local performance monitoring | LudorkStandard, GlobalCore, LuaGlue, Lua and SFML Network |
| `LudorkLiveDebug` | [Blueprint debugging](<../Editor User Guide/Run Debug and Package.md#blueprint-debugger>) and live map and Actor inspection and editing | LudorkStandard, LudorkRuntime, LuaGlue and Lua |

Desktop Debug builds compile `LudorkEditorBridge` (`Engine/EditorBridge/`) and `LudorkLiveDebug` (`Engine/LiveDebug/`) alongside `Main`; editable Standalone projects keep both modules in `Binaries/`.

When the editor starts [Play](<../Editor User Guide/Run Debug and Package.md#construct-export-and-play>), `Main` loads `LudorkEditorBridge` first, loads `LudorkLiveDebug` as well when Live Debug is enabled, and then runs `Scripts/Entry.lua`. For each module, the host searches beside the executable first and then in `Binaries/`, looking for `<module>.dll` on Windows or `<module>.so` on macOS and Linux.

The host and both modules must agree on ABI version 2 (`ludork_open_editor_module_v2`); update them together with `Scripts/Global/Blueprint.lua` and `Scripts/GlobalFunctions/Context.lua`. Live Debug resolves the active map scene through `Context.GetActiveMapScene()`, which returns `nil` outside a map scene. Both modules share the game's Lua VM and expose no public Lua roots.

`LudorkVideo` (`Ludork::Video`) is a static library for video playback; linking it exposes only its public headers in `Engine/Source/Media/include` (keeping `src` private), and it exposes no Lua root. `LudorkRuntime` is shared on desktop and static on mobile, and exposes no Lua root; its bindings live under `Engine`. Gameplay modules follow a fixed load order, never link back to `GlobalFunctions` and carry complete cross-module declarations.

### Resource stores and `.ldpak` archives

`AssetStore`, `DataStore` and `ScriptStore` define the read-only Asset, Data and Lua-module boundaries for both loose directories and `.ldpak` archives, with a user-directory overlay. Core supplies the user root after `setAppName`; Runtime owns lookup and never calls back into Core to choose that directory. `AssetStore::stat(path)` returns `std::nullopt` for a missing entry, and for a resolved file or directory sets `fromUserData` to `true` when supplied from the user-data root and `false` when supplied from loose or archived runtime assets. See [Runtime resource lookup](<../Editor User Guide/Project Settings and Asset Layout.md#runtime-resource-lookup>) for priority and format rules.

`AssetStore::prepareStream(path)` resolves user overrides immediately. For a packed asset, it defers opening the archive file until the first read, so a font cache hit only needs the stream’s `archiveIdentity()`. Loose files still open immediately. Use `AssetStore::open(path)` when file-opening errors must be detected before the first read.

Standard receives `DataStore` file access only, so script archives never appear through filesystem APIs. Private zlib handles archive decompression and CRC32 checks.

`.ldpak` v1 uses a little-endian layout:

- **Header:** The `LDPK` header stores the format version, group, entry count, index range and CRC32.
- **Index:** Sorted in UTF-8 byte order; records paths, directory flags, 64-bit data offsets, original and stored sizes, file CRC32 and block counts. Each path is followed by its block descriptors: stored size, compression flag and original-data CRC32.
- **Blocks:** File data starts on an 8-byte boundary and stores blocks consecutively. Each block has an original size of 1 MiB, except for a shorter final block derived from the file size; empty files have no blocks. The packager tries an independent level-6 zlib stream for each block and stores compressed bytes only when they save at least 5%. The v1 reader accepts any valid compressed block smaller than the original.
- **Decoding:** Archive and stream readers share block decoding. Whole-file reads and sequential full-block uncompressed reads go directly into the destination buffer. Streams seek by uncompressed byte offset and cache the current decoded block for partial reads. If a stream jumps back to the block it just evicted, it may retain one extra block; consecutive reads within the same block preserve that eviction history and extra block, while advancing sequentially to another block or reading directly into the destination clears the history and releases the extra block. The runtime allows up to four extra blocks in total; once all four are in use, other streams cache only their current block.
- **Validation:** Block CRC32 checks run on load, and complete-file reads also validate file CRC32. Invalid block ranges or lengths, truncated or trailing compressed data and checksum failures are rejected: stream reads return their failure result, and whole-file APIs throw an error.

### Blueprint runtime and host boundaries

- **Blueprint execution:** Export generates the Lua classes and functions; Runtime resolves classes, attaches Script Mixins and schedules asynchronous callbacks; and Engine integrates the EventBus and frame loop. `RuntimeProviders.installBlueprint(classDataByPath)` registers the callback returning the definition for a class path (or `nil` when absent), which `ClassDict` queries through the VM resolver. Cache and definition identity follow [Execution Flow, Events and Variables](<../Lua and Blueprint Scripting/Blueprint Scripting/Execution Flow Events and Variables.md#class-definitions-and-session-lifetime>).
- **Batched Actor event checks:** `BlueprintRuntimeFacade::hasEvents(objects, eventNames)` returns an object-by-event boolean matrix so Actor update batches reuse class event checks within one synchronisation while checking instance-owned methods separately. The class cache lasts only for the call so subsequent synchronisations observe changes. Actors with ticks disabled defer event checks until ticks are enabled; their event mask resolves after the native update and before event dispatch, and persists until the next synchronisation. Native updates run for every Actor.
- **Provider facade:** Engine owns the `RuntimeProviders` binding facade. Typed `Curve` and `PlainTextConfig` callbacks live in Core, while Blueprint and config installation delegates to Runtime. Fixed-signature providers validate one result at the call boundary. Runtime does not include Core data types. Missing or duplicate installations, wrong results and stopped sessions are errors.
- **Bootstrap modules:** Bootstrap-only native modules are host-owned. The application registers `cjson` and `cjson.safe`, Standard owns `Class` registration, and Engine uses its initialised native tables and APIs instead of reverse module links. Dynamic module resolution is driven by assets and metadata.

### Application hosts and build options

- **Host layout:** The game application host lives in `Application/` (`include/` and `src/`). Android and HarmonyOS application shells live under `Engine/PlatformHosts/Android` and `Engine/PlatformHosts/Harmony`. Build support lives in `Engine/cmake/`, including the FFmpeg builds under `Engine/cmake/FFmpeg/`.
- **Window style:** `runtimeWindowStyle()` in `GlobalRuntime.cpp` defines the game window style in one place. Its fixed-window policy flows to SFML window creation and recreation, native work-area measurements and the HarmonyOS ArkTS host. Platform adapters translate the supplied style into window controls and frame dimensions without choosing a separate resize policy. Display Scale and fullscreen are runtime settings.
- **Save encryption option:** `LUDORK_SAVE_AS_LDC` is a CMake option defaulting to `OFF`, exposed by Standard as `SAVE_AS_LDC` before Entry runs. Native C++ Source packaging sets this default via **Encrypt save contents**, whereas WebGL packaging always configures it as `OFF`. For platform save formats and Entry overrides, see [Runtime Data, Configuration and Saves](<../Lua and Blueprint Scripting/Default Gameplay/Runtime Data Configuration and Saves.md#save-format-encryption-and-ui-contract>).
- **Virtual joystick option:** `LUDORK_ENABLE_VIRTUAL_JOYSTICK` is a CMake option defaulting to `OFF`, configured by the [packaging option](<../Editor User Guide/Run Debug and Package.md#packaging>). Before Entry runs, Standard exposes a Lua boolean of the same name that is `true` only when the compile-time flag is enabled and either `LUDORK_MOBILE` is `true` or `PLATFORM == "web"`; native desktop players (including HarmonyOS 2-in-1 devices) always report `false`. When this flag is `true`, loading `Engine` exposes [`VIRTUAL_JOYSTICK_OBJ`](<../Lua and Blueprint Scripting/Global and Core Modules/Core Modules/Engine/Input and Services.md#virtualjoystick>) in Lua.
- **Standalone option:** `LUDORK_BUILD_STANDALONE` is a CMake option defaulting to `OFF`. [Standalone conversion](<../Editor User Guide/Run Debug and Package.md#convert-source-to-a-standalone-project>) sets it to `ON` to include the desktop editor modules in a Release build; regular desktop Release builds omit both the module loader and the performance sampling hooks. Mobile, Web and exported Xcode projects omit the desktop modules in every configuration.
- **Mobile performance monitoring:** `LUDORK_ENABLE_PERFORMANCE_MONITOR` is a CMake option defaulting to `OFF` for Android, HarmonyOS and iOS. When enabled, the [packager](<../Editor User Guide/Run Debug and Package.md#packaging>) supplies `LUDORK_MONITOR_PROJECT_ID` and the full package version `LUDORK_MONITOR_VERSION`. Android and HarmonyOS also receive `LUDORK_MONITOR_APP_ID`, whereas iOS reads the built app's bundle identifier at runtime.
- **Lua toggle:** `LUDORK_WITH_LUA` defaults to `ON` and is required for game builds.
- **UI generation boundary:** Game builds generate native bindings and validate UI assets through the project registry, but do not generate UI Lua Views or declarations. Run editor **Export** or `ludork-toolchain assets ui-assets generate <project-root>` (which requires no desktop preview) to generate UI Views. See [Declarative UI Authoring Workflow](<../Lua and Blueprint Scripting/Declarative UI/Authoring Workflow.md>) for file ownership.
- **PreviewHost:** Preview targets, artefacts and cross-build registries are covered in [PreviewHost: Build, Publish and Troubleshooting](<../PreviewHost/Build Publish and Troubleshooting.md>) and [Architecture and Data Flow](<../PreviewHost/Architecture and Data Flow.md>).

## Shared format and rendering constants

`Toolchain/runtime_formats.py` owns `.ldpak` and encrypted-payload layouts, binary data tags, codec limits and network protocol constants (version, operation codes, value tags and limits); `Toolchain/resource_constants.py` owns resource groups, paths and suffixes. CMake runs `ludork-toolchain codegen runtime-constants cpp <project-root> <output-directory>` to generate neutral C++ headers—including `NetProtocolConstants.hpp`—under `Intermediate/<build-name>-<hash>/RuntimeConstants/LudorkGenerated`. After changing network protocol definitions, run `ludork-toolchain codegen runtime-constants ts Game` in the engine checkout and keep `Game/Server/backend/net-protocol.generated.ts` with the server sources; building the server alone requires no Python generator.

Native consumers link `Ludork::RuntimeConstants` rather than including a parent host's private headers. Engine exposes the script, data and animation suffixes through [`ResourceFileConstants`](<../Lua and Blueprint Scripting/Global and Core Modules/Core Modules/Engine/Events and Module Root.md#resourcefileconstants>).

In a C++ Source project, edit built-in GLSL in `Engine/Shaders/` and rebuild the native target. Each module has a generated header under `LudorkGenerated/Shaders/`. Vertex and fragment stages use `.vert` and `.frag`. Shared snippets use the same suffixes and are inserted into complete programs before compilation. Only complete programs are prewarmed. Export generates material expressions and uniforms, while C++ supplies particle layouts. Standalone projects and player packages carry the compiled engine without separate built-in shader files.

`Engine/Shaders/Lighting/UnoccludedLightPass.frag` holds the sole `LUDORK_MAX_SHADER_LIGHTS` definition: one decimal integer in `1–256`, currently `64`. Generation rejects missing, repeated or invalid definitions. Changing this limit requires rebuilding the native project so the shader, native renderer and read-only `GlobalCore.Light.MAX_SHADER_LIGHTS` agree; an ordinary shader reload does not update the compiled limit.

Constant generation runs for game, desktop Preview and `LUDORK_WITH_LUA=OFF` builds. C++ Source templates keep the shader source and build wiring so normal builds regenerate the headers. Generated headers are build outputs and must not be edited or shipped as template sources.

### Binary archive readers and writers

For binary fields, link `Ludork::Standard` and include `<Archive/MemoryReader.hpp>` or `<Archive/MemoryWriter.hpp>`. Both classes live in `ludork::standard` and default to little-endian byte order.

- **Scalar and positional I/O:** For big-endian fields such as extended WebSocket lengths, use `reader.read<std::uint16_t, std::endian::big>()` and `writer.write<std::uint16_t, std::endian::big>(length)`. `reader.read<std::uint32_t>()` advances four bytes, whereas `reader.readAt<std::uint32_t>(offset)` leaves the cursor unchanged. `tell()` returns the current byte offset and `remaining()` returns the bytes available before the limit.
- **Fixed records:** Pass a reader or writer to `Archive::serialize(stream, magic, version, size)` to transfer fixed-width integers, `float`, `double` and `std::array` elements in argument order with no padding or length prefixes (use `Archive::serialize<std::endian::big>` for big-endian records). Inside templates, `Stream::loading` is `true` for a reader and `false` for a writer.
- **Reader lifetime and errors:** `MemoryReader` copies its optional source label; keep the input buffer alive while reading or using returned views. Out-of-bounds reads throw `std::runtime_error` with the byte offset unless a protocol passes a `void (*)()` handler as the third constructor argument to throw its own exception (if that handler returns, the default error is thrown).
- **Writer targets and limits:** `MemoryWriter(buffer)` overwrites a fixed byte span from offset zero, including when given a byte vector. `MemoryWriter(output, limit)` appends to a `std::string` or `std::vector<std::uint8_t>`, counting existing bytes toward the limit. Keep the destination alive and let only the writer modify it; exceeding the limit throws `std::invalid_argument` (copying any optional error message passed as the third argument).
- **Strings and raw bytes:** `writeString` and `readString()` use a little-endian 32-bit byte length followed by raw bytes, preserving embedded zeros. When a format already carries its own length field, `writeBytes(text)` and `readStringView(length)` transfer exact bytes without a prefix, returning a view borrowed from the input buffer.

## LDC binary data

`Runtime/Data.hpp` declares `loadData`, `saveData`, `dataExists` and `decodeData`, and Lua exposes the same four operations on `Engine`. The C++ file APIs accept `std::filesystem::path` or UTF-8 strings. For a logical `.json` path, `loadData` and `dataExists` check the user directory before built-in data, falling back to `.ldc` within each source only when `.json` is absent. Use `ludork::runtime::loadExactData` for a specific file such as a save slot; `Runtime/Json.hpp` reads JSON text at the exact path.

For complete file bytes already in memory, use `decodeData`. A file selected as `.ldc` must carry a valid LDC envelope, whereas other inputs are identified by the `LDDC` signature. Standard handles file access, path resolution, compression and obfuscation without depending on Runtime, and `ludork::standard::readFileBytes` in `<FileAccess.hpp>` returns raw bytes at the specified path with any LDC envelope intact. Once the envelope is stripped, both single-file loading and FileBatch call `ludork::runtime::parseDataPayload(bytes, binary)`—passing `true` for the binary value tree read by `parseBinaryData`, or `false` for JSON text.

Both `LDDC` data and `LDSC` shaders store a 64-bit nonce in the header. Writers hash the UTF-8 logical path (using `/` separators), one zero byte and the uncompressed payload in order, then interpret the first eight SHA-256 digest bytes as a little-endian integer. Readers use the stored nonce directly, so moving a file never breaks decoding. Packaged resources use the original source path relative to `Data/` or `Assets/Shaders/` (for example, `Data/Maps/Town.ldc` hashes `Maps/Town.json`). When writing to a staging file, pass its stable logical identifier as the third argument to `ludork::runtime::writeDataFile`; the destination suffix selects the output format while temporary filenames leave the encoded bytes unchanged.

LDC uses the `LDDC` envelope (version `1`) with zlib compression, stream obfuscation and a checksum. Source length and checksum cover the uncompressed binary payload. A one-byte tag precedes each value:

| Tag | Value and payload |
|---|---|
| `0`, `1`, `2` | Null, false and true, with no following payload |
| `3` | Little-endian signed 64-bit integer |
| `4` | Little-endian finite IEEE 754 binary64 number |
| `5` | Little-endian `uint32` byte length, followed by string bytes |
| `6` | Little-endian `uint32` count, followed by tagged array values |
| `7` | Little-endian `uint32` count, followed by string keys and tagged values; keys use length/bytes encoding without a tag and are written in UTF-8 byte order |

- **Limits and distinction:** Empty arrays and empty maps are distinct. Decoded payloads are limited to 512 MiB and nesting depth to 256.
- **Validation:** Invalid tags, truncation, invalid lengths, duplicate keys, non-finite numbers and trailing bytes fail decoding. Functions, objects, cycles and reference restoration are outside this pure-data format.
- **Legacy payloads:** Old LDC payloads containing JSON text are rejected without fallback or migration; regenerate them from source data. Shader payloads use a separate format.

## MRB rendering

Rendering uses SFML-ME's multiple rendering backends (MRB). LuaSF exposes the API of the SFML headers it was generated from; if you change those headers, [regenerate the matching bindings](#third-party-source-dependencies).

| Target | Game backend | Editor preview backend |
|---|---|---|
| Windows | Direct3D 11 | OpenGL 3.2 Core |
| Linux | OpenGL | No local PreviewHost |
| macOS | Metal | OpenGL 3.2 Core |
| iOS | Metal | No local PreviewHost |
| Android and HarmonyOS (including 2-in-1) | OpenGL ES 3 | No local PreviewHost |
| Web | WebGL 2 | No local PreviewHost |

Windows and macOS builds include OpenGL alongside the native game backend, while Linux uses desktop OpenGL directly. On every platform, the game selects its backend before creating GPU resources and does not fall back to OpenGL if a native backend fails. PreviewHost runs as a separate process with an explicit OpenGL Core context; preview programs are compiled from GLSL in memory and do not populate the game's persistent shader cache.

### `ContextSettings` and LuaSF

SFML MRB replaces `ContextSettings.majorVersion`, `minorVersion`, `attributeFlags` and `Attribute` with `ContextSettings.backend`:

- Set `backend` to `nil` / `std::monostate` to inherit the device configuration, or to `OpenGLSettings`, `OpenGLESSettings`, `VulkanSettings`, `DirectXSettings` or `MetalSettings`.
- OpenGL version, profile and debug flags belong on `OpenGLSettings`; framebuffer depth, stencil, anti-aliasing and sRGB settings live on `ContextSettings`.
- `Engine.ContextSettings` constructors accept `(depth, stencil, antiAliasing, sRgb, backend)` or a dictionary with those fields.
- Regenerate LuaSF from the matching public headers. The generator excludes `sf::rhi` and the RHI header subtree while exposing ordinary SFML public APIs.

### Shader translation and cache preparation

Shader assets and exported materials contain GLSL. The [initialisation scene](<../Lua and Blueprint Scripting/Default Gameplay/Default Template Overview.md#entry-and-modules>) prepares both before running shader-dependent transitions; see [Shader preparation](<../Lua and Blueprint Scripting/Global and Core Modules/Core Modules/Engine/Maps and Materials.md#shader-preparation-in-mrb>) for asset programs, exported material passes and built-in lighting and GPU-particle programs. Missing sources, unsupported stages or compilation failures halt initialisation, and drawing requires a prepared program.

- **Translation pipeline:** The C++ translator emits HLSL for Direct3D 11, MSL for Metal and ESSL for OpenGL ES / WebGL, preserving stage interfaces, uniform names and types, texture bindings and engine coordinate conventions. On native platforms, a shared worker pool checks shader caches and translates each program with all its stages together. WebGL runs cache checks, shader translation and program preparation on the browser main thread, yielding based on elapsed time so the loading screen can refresh, and keeps the last complete loading frame visible while writing caches to browser storage: preparation waits for IndexedDB after publishing changes or deleting obsolete files, whereas a clean cache hit skips the full storage sync unless a prior sync failed and requires retrying. GPU object creation and pipeline prewarming run in program order on the preparation thread.
- **Linux OpenGL:** Compiles and links the original GLSL stages directly in a graphics context shared with the game window, prewarming programs in order on the preparation thread and keeping them in memory for the session without writing translated shader files.
- **Derived cache layout:** Derived files mirror each source's relative path under the user data directory, with target-language and program-identity suffixes where needed. The cache stores translated output for built-in programs without copying their original GLSL to disk. Embedded material GLSL, along with its translations and cache records, follows data encryption, whereas standalone shader translations follow shader encryption. Derived caches are always stored as loose files even when the game uses `.ldpak`.
- **Validation and incremental recovery:** Every `Init` validates source content, stage combinations and cached outputs in C++. Cache hits restore GPU objects, skip repeated translation and compilation, and leave unchanged files untouched. GLSL or translation-setting changes affect only the matching program combinations. Translator and platform-compiler identities are tracked separately: valid HLSL can repair missing or invalid DXBC without retranslating GLSL, changing encryption updates stored forms while reusing valid DXBC, and re-exporting a material keeps validated derived shaders when its exported GLSL is unchanged.
- **Cache contention on Windows:** Each cache rename or rollback deletion retries for up to 10 seconds on a temporary access or sharing conflict, with rollback receiving its own retry window to restore the previous cache. Cancellation interrupts both retries and waiting for another process to release the cache lock, while lock waiting itself has no 10-second limit.

### Backend binary caches and GPU particles

- **Direct3D 11 (Windows):** Initialisation reuses validated DXBC across stages sharing the same HLSL content, stage type, entry point and compiler fingerprint, compiles each remaining distinct input once in parallel and writes raw DXBC at each stage's cache path. Runtime loading reads these bytes without a shader-encryption wrapper. A driver change recreates and validates GPU objects while keeping valid DXBC. DXBC is Direct3D bytecode rather than GPU machine code; the OS and driver own the final Direct3D 11 cache.
- **Metal (macOS and iOS):** Retains MSL and a device-, driver- and translator-specific `MTLBinaryArchive`. Archive hits reuse recorded pipelines without re-recording them; preparation creates shader libraries through Metal's MSL frontend and incrementally rebuilds missing or invalid entries while keeping usable entries intact. An unchanged archive preserves its bytes and modification time. If archive export fails, a single incremental update grows the persisted archive by more than 64 MiB, or an encrypted archive exceeds the 64 MiB limit, rendering continues with the prepared pipelines and the runtime marks any matching stored archive for rebuilding from validated MSL on the next launch (leaving existing bytes on disk until the replacement is ready). A fresh unencrypted archive may exceed 64 MiB.
- **OpenGL ES and WebGL:** Retains ESSL and compiles and links GPU programs at runtime without saving GPU binaries. WebGL prewarms each draw program once per preparation pass, reusing the same program across render targets and blend modes.
- **MRB GPU particles:** Simulation and drawing run on the GPU via SFML RHI, including vertex transformation, instanced drawing and floating-point curve textures. Alive counts are reduced on the GPU and only the final 4-byte count is read asynchronously. Count and timer results are optional when the backend lacks those statistics capabilities; missing simulation capabilities are an error with no CPU fallback.

## GPU particle ownership

GPU particle configuration and execution are split cleanly between Core and Runtime:

- **Core public surface:** Core owns `Emitter`, `EmitterComponent`, `EmitterView`, Scene scheduling and `ParticleSystem`. `EmitterConfiguration` contains `EmitterTrack` values combining Runtime’s `EmitterTrackParameters` with Core’s `EmitterCurves`. `setConfiguration` validates the tracks, bakes the selected curves and restarts playback. `getConfiguration` returns an independent value copy.
- **Resource decoding:** Within the Emitter path, `RuntimeData` is confined to resource JSON input in Core's `EmitterResource.hpp/.cpp`, which maps authored string choices, 0–255 colours, arrays and curve references to fixed configuration fields. `Emitter` stores that configuration value; the backend stores its compiled configuration.
- **Curve layout:** `Runtime/Graphics/GpuEmitterCurveLayout.hpp` defines four RGBA rows of 256 samples per track. The first three rows hold transforms and the two colour endpoints; the fourth holds extra drag in X, distortion strength in Y, ribbon width in Z and arc progress in W. The CPU baker, GPU allocator and generated shader coordinates share this layout. `Runtime/Graphics/GpuEmitterConfiguration.hpp` carries track parameters and baked samples without Core types.
- **GPU budget:** Each particle occupies six `vec4` values (96 bytes per buffer, 192 bytes for both). The update shader uses 26 `vec4` track uniforms, including two per force field. Allow about 40 vertex uniform vectors in total, including the host transform and simulation controls. [GLSL ES 3.00 §7.3](https://registry.khronos.org/OpenGL/specs/es/3.0/GLSL_ES_Specification_3.00.pdf) guarantees at least 256. This limit measures storage; the cost of evaluating noise still scales with the number of particles and simulation steps. A child track reads the source slot’s previous and current states on the GPU to detect births and deaths, reserving a full set of source-capacity slots per child per event that must be counted in the double-buffer memory budget.
- **Screen distortion:** `GpuDistortionPass` shares one on-demand RGBA8 target per viewport, with each pixel dimension halved and rounded up; its four channels accumulate positive and negative X and Y offsets separately. Compositing samples the completed colour texture and offset texture once per view, reusing particle buffers without an extra simulation step or CPU readback.
- **Ribbons and sound tracks:** Ribbons retain a bounded point history on the CPU and share a dynamic vertex buffer across colour and distortion draws without reading back sprite positions. Core collects sound events as simulation time advances, while scene audio services handle playback outside the GPU backend.
- **Unbound GPU backend:** `GpuEmitterBackend` (`Runtime/Graphics/GpuEmitterBackend.hpp`) owns playback state, fixed simulation steps, GPU tracks, drawing, asynchronous statistics and deferred GPU release through a private implementation. It accepts resolved configuration and never interprets `Data/Particles` keys or depends on Core Curve, Actor or UI classes.
- **Statistics and bindings:** `EmitterStatistics` is a Runtime value record with required `capacity`, `ribbonPointCount`, `ribbonCapacity` and `time` fields plus optional renderer, count and timing fields. Core returns it directly; the Lua binding writes a declared-field snapshot table preserving unavailable optional values as `nil`. Public `Emitter` forwards playback calls to the backend. Configuration, track, ribbon, sound track, sound event, curve, distortion, force field, sub-emitter, burst and statistics records each use a separate class-named header whose Lua registrations and declarations are generated under `Engine` (Runtime exposes no Lua root).
- **Implementation and GPU lifetime:** Particle GLSL lives under `Engine/Shaders/Emitter`. The SFML RHI backend in `Runtime/src/Graphics/Emitters` manages programs and buffers. Texture reads reuse Runtime `AssetStore` and `AssetInputStream` across loose and packed layouts. Runtime depends on Standard and SFML; Core includes only Runtime's public graphics headers. The Runtime Graphics CMake subdirectory compiles this backend once in both full and `LUDORK_WITH_LUA=OFF` builds.
- **Deferred GPU release:** Shared GPU resources are keyed by the active SFML RHI device. Shutdown queues retired GPU objects without requiring a context on the caller's thread, and collection runs with the matching resource context active. Scene and preview hosts own windows and render targets and collect retired resources before destroying those contexts. GPU resource lifetime is independent of the Lua VM lifetime.

## Session and module lifetime

- **Session ownership:** Standard owns the Lua session. `runtime::initialize` requires a running Standard session, and repeated calls preserve the attached Runtime state. Once `runtime::shutdown` detaches Runtime, restarting requires a new Standard session and Lua VM.
- **Shutdown order:** Standard shuts down modules in reverse dependency order (`Global`, `Engine`, `Runtime`) before releasing its state. The host owns the Lua VM and must wait for shutdown to finish on the initiating thread before calling `lua_close`. If LuaSF initialisation or binding registration fails before Standard starts, the host must still call `LuaSF_quiesce_state` and `LuaSF_shutdown_state` before `lua_close` to release any partially initialised glue session.
- **Session-independent stores:** `AssetStore`, `DataStore`, `ScriptStore` and the Standard read-only file provider are host configuration. They are independent of the VM session and survive session shutdown.
- **Execution scope and VM lock:** Standard establishes a LuaGlue execution scope at each host Lua entry. Nested glue operations reuse that scope only while the host confirms the current thread owns the VM lock and execution hooks are unchanged. `LuaExecutionPause` suspends ownership; operations during a pause must acquire the lock again. Hosts without an ownership probe use the ordinary enter/leave hooks. Keep the same execution scope active while pushing a Lua registry reference, consuming the value and restoring the stack.
- **Stack checks (`LuaInvocation.hpp`):** Within a VM ownership scope, `ludork::standard::ensureLuaStack(state, count, context)` reserves space for `count` additional values, throwing `std::length_error` above `INT_MAX` and `std::runtime_error` if stack expansion fails.
- **Protected Lua calls:** `invokeLuaFunction(state, callable, arguments, context)` takes a `lua_glue::Object` callable and `std::vector<lua_glue::Object>` arguments, checks capacity, pushes them and performs a protected call. On success it leaves all results above the entry stack top and returns their count; on any exception it restores the entry stack top before propagating. The separate `class_runtime::invoke(state, callable, argumentCount)` consumes arguments already on the Lua stack.

## Host and implementation sources

Each independent class or bound type uses a same-named header under `include` and, where needed, a source file under `src`. Owner-specific data types may be nested; shared data and helper collections may stay together.

### Implementation layering and shared internals

- **Host-private `Impl` layout:** Host-private implementation lives under `src` with an `Impl` suffix, such as `HostImpl.hpp` for `Host::Impl`. Larger implementations may use a same-named subdirectory contributing sources via `target_sources`. Dependencies flow strictly from the host into its implementation: child directories must not include parent-private headers (including via include-root shortcuts), and public headers must not include private headers.
- **Shared Core and Runtime internals:** Core shares `SpriteVisuals`, joystick device tracking and text configuration codecs through `src/Shared/include/CoreShared` (implemented under `src/Shared/src`); consumers include only the interface headers, while host companion headers stay beside their host source. Shared Runtime Lua services live in `Runtime/src/LuaServices`, and pure ConfigVars parsing lives in `Runtime/src/Metadata`.
- **Application platform interfaces:** Platform implementations share neutral interfaces under `Application/src/Platform/include`. The application host applies platform results to runtime launch options; platform implementations neither include host-private headers nor own startup-error reporting.
- **Windows launchers:** Windows editor and game launchers compile the shared source under `Engine/PlatformHosts/Common`, where `WindowsLauncher.hpp` exposes `RunLauncher` with a relative executable path and `LauncherWorkingDirectory` policy. The editor launches `Binaries\Ludork.exe` with the launcher directory as its working directory; the game launches `Binaries\Main.exe` inheriting the caller's working directory. Both forward arguments, standard streams and the child exit status. C++ Source templates retain this shared source.

### Standard `ClassRuntime` layers

Standard `ClassRuntime` dependencies flow `Class → Composite → Instance → Native → Detail`, with downward shortcuts permitted:

- **Detail:** Neutral state and queries.
- **Native:** Native members and properties.
- **Instance:** Native construction and disposal.
- **Composite:** Indexing and metatables.
- **Class:** Allocation, finalisation and `super`.

### Boundary validation (`ImplBoundaryValidate`)

The boundary checker inspects private headers in Engine and Application (including parent-private headers reached via include search roots), verifies Standard layer direction and acyclicity, and rejects static `Source.*` project Lua module paths or type references in first-party Engine C++ strings and binding annotations. Static checks do not trace dynamically constructed paths; generic native services receive project module names from callers.

CMake's `ImplBoundaryValidate` target records a successful check in the build directory and reuses it while inputs remain unchanged:

- **Tracked inputs:** Source, Runtime, Standard, EditorBridge, LiveDebug and Application source trees, Lua runtime files, LuaSF headers, the compiled Toolchain bundle, validation build rules, and file/directory additions or removals.
- **Lua stubs and metadata:** Adding or removing a Lua stub invalidates the cache, while refreshing stub contents does not. Generated `*_meta.lua` contents are not inputs.
- **Failures and direct runs:** A failed check removes the success marker and blocks the build until a subsequent check passes. Direct `ludork-toolchain check impl-boundary-check <project-root>` commands (including native CI) always run the full check. Rebuild Toolchain after changing checker sources before invoking its compiled executable.

### System composition, threading and `CellSize`

- **System components:** `System` privately composes `Display` (window), `FramePipeline` (canvas, effects and transition targets), `SceneStack` (queued operations and retired scenes) and `Lifecycle` (shutdown state). Components expose operations rather than mutable state aggregates. Render targets rebuild between frames.
- **Scene thread ownership:** The game thread owns scene updates, rendering and camera render textures across all backends (including OpenGL and OpenGL ES). See [SceneBase](<../Lua and Blueprint Scripting/Global and Core Modules/Core Modules/GlobalCore/Scenes and System.md#scenebase>) for the per-frame callback order.
- **Video playback threading:** The game thread runs video playback directly, whereas calls from other native threads queue playback for the next scene frame boundary and wait for completion or failure, releasing any held Lua session lock while waiting (runtime shutdown wakes queued callers with an error). On native hosts, the video worker opens the file, probes its streams (with FFmpeg selecting the decoder thread count automatically) and converts due H.264 frames into three reusable RGBA slots for the game thread to upload. When playback is unmuted and an audio track is present, the worker opens a separate input stream for audio so it can seek independently, and a dedicated audio worker feeds decoded AAC samples into a bounded PCM ring buffer consumed by the audio callback.
- **Runtime batch worker pool:** The runtime session owns the shared `ludork::standard::BatchWorkerPool` and joins its workers at shutdown. On native hosts with `N` logical processors available to the process, queued chunk builds, animation prefetch, sound preloading, FileBatch unpacking and parsing, and texture decoding share up to `max(1, N - 1)` background CPU slots. Terrain and autotile loops reuse their caller's slot and can borrow spare helpers; a synchronous `run` or `runRanges` starts its first shard immediately on the caller and waits only for its own batch to finish, while helpers claim new shards at shard boundaries with room left for participating callers. On a single logical processor, the caller and one background worker can still both make progress. `Task::wait()` may execute its own queued task on the waiting thread; cancelling a queued task makes its result ready immediately, whereas work already in progress runs to completion.
- **World chunk builds:** World chunks build from immutable cell and neighbour snapshots. Workers take the highest-priority queued chunk first, preserving submission order among equal priorities; the owning thread publishes complete CPU geometry, occlusion and passability together, and rendering uploads vertex buffers on demand. Viewport preparation requests only intersecting chunks across layers under one shared in-flight limit. WebGL advances queued work cooperatively.
- **Background task joins and resource caching:** `BackgroundTask::join()` waits for completion and rethrows any task exception on the caller. On WebGL, `join()` can suspend even inside another task; attempting to join the current task or its waiting caller raises an error. In `ConcurrentResourceCache`, concurrent requests for the same key share the pending load, whereas recursively requesting that key on the owning thread or Web task raises an error.
- **WebGL frame polling budget:** In each WebGL scene frame, the scene loop, file batches and `AsyncOperation` share an 8 ms budget for routine `BackgroundTask::pollFrameTasks()` calls. Each call takes a time slice of up to 2 ms from the remaining budget, and `FileBatch` calls `BackgroundTask::yieldIfNeeded()` between directory entries, 64 KiB read chunks and work items to yield once the slice expires (a running task can exceed its budget until it yields). Once the frame budget is spent, routine polling resumes on the next frame; explicit waits such as `join()` or a file batch waiting for an item continue advancing the work they need.
- **Cross-platform condition waits (`BackgroundTask::Condition`):** Use `BackgroundTask::wait(condition, lock, predicate)` or `waitUntil(condition, lock, deadline)` (with a `std::chrono::steady_clock` deadline) across native and Web builds, updating state under the same mutex before calling `notify_one()` or `notify_all()`. Waiting releases the lock and reacquires it before rechecking the predicate or returning (recheck state after `waitUntil`); a waiting Web task becomes eligible to run on notification or when its deadline expires.
- **Direct pool lifetime and unloading:** A Windows executable that constructs a pool directly registers cleanup for normal process exit. A host that dynamically unloads `LudorkStandard` must first stop its producers and call `BatchWorkerPool::shutdown()` from a thread outside pool callbacks to drain outstanding tasks and join retired workers; a subsequent runtime session can create a new pool.
- **`EngineState::CellSize`:** A positive C++ compile-time constant with no project-level or runtime override. Changing it requires rebuilding the engine, the editor and the templates.

## Native text input boundary

Engine owns the edit session through `Input/TextInputService.hpp`, while platform hosts implement `Input/TextInputHost.hpp`. The contract uses UTF-8 text, byte offsets at grapheme boundaries and caret rectangles in window-client pixels.

Hosts emit session-tagged events through a thread-safe sink. Service operations run on the game thread or before it starts. Standard provides Unicode segmentation and whitespace handling through `utf8proc`.

## Native WebView boundary

Runtime provides the [`Engine.OpenWebView(url)`](<../Lua and Blueprint Scripting/Global and Core Modules/Core Modules/Engine/Events and Module Root.md#openwebview>) binding and checks for an HTTP or HTTPS URL on all targets. On WebGL, each valid call requests a new browser tab. Runtime sets `window.opener` to `null` before navigation and creates no native overlay or WebView input capture session.

On native players, Runtime owns the web-page service. `Runtime/WebViewHost.hpp` defines the platform host factory, window attachment and session-tagged completion; `Runtime/WebViewService.hpp` supplies input blocking.

- **Lifecycle:** Factories may be installed before VM initialisation. `Display` attaches a host to the live native window and detaches it before replacement or destruction. Each open request gets a new ID; the host navigates its existing layer, so a late completion for an older request cannot close the current session. A rejected request preserves the existing page and session.
- **Platform backends:** Hosts run UI work asynchronously without blocking the game loop or calling Lua on completion. macOS and iOS use `WKWebView`, Android uses the system WebView, HarmonyOS uses ArkWeb, and Windows uses the system Evergreen WebView2 Runtime.
- **HarmonyOS input isolation:** The HarmonyOS overlay root sets `HitTestMode.BLOCK_HIERARCHY` so its Web component and Close button receive touch events while lower siblings and ancestors do not. The game `XComponent` stays mounted beneath the overlay.

## Core headers and Runtime boundary

Core Lua-binding headers include `<CoreMinimal.hpp>` from `Engine/Runtime/include`, which supplies annotations, runtime types, common C++ types and the SFML Graphics, Window and System modules. Include module exports and direct type dependencies explicitly; every public header must compile independently.

Handwritten Core (including private sources) accesses VM and binding services exclusively through Runtime APIs, exposing Core functions to Lua through generated module bindings rather than manual registration; module initialisers and teardown hooks may forward an opaque `lua_State*` only to Standard or Runtime services (such as registering editor commands or lifecycle callbacks). The boundary checker rejects direct Lua, LuaSF or LuaGlue API calls as well as any Lua, LuaSF or LuaGlue headers reached directly or transitively from handwritten Core. Runtime also owns isolated audio execution, while Core retains gameplay and playback policy. Runtime internals execute private operations within an active `RuntimeScope`, and facades provide the external entry boundary.

For API types, container ownership and Lua-reference operations, see [Runtime Value Boundaries](<Runtime Value Boundaries.md>).

## Native pointer casts

`<CoreMinimal.hpp>` includes `<Cast.hpp>`; lower-level headers may include `<Cast.hpp>` directly. Use `ludork::Cast<T>(pointer)` for checked native downcasts and cross-casts after [declaring the cast protocol](<Macro Reference.md#native-cast-declarations>), passing the target class `T` without `*`. Statically known upcasts may use implicit conversion or `static_cast`; never use an unchecked `static_cast` in place of a dynamic type check.

- **Pointer semantics:** Both raw pointers and `std::shared_ptr` are supported; reference and `void` targets are not provided. Null or mismatched inputs return empty results. Constness and multiple-inheritance subobject offsets are preserved. Successful `std::shared_ptr` casts alias the original control block, and the rvalue overload transfers ownership only on success.
- **Type keys:** Dynamic type queries compare compiler-generated type-signature strings by content across modules. These keys are internal to a complete build with the same toolchain, not persistent IDs or a cross-toolchain ABI.

## Build the project

From the checkout root, build the sample project with the macOS or Windows commands below. Replace `Game` with the path to your own project when needed.

```bash
./.tools/Toolchain/ludork-toolchain build native-build Game Debug
./.tools/Toolchain/ludork-toolchain build native-build Game Release
```

```bat
.tools\Toolchain\ludork-toolchain.exe build native-build Game Debug
.tools\Toolchain\ludork-toolchain.exe build native-build Game Release
```

### Toolchain bundle and entry points

Repository initialisation prepares the shared toolchain bundle at `.tools/Toolchain`; installed editors and extracted BuildTools packages place it at `BuildTools/Toolchain`. The bundle contains the `ludork-toolchain` executable (`ludork-toolchain.exe` on Windows) with six top-level subcommands (`build`, `codegen`, `assets`, `pack`, `editor` and `check`) and its shared runtime directory — keep the complete directory together when copying or distributing it. Published tools need no system Python; rebuilding Toolchain from source requires Python 3.12.

- **Build command:** `ludork-toolchain build native-build <project> <Debug|Release>` configures and builds the project, then records a successful build. It locates the checkout's `tools` or the installation's `BuildTools` from its executable. Pass `--tools-directory <tools>` to override this location. Add `--target PreviewHost` to build just the preview host and validate the published result. Shared editor-launcher and host Lua-compiler tasks are documented in [Shared build tasks](https://github.com/JasonLeon01/Ludork/blob/main/tools/README.md#shared-build-tasks).
- **Desktop editor modules:** For desktop Debug builds, `native-build` builds both [editor modules](#module-architecture) alongside `Main`. When invoking CMake directly with a multi-configuration generator such as Visual Studio, pass `--config Debug --target LudorkEditorBridge LudorkLiveDebug Main`; regular `Main` and `ALL_BUILD` targets leave both modules out, and building either module explicitly outside Debug fails unless `LUDORK_BUILD_STANDALONE=ON`.
- **Standalone Release builds:** Run `ludork-toolchain build native-build <project> Release --standalone` to build only the native files for an editable Standalone project, and pass `--standalone` to `native-build-state check` as well. Regular and Standalone Release builds share `bin/Release`, with the build record identifying which mode was built last. For scripts, `ludork-toolchain build native-build-state check <project> Release --standalone --require-current` exits with `0` when current, `1` when outdated and `2` on error (without `--require-current`, both current and outdated builds exit with `0`). Rebuilding PreviewHost during mobile or Web packaging can invalidate the shared Release output; converting again rebuilds the required files without affecting existing Standalone projects.
- **Direct CMake and dependencies:** Direct CMake integration passes `-DLUDORK_TOOLCHAIN_DIRECTORY=/path/to/Toolchain`, and IDE generation accepts `--toolchain-directory`. For a source checkout, `ludork-toolchain build dependencies <project-root> --repository-root <repository-root> [--only <name>]` prepares the selected source dependencies, not the LuaSF bindings. See [Third-party source dependencies](#third-party-source-dependencies).
- **Editor workflow:** **Construct** runs the Debug build for a C++ Source project. After a direct CMake build, run an incremental `ludork-toolchain build native-build` to refresh the build record used by **Play**. Changes to third-party sources or external CMake settings also require **Construct** or `ludork-toolchain build native-build`; see [Run, Debug and Package](<../Editor User Guide/Run Debug and Package.md>).
- **CI runners:** Download `Ludork-BuildTools-<version>-<platform>.tar.gz` from the matching Release, extract it and run `ludork-toolchain build` or `ludork-toolchain pack` from `BuildTools/Toolchain/`. For a desktop game distribution, run the `pack_project` script in `BuildTools/`. Install the project's required compiler and SDK on the runner.
- **Exported Xcode projects:** [Exported Xcode projects](<../Editor User Guide/Run Debug and Package.md#xcode-projects>) use the bindings and runtime constants prepared during export. Xcode calls CMake with `LUDORK_OPTIMIZE_DEBUG=OFF` so you can step through C++ in Debug. The build Mac needs no Ludork toolchain.

### Linux player builds

[Linux packaging on Windows](<../Editor User Guide/Run Debug and Package.md#linux>) configures and builds the Release `Main` target with CMake and Ninja inside WSL2 (`LUDORK_BUILD_PREVIEW_HOST=OFF`). Each project keeps its own synchronised source copy, cached FetchContent dependencies and CMake build tree under `${XDG_CACHE_HOME:-$HOME/.cache}/ludork/linux-pack`, separate from Windows build and preview outputs. Code generation and boundary checks run through the host Windows Toolchain via wrapper scripts, while UI validation reads the project's native preview registry.

The `LudorkLinuxPlayer` CMake install component stages stripped `Main` under `usr/game` inside the AppImage and places engine, SFML, Lua and bundled runtime shared libraries under `usr/game/Binaries`, using `$ORIGIN`-relative `RPATH` entries (and `AppRun` `LD_LIBRARY_PATH` setup) so `Main` resolves libraries relative to itself. Projects with FFmpeg enabled build and bundle shared FFmpeg libraries via `Engine/cmake/FFmpeg/build_linux.sh`. Packaging verifies with `ldd` that no runtime dependencies remain unresolved and leaves glibc, the dynamic loader, graphics drivers, X11 and `udev` to the target Linux system.

### Windows compilers

Windows x64 game builds support MSVC, MinGW-w64 GCC and LLVM Clang (`clang-cl.exe`), including PreviewHost, FFmpeg-enabled builds, Source-to-Standalone conversion and game packaging. GNU Make and Git Bash are required wherever a dependency build uses them (including FFmpeg); installed editor tools supply Toolchain and GNU Make under `BuildTools/`. Tool preparation and editor packaging keep their standard toolchain.

- **LLVM Clang requirements:** Requires `clang-cl.exe`, `lld-link.exe` and `llvm-lib.exe` from the same LLVM installation, Visual Studio 2022 C++ build tools, a Windows SDK and Ninja on `PATH`. It targets the MSVC ABI and runtime libraries using Ninja, and does not require Visual Studio's ClangCL integration component.
- **Explicit compiler selection:** `ludork-toolchain build native-build`, `ludork-toolchain pack standalone-pack` and `pack_project` read the project's [compiler setting](<../Editor User Guide/Project Settings and Asset Layout.md#mainproj>) and configure the selected MSVC, MinGW or LLVM toolchain explicitly rather than inheriting another compiler from `PATH`. A missing configured compiler fails the build without silently substituting another installation.
- **Switching compilers:** All three compilers write CMake output to `build` and runtime output to `bin/<configuration>`. Use [Change project compiler](<../Editor User Guide/Run Debug and Package.md#windows-project-compiler>) in the editor to confirm removal of previous native outputs before switching. Command-line builds fail without deleting files if existing CMake or build records belong to another compiler; do not preconfigure a different generator or compiler in the same cache.
- **MinGW runtime files:** MinGW builds publish `WebView2Loader.dll` and the required GCC runtime DLLs beside the game and PreviewHost in `bin/<configuration>`. Editable Standalone projects and game packages carry these files in `Binaries`, so target machines need no MinGW installation (web pages still require the installed Evergreen WebView2 Runtime). When distributing a MinGW-built game, include the runtime notices and compiler runtime source-distribution materials described in `Licenses/NativeDependencies/MinGW-RUNTIME-NOTICE.md`.

> **Note:** WinLibs GCC 14.2 can fail to create generated `.obj.d` files when full paths exceed Windows' traditional path-length limit, even when the parent directory exists. Create MinGW projects under a short root path to leave room for generated binding filenames.

### Compiler flags, RTTI, IPO and precompiled headers

- **Debug optimisation:** `LUDORK_OPTIMIZE_DEBUG` defaults to `ON` and controls Debug optimisation, including Debug IPO for LuaSF binding objects and the shared LuaGlue runtime. In Debug builds, the [Lua global `DEBUG`](<../Getting Started/Ludork Lua Advanced.md#platform-configuration-and-files>) remains `true` with optimisation on or off. LuaGlue checks argument types and bounds in every configuration.
- **Disabled RTTI:** First-party C++ must not use `dynamic_cast`, `std::dynamic_pointer_cast` or `typeid`. `Engine/cmake/LudorkCppOptions.cmake` disables RTTI for C++ and Objective-C++ in every configuration (`/GR-` on MSVC and `clang-cl`; `-fno-rtti` on GCC, GNU-style Clang and AppleClang) across game, Preview, Lua-disabled builds and source-built dependencies. LuaGlue identifies types without RTTI, and exception handling stays enabled. Rebuild all native modules together after changing this policy; imported libraries and system frameworks keep their own settings.
- **Release IPO and symbol visibility:** Release builds enable IPO/LTO for Standard, its `ClassRuntime` OBJECT target, the final mobile application target, Runtime and Core (MinGW keeps IPO disabled). `ClassRuntime` hides symbols and inline symbols while keeping explicit public exports available.
- **Release linking and debug symbols:** Apple Release links use `-dead_strip`; MSVC and LLVM Clang emit separate PDB files with `/OPT:REF /OPT:ICF`; Android and HarmonyOS use toolchain section garbage collection. Retain unstripped build outputs and debug symbols for diagnosing releases — [packaging](<../Editor User Guide/Run Debug and Package.md#packaging>) strips only the final distribution output.
- **Precompiled headers (PCH):** Enabled by default for `LudorkStandard`, `LudorkStandardClassRuntime`, `LudorkRuntime`, `Engine`, `GlobalCore`, `GlobalFunctions`, `PreviewHostRuntime` and `PreviewHostExecutable`. Each target builds a PCH specific to its compiler, configuration, architecture and compile definitions — never reuse PCH files across targets or build variants.
- **PCH contents and exclusions:** In Lua-enabled builds, `LudorkRuntime`, `LudorkStandard` and `LudorkStandardClassRuntime` precompile `LuaSF.hpp` and `LuaGlue/LuaGlue.hpp`, while handwritten Core and Preview targets (and all `LUDORK_WITH_LUA=OFF` builds) precompile standard-library headers. Objective-C/Objective-C++ sources and files with per-file MSVC or `clang-cl` Debug optimisation overrides skip PCH. Every source still needs its direct includes, and every public header must compile independently.
- **Generated binding targets:** Generated Core bindings compile in the internal `EngineBindings`, `GlobalCoreBindings` and `GlobalFunctionsBindings` OBJECT targets whose PCH starts with the module's generated conversion traits. Each binding target declares its Lua, LuaSF and LuaGlue dependencies privately, and its host library links it to pull in both the generated objects and their link dependencies with no extra runtime libraries or Lua modules. On macOS, single-arm64 AppleClang Release builds compile each binding target's PCH and generated sources with `-Os`.
- **Disabling PCH:** Run `cmake -S Game -B Game/build -DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON` (substituting your project's source and build paths), then run `ludork-toolchain build native-build` to update the build record for **Play**. Generated binding units then receive their conversion traits via forced inclusion. Set `-DCMAKE_DISABLE_PRECOMPILE_HEADERS=OFF` to re-enable PCH.

### Third-party source dependencies

- **LuaSF and Lua:** LuaSF is a binder only and owns neither the Lua VM nor its dependencies. The game runtime creates `lua_State` with `luaL_newstate` and `luaL_openlibs`, hands it to LuaSF via `LuaSF_initialize_state` and `LuaSF_register`, and tears it down through `ludork::standard::shutdown` and `lua_close`. Both LuaSF and SFML consume one Lua 5.5 runtime; desktop builds share LuaGlue, while mobile and Web targets link it statically.
- **Building a project:** C++ Source templates include the prepared `Engine/ThirdParty/LuaSF` and `Engine/ThirdParty/LuaGlue` source trees. Building or packaging an exported project compiles these sources directly; it does not run the LuaSF generator or require LLVM 18 for binding generation.
- **Regenerating bindings in a source checkout:** If you change the project's SFML-ME headers, run `python tools/luasf/initialize.py <project>` from the checkout root with Python 3.12. The script reads `<project>/Engine/ThirdParty/SFML/include` without installing or replacing SFML. It generates the LuaSF bindings and installs the matching LuaGlue sources as a pair; edits inside either output directory can be overwritten. On a fresh checkout, `tools/init.sh` or `tools/init.bat` runs this script after preparing dependencies. For generation it sets up `.tools/luasf-python` with `clang==18.1.8` on demand; supply host LLVM 18 and the host C++ SDK separately. If needed, set `LIBCLANG_PATH` to the absolute path of the libclang **file**, not its directory. See [Native dependency preparation](https://github.com/JasonLeon01/Ludork/blob/main/tools/README.md#native-dependency-preparation) for platform commands.
- **Using a local SFML archive:** To replace the installed SFML intentionally, set `SFML_SOURCE_ARCHIVE` before preparing the `sfml` dependency. Supply a `.zip` or `.tar.gz` rooted at `SFML/` containing `CMakeLists.txt` and `include/SFML/Config.hpp`. To keep an installed development copy, skip dependency preparation and run only the binding generator above. Packaging does not import dependencies.
- **CMake source overrides:** CMake defaults to the project's `Engine/ThirdParty` directories. Select external sources with `-DLUDORK_LUASF_SOURCE_DIR`, `-DLUDORK_LUAGLUE_SOURCE_DIR`, `-DLUDORK_SFML_SOURCE_DIR` and `-DLUDORK_LUA_SOURCE_DIR`. Unless set explicitly, LuaGlue is the `LuaGlue` sibling of the selected LuaSF directory. These settings select sources for compilation; they do not change the SFML tree read by the generator.
- **SFML:** SFML is a required source project whose `sfml-*` targets LuaSF reuses. Mobile builds link SFML statically, whereas desktop builds follow `LUASF_BUILD_SHARED_SFML` (default shared); `versions.conf` selects the SFML repository and tag. A local SFML fork must provide `sf::rhi::shutdownDevice()` for desktop game and PreviewHost teardown, `SFML/Window/CocoaInput.hpp` for macOS text input, `SFML/Main/MainHarmony.hpp` and `SFML/Window/HarmonyKeyboard.hpp` for HarmonyOS N-API initialisation and key mapping, and the GLES 3 context request required by HarmonyOS GPU particles (see [Common Particles](<../Editor User Guide/Common Particles.md>)).
- **IXWebSocket:** Dependency initialisation installs IXWebSocket 12.1.0 at `Engine/ThirdParty/IXWebSocket` (pinned in `versions.conf` to commit `bf7ad53c02612643e1cf72e37c8749491798d33d`). `Engine/cmake/LudorkIXWebSocket.cmake` provides static `ixwebsocket::ixwebsocket` for GlobalCore's optional WebSocket transport, disabling TLS, compression, demos, tests and installation within its scope.
- **IXWebSocket packaging and transport:** Source templates and mobile packaging retain IXWebSocket source, and packages ship `Licenses/IXWebSocket/LICENSE.txt` and `THIRD-PARTY.txt`. The native client uses IXWebSocket helpers for URL parsing and handshake validation. HTTP and HTTPS select WS and WSS respectively. Apple clients use Network.framework for the connection and system trust. Other native clients use SFML Network with Mbed TLS. Web builds use browser HTTP/WebSocket transports. See [Configure a packaged client](<../Simple Server/Deployment and Editor Settings.md#configure-a-packaged-client>).
- **Bindgen and output directories:** CMake runs `ludork-toolchain codegen core-bindgen` automatically; see [Generated Metadata and Stubs](<Generated Metadata and Stubs.md>). `Intermediate/` is excluded from templates and recreated by a normal build; `bin/` and `build/` live at the project root.

### Mobile and Web builds

- **Web (WebGL 2):** Uses Emscripten and Ninja, writing outputs to `build-web` separately from native previews. The runtime, Lua modules and optional FFmpeg link statically into one Wasm module using the OpenGL ES 3 shader translation path; the build enables standard Wasm SIMD128 (`-msimd128`) for SFML's PNG encoder and decoder in `Image.cpp`. JSPI allows the synchronous Lua and C++ call stack to suspend and resume across frame waits, timers and browser I/O, while C++ exceptions and Lua protected calls use native Wasm exception handling (compile separate C++ dependencies with `-fwasm-exceptions` and C dependencies that use `setjmp` with `-sSUPPORT_LONGJMP=wasm`). The game and its cooperative tasks run on the browser main thread without pthreads: split long native work at `BackgroundTask::yield()` points, use browser transports for networking, and ensure browser-dispatched input and audio callbacks return synchronously. The host restores browser storage and prepares audio before entering Lua.
- **Web FFmpeg:** `Engine/cmake/FFmpeg/build_web.sh` builds static Wasm MOV/H.264/AAC software decoders with `swscale` and `swresample`, excluding threading, hardware acceleration, network protocols, encoders and CLI tools (Windows requires Git Bash and GNU Make). The build enables SIMD128 for `libavcodec/h264_*.o` plus `h264chroma.o`, `h264dec.o`, `h264dsp.o` and `h264idct.o` in the same directory. See [WebGL packaging](<../Editor User Guide/Run Debug and Package.md#webgl>).
- **iOS:** Uses a single-window `UIScene` host whose scene manifest selects the scene delegate. The host associates its window with a `UIWindowScene` and starts the runtime once active. A temporary scene disconnection pauses the live runtime and retains its window for reconnection within the same session. Both the application and optional FFmpeg target iOS 16.3.
- **HarmonyOS toolchain:** Cross-built on Apple Silicon macOS via DevEco Studio's OpenHarmony native SDK; each package recreates its Stage and native build directories. Both the HAP target and compatible SDK are `6.0.2(22)` (`OHOS_COMPATIBLE_SDK_VERSION=22`), compiling Ludork, Lua, LuaSF, LuaGlue and SFML for `aarch64-linux-ohos22.0.0` with API availability diagnostics enabled (a newer compile SDK does not raise the deployment target).
- **HarmonyOS runtime and FFmpeg:** The app selects OpenGL ES 3 before creating GPU resources, declares `phone`, `tablet` and `2in1` in its Stage manifest, and requests `ohos.permission.LOCK_WINDOW_CURSOR`. Phones and tablets open in landscape; 2-in-1 devices support fullscreen and floating windows. FFmpeg-enabled builds use the same versioned target, OpenHarmony sysroot, MUSL selection and availability checks.
- **Android:** Host CMake cross-compiles with the selected NDK's Clang, using Ninja on Windows x64 and `Unix Makefiles` on Apple Silicon macOS. The native target uses `ANDROID_PLATFORM=android-24`, `ANDROID_ABI=arm64-v8a` and `ANDROID_STL=c++_static`. Lua, LuaSF, LuaGlue, Runtime, Core, `cjson`, SFML and optional FFmpeg link statically into `libludork.so`, which Gradle packages as a prebuilt `jniLibs` entry. Projects use the locally installed SDK and NDK. See [Android packaging](<../Editor User Guide/Run Debug and Package.md#android>) for version selection.
- **Android FFmpeg on Windows:** Git Bash and GNU Make run the FFmpeg build. For build tools that execute on Windows, a project configured for MinGW uses its matching `gcc.exe`. Other projects use the NDK's Clang with the Visual Studio C++ and Windows SDK environment. The Android libraries use the NDK's arm64 toolchain in both cases.

## Load the runtime modules

```lua
local Engine = require("Engine")
local GlobalCore = require("GlobalCore")
local GlobalFunctions = require("GlobalFunctions")

local Components = GlobalFunctions.Components
local UI = GlobalFunctions.UI
local NodeGraph = GlobalFunctions.NodeGraph
local Manager = GlobalFunctions.Manager
```

Load these three roots in the order shown above. Access `GlobalFunctions` groups through their tables so they do not leak into the module root. Standard globals are already installed; `CoreSystem` is not a runtime module.
