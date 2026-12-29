---
name: ludork-verify
description: Select and run Ludork checks for editor, native, Lua, server, asset, documentation and packaging changes. Maintain build and CI workflows.
---

# Ludork verification workflow

For changes to CI, release packaging or installers, also read the relevant sections of [CI and packaging contracts](references/ci-and-packaging.md).

## Select checks from the change

Identify the task's changes, including new files, separately from unrelated pre-existing changes. Use the smallest set of checks that covers the requested outcome and affected contract, including the mandatory formatters and Lua diagnostics in AGENTS.md. Combine rows for cross-layer changes; these are selection criteria, not an instruction to run every row.

Commands below run from the repository root on macOS. On Windows use `.tools\Toolchain\ludork-toolchain.exe <role>`, `.venv\Scripts\python.exe` for Python build scripts, and the Windows entry for shell workflows such as `init`. [tools/README.md](../../../tools/README.md) owns build and packaging usage. Reuse an initialized environment; run `init` only when setup is missing, and rebuild Toolchain after changing its sources before consuming its executables.

For client changes, refresh editable Source projects with `.venv/bin/python tools/create_game_templates_local.py`. Use `.GameTemplatesLocal/<name>` for `<project>` below. Check Empty and every affected gameplay project for shared changes. For a gameplay-only change, check its composed project, including inherited files. The native build command for Main needs a project with `Main.proj`. Rebuild changed native bindings before running project Export with the official plug-ins.

