# Build, Publish and Troubleshooting

PreviewHost belongs to the editable project. Keep its executable, dedicated runtime library and UI control registry aligned with the project's native controls and the editor protocol.

## Preparing Source and Standalone projects

For a **C++ Source** project, **Construct** builds the Debug game and preview runtime without launching gameplay; a full desktop `ludork-toolchain build native-build` build also produces the preview artefacts. **Standalone** projects use the matching preview runtime bundled in `Binaries`. Map edits preview immediately after each change without **Play** or **Export**.

Windows x64 previews support the same MSVC, MinGW-w64 and LLVM Clang toolchains as game builds. Follow [Build the project](<../Native C++ Development/Build and Module Layout.md#build-the-project>) for toolchain setup and the runtime DLLs carried by editable projects and packages.

Build only the preview host on Windows with:

```text
.tools\Toolchain\ludork-toolchain.exe build native-build Game Debug --target PreviewHost
```

On macOS:

```sh
./.tools/Toolchain/ludork-toolchain build native-build Game Debug --target PreviewHost
```

Validate published project artefacts with `ludork-toolchain build preview validate Game`, replacing `Game` with the project root when necessary.

Native UI control changes require rebuilding the project and publishing its updated registry. See [Native UI Adapters](<../Native C++ Development/Native UI Adapters.md>) for control registration and [Declarative UI Authoring Workflow](<../Lua and Blueprint Scripting/Declarative UI/Authoring Workflow.md>) for asset and generated-code ownership.

## Build configurations

| Build | `LUDORK_BUILD_PREVIEW_HOST` | `LUDORK_BUILD_GAME_APPLICATION` | UI validation |
|---|---|---|---|
| Full desktop development | `ON` | `ON` | Matching desktop registry |
| Preview only | `ON` | `OFF` | Host publishes the project registry |
| Game only | `OFF` | `ON` | Supply `LUDORK_UI_REGISTRY_PATH` with the matching desktop registry |

Mobile cross-builds require an explicitly supplied desktop UI registry. Native builds do not generate UI Lua Views or declarations; use the separate [UI export workflow](<../Lua and Blueprint Scripting/Declarative UI/Authoring Workflow.md>). See [Run, Debug and Package](<../Editor User Guide/Run Debug and Package.md>) for the build and export records required by **Play** and **Pack**.

## Published artefacts and rebuilding

A desktop native build produces:

| Artefact | Purpose |
|---|---|
| `PreviewHost` | Native preview process for maps, Actors, particles, subtitles and UI |
| `PreviewHostRuntime` | Dedicated preview runtime library |
| `EditorCache/Preview.json` | Manifest describing the matching binaries and registry |
| `EditorCache/UiPreview.registry.json` | Version 1 control registry with required `limits` on every property |
| `EditorCache/Preview.building` | Temporary marker suspending connections during a rebuild |

- **Binary layout and reconnection:** **C++ Source** preview and game binaries share `bin/<configuration>`, whereas **Standalone** projects use `Binaries`. The editor reconnects once updated artefacts are published.
- **Build failures and UI validation:** Compilation, linking, description or publication failures leave preview unavailable until the next successful publication clears `EditorCache/Preview.building`. Full UI asset validation runs afterwards, so an asset error can fail the build while leaving the newly published preview usable for editing.
- **Runtime identifiers:** Generic preview services use `PreviewRuntimeService` and `PreviewRuntimeSnapshot`; UI-specific components use `UiPreviewClient`, `UiPreviewSession` and `UiPreview.registry.json`.

Missing, damaged or mismatched **Standalone** preview JSON regenerates from the current `Binaries/PreviewHost` during preview preparation, **Save**, **Export** or `ludork-toolchain build preview ensure <project-root>`. Recovery replaces only the two preview JSON files and preserves other cache files.

Even with `formatVersion` set to `1`, a missing `limits` object or a property default outside its declared type or range invalidates the registry; if the bundled host cannot emit a valid registry, update the matching Standalone runtime before regenerating metadata.

When a project state check fails, the editor reports both the operation and the cause. For a `preview` failure, verify that the installed build tools are available and match the editor version; the next check restarts the worker automatically.

An active `Preview.building` marker blocks recovery, and missing host binaries or dependencies produce errors. **C++ Source** projects require a build whenever their selected preview metadata is unavailable.

## Editable templates and final packages

[Source-to-Standalone conversion](<../Editor User Guide/Run Debug and Package.md#convert-source-to-a-standalone-project>) builds and publishes the matching Release preview alongside the editable project. On macOS, signing refreshes the preview build identity and validates the host before publishing. Only preview metadata is written to `EditorCache`; the source project's Export record is not copied.

Both **C++ Source** and **Standalone** editable projects and templates include preview support. Final game packaging uses the valid project UI registry for asset validation, then excludes preview executables, dedicated runtime libraries (including versioned libraries), manifests, build markers, temporary frame files and the `Engine/PreviewHost` source tree. Game executables and runtime libraries never link `PreviewHostRuntime`.

This exclusion applies to both loose and `.ldpak` layouts and to platform binary/resource directories, including macOS application bundles. Packaging operates on a staging copy without removing preview support from the editable project. See [Run, Debug and Package](<../Editor User Guide/Run Debug and Package.md#packaging>) for distribution, encryption and signing options.

## Troubleshooting

| Symptom | Action |
|---|---|
| Host, manifest or registry is missing | **Construct** the **C++ Source** project. For **Standalone**, regenerate its preview metadata; update the matching runtime if binaries or dependencies are missing. Then validate the published artefacts. |
| Protocol or capability is incompatible | Rebuild or update the host to supply the [required preview capabilities](<Architecture and Data Flow.md#capabilities-and-timing>). There is no fallback map renderer. |
| Preview pauses during a build | Wait for publication and reconnection. If the build failed, fix the build error and rebuild before retrying preview. |
| Windows build reports that runtime files are in use | Close the processes listed in the build log (including any externally launched game or test process), then rebuild. The log includes process IDs when Windows can identify the owners. |
| A newly added native control is unavailable | Rebuild its adapter and registry together; adding an editor Palette entry alone does not register a native control. |
| Packaging rejects UI assets or a registry | Fix the reported asset/registry mismatch using the matching desktop build; never replace the registry with one from an unrelated project. |
| Map dragging or animation is delayed | Inspect the timing stages in [Architecture and Data Flow](<Architecture and Data Flow.md#capabilities-and-timing>) at the actual output size. Native drawing, GPU readback, pixel copying and UI publication carry separate costs. |

View-specific placeholders and unsupported content are documented in [UI, Actor, Particle and Subtitle Previews](<UI Actor Particle and Subtitle Previews.md>); map display controls are in [Map and World Previews](<Map and World Previews.md>).