| Change | Relevant verification |
|---|---|
| Markdown or agent instructions only | Re-read changed content; check local links, paths, conflicting rules and locale parity. Validate skill frontmatter and referenced resources. For changed routing, try a realistic in-scope request and a nearby out-of-scope request. No editor/native build is needed. |
| Editor C# | `dotnet build Ludork.csproj -c Debug`; inspect affected UI behaviour for visible/input changes. |
| MCP or optional project agent templates | After building the editor, run [the MCP checks](../../../tools/README.md#local-mcp-server) and exercise the affected desktop workflow using [ludork-mcp](../ludork-mcp/SKILL.md). |
| First-party C++ | Format changed headers/sources, then run `./.tools/Toolchain/ludork-toolchain build native-build <project> Debug` or build the affected target in an existing CMake build. |
| C++/Lua host and implementation boundaries | `.tools/Toolchain/ludork-toolchain check impl-boundary-check <project>` for the affected workspaces. |
| Core bindings or bindgen | Rebuild Toolchain if changed, then the native build to regenerate/compile bindings; inspect affected stubs/metadata and exercise the changed Lua boundary. |
| Lua, handwritten metadata or stubs | Format the changed authored files with EmmyLua and run full-workspace diagnostics on each affected project. Exercise changed behaviour in the owning runtime or editor. |
| Blueprint or material definitions, compiler, runtime or packaging | Follow [Blueprint and material verification](#blueprint-and-material-verification) for the affected boundaries. |
| Declarative UI JSON or asset moves | `.tools/Toolchain/ludork-toolchain assets ui-assets validate <project>` with its prepared preview, or pass `--registry Templates/Standalone/EditorCache/UiPreview.registry.json` from the matching native build. Inspect the affected UI and its references. |
| Native UI registry/adapters or editor UI registration | `.tools/Toolchain/ludork-toolchain check ui-adapter-check .`; build the affected editor/runtime/preview host. |
| Shell/build/CI wiring | Syntax-check changed `.sh` with `sh -n`; validate workflow YAML with `actionlint` when available; exercise the affected local entry point or report platform limitations. |
| Server | Use [ludork-server](../ludork-server/SKILL.md) for template and runtime checks. In `Game/Server/` with Node.js 24+ run `npm ci`, `npm run typecheck`, `npm run lint` and `npm run build` for source changes. Check changed Lua against the separate Server EmmyLua workspace. Exercise the affected local session or deployment in isolation. |
| Packaging/templates | Run the affected platform/variant entry point from `tools/README.md` and inspect its package. Templates retain editable graphs, embedded Blueprint and material output, the Game Variable Lua pair and native binding declarations. Exclude separate General Data, UI and locale Export files, export records and enum stubs. Check that game packages exclude the entire stub tree when Lua packaging changes. |

Rebuild Toolchain with `.venv/bin/python tools/build_toolchain_bundle.py`. Build the preview alone with `./.tools/Toolchain/ludork-toolchain build native-build <project> Debug --target PreviewHost`. Start the editor with `dotnet run --project Ludork.csproj`, or run the exported game with `(cd <project> && ./bin/Debug/Main)`. The C++ build already validates UI assets. Avoid repeating the same successful check without an intervening relevant change. Keep builds that share tools, build directories or packaging outputs sequential.

## Blueprint and material verification

- Run **Export** or `dotnet run --project Ludork.csproj -- --export-project <project>` with the matching PreviewHost, host `luac` and official plug-ins. UI generation alone skips [Blueprint compilation](../ludork-bindings/SKILL.md#blueprint-compilation). Inspect the two generated chunks and exercise the affected event. Review all pending local changes before [writing back template JSON](../../../AGENTS.md#game-templates).
- For material changes, check the default and authored programs, GLSL line arrays, uniform bindings and analysis data. Verify unsaved previews and run with a fresh user directory and a warm shader cache. Missing programs must require Export.
- For incremental Export changes, check that a second Export and layout-only edits preserve output, semantic or dependency edits invalidate it, and tampering is repaired. Invalid input must prevent a successful Export without partially replacing the generated batch. Check project opening separately for missing build outputs, damaged embedded output with unchanged inputs and pending graph edits.
- For runtime changes, use an isolated exported copy to confirm execution is independent of the original nodes and links. Missing or corrupt generated chunks must fail. Exercise the affected inheritance, Mixin reload, shared locals, synchronous member events or asynchronous cancellation paths.
- For packaging changes, test the supported combinations in [game packaging options](../../../tools/README.md#game-packaging-options). Check that `lua` and `meta` are both line arrays by default and both single Base64 bytecode strings with `--compile-lua`. Check that selecting `Scripts` through a hook also compiles both fields and selecting `Scripts/Source` alone leaves them as arrays. Reject mixed representations and linked Blueprint paths before copying resources. `--encrypt-data` independently selects LDC. Verify the source assets are unchanged. Check that player packages omit graph and layout data while preserving existing types and runtime fields. Confirm embedded GLSL follows Data encryption independently of shader-file encryption. Run the packaged code, including `.ldpak` when affected. Keep source projects and editable Standalone conversions in plaintext.

## EmmyLua

Use the installed EmmyLua editor integration or language server. Format every changed authored `.lua`/`.d.lua` using the built-in formatter or `textDocument/formatting`. Apply edits to the owning source files. Refresh composed projects for client edits. Run server diagnostics from `Game/Server/` or the composed project's `Server/`. Run full-workspace diagnostics with each project's own root and `.emmyrc.json`. Include errors, warnings and hints; keep all three at zero whenever reasonably possible.

Preserve authoritative native/schema types. Fix control flow and callers; a narrow suppression is appropriate only for a confirmed analyser limitation. If the language server, generated stubs or dependencies are unavailable, identify the missing prerequisite, complete independent checks and report diagnostics as unrun. Do not substitute a different formatter or claim a syntax check is full EmmyLua validation.

## Evidence from the running product

- Match the check to the failure. A build proves compilation. Use an actual invocation for a binding, a played scene for a gameplay change, and an extracted archive for a packaging change.
- For a reported visual, timing or sound issue, use the supplied reference and a comparable run where available. Inspect the relevant interval at playback speed, then examine nearby frames or audio around the first mismatch. Keep timestamps, frame indices and observed symptoms separate from explanations. Recheck the repaired interval and its neighbours.
- Use only media and tools available in the session. If playback, capture or a target platform is unavailable, verify what other evidence supports and state the remaining gap. Keep recordings and temporary harnesses outside tracked assets.

## Documentation site

Use the separate `gh-pages` worktree described in the [AGENTS documentation workflow](../../../AGENTS.md#documentation-workflow). After code verification, check the frontend with its lint, type-check and build commands; preview under `/Ludork/` and exercise affected version, language, navigation and embedded routes. The documentation commit hook rebuilds and stages generated output. Local preview and build checks do not establish GitHub Pages deployment. Keep documentation-only checks in that worktree; main-branch editor builds do not consume website sources.

## Completion

When a check fails, distinguish a product defect from an environment or probe failure. Fix the cause within scope and rerun the affected path. Reuse successful results for unchanged inputs, configurations and dependencies.

For authorized commits inspect both working tree and index in each affected worktree. Include intended new files and deletions. Run `.tools/Toolchain/ludork-toolchain check global-functions .` before business commits. Let the documentation hook include its generated outputs. Verify the resulting SHA, remaining changes and any unrun checks.
