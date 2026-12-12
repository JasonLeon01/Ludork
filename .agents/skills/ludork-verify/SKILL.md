---
name: ludork-verify
description: Select and run Ludork checks for editor, native, Lua, server, asset, documentation and packaging changes. Maintain build and CI workflows.
---

# Ludork verification workflow

For changes to CI, release packaging or installers, also read the relevant sections of [CI and packaging contracts](references/ci-and-packaging.md).

## Select checks from the change

Identify the task's changes, including new files, separately from unrelated pre-existing changes. Use the smallest set of checks that covers the requested outcome and affected contract, including the mandatory formatters and Lua diagnostics in AGENTS.md. Combine rows for cross-layer changes; these are selection criteria, not an instruction to run every row.

Commands below run from the repository root on macOS. On Windows use `.tools\Toolchain\ludork-<role>.exe`, `.venv\Scripts\python.exe` for Python build scripts, and the Windows entry for shell workflows such as `init`. [tools/README.md](../../../tools/README.md) owns build and packaging usage. Reuse an initialized environment; run `init` only when setup is missing, and rebuild Toolchain after changing its sources before consuming its executables.

For changes to client scripts and game assets, refresh the editable projects with `python tools/create_game_templates_local.py`. Use `.GameTemplatesLocal/<name>` for `<project>` below. Check Empty and every affected gameplay project for shared changes. For a gameplay-only change, check its composed project, including inherited files. Export the project with the official plug-ins before validating generated Lua and UI.

| Change | Relevant verification |
|---|---|
| Markdown or agent instructions only | Re-read changed content; check local links, paths, conflicting rules and locale parity. Validate skill frontmatter and referenced resources. For changed routing, try a realistic in-scope request and a nearby out-of-scope request. No editor/native build is needed. |
| Editor C# | `dotnet build Ludork.csproj -c Debug`; inspect affected UI behaviour for visible/input changes. |
| First-party C++ | Format changed headers/sources, then `./.tools/Toolchain/ludork-build native-build Game Debug` or the existing configured build's affected target. |
| C++/Lua host and implementation boundaries | `.tools/Toolchain/ludork-check impl-boundary-check <project>` for the affected workspaces. |
| Core bindings or bindgen | Rebuild Toolchain if changed, then the native build to regenerate/compile bindings; inspect affected stubs/metadata and exercise the changed Lua boundary. |
| Lua, handwritten metadata or stubs | Format the changed authored files with EmmyLua and run full-workspace diagnostics on each affected project. Exercise changed behaviour in the owning runtime or editor. |
| Declarative UI JSON or asset moves | `.tools/Toolchain/ludork-assets ui-assets validate <project>` with its prepared preview, or pass `--registry Templates/Standalone/EditorCache/UiPreview.registry.json` from the matching native build. Inspect the affected UI and its references. |
| Native UI registry/adapters or editor UI registration | `.tools/Toolchain/ludork-check ui-adapter-check .`; build the affected editor/runtime/preview host. |
| Shell/build/CI wiring | Syntax-check changed `.sh` with `sh -n`; validate workflow YAML with `actionlint` when available; exercise the affected local entry point or report platform limitations. |
| Server | Use [ludork-server](../ludork-server/SKILL.md) for boundary probes. In `Server/` with Node.js 24+ run `npm ci`, `npm run typecheck`, `npm run lint` and `npm run build` for source changes. Check changed Lua against the separate Server EmmyLua workspace. Exercise the affected local session or deployment in isolation. For template changes, run `python tools/pack_server.py build --output <temporary-archive>` from the root and compare extracted sources with `ludork-pack server-template Server <new-directory>`. |
| Packaging/templates | Run the affected platform/variant entry point from `tools/README.md` and inspect its package. Check that templates exclude General Data, UI and locale Export outputs, export records and enum stubs, retain the Game Variable Lua pair and native binding declarations, and game packages exclude the entire stub tree when Lua packaging changes. |

Rebuild Toolchain with `.venv/bin/python tools/build_toolchain_bundle.py`. Build the preview alone with `./.tools/Toolchain/ludork-build native-build Game Debug --target PreviewHost`. Start the editor with `dotnet run --project Ludork.csproj`, or run the built game with `(cd Game && ./bin/Debug/Main)`. The C++ build already validates UI assets; avoid repeating the same successful check without an intervening relevant change. Shared `.tools`, `Game/build`, `bin`, `obj` and packaging outputs must not be mutated concurrently by multiple builds or agents.

## EmmyLua

Use the installed EmmyLua editor integration or language server. Format every changed authored `.lua`/`.d.lua` using the built-in formatter or `textDocument/formatting`. Apply edits to the owning source files. Refresh composed projects for client edits. Keep server diagnostics rooted at `Server/`. Run full-workspace diagnostics with each project's own root and `.emmyrc.json`. Include errors, warnings and hints; keep all three at zero whenever reasonably possible.

Preserve authoritative native/schema types. Fix control flow and callers; a narrow suppression is appropriate only for a confirmed analyser limitation. If the language server, generated stubs or dependencies are unavailable, identify the missing prerequisite, complete independent checks and report diagnostics as unrun. Do not substitute a different formatter or claim a syntax check is full EmmyLua validation.

## Evidence from the running product

- Match the check to the failure. A build proves compilation. Use an actual invocation for a binding, a played scene for a gameplay change, and an extracted archive for a packaging change.
- For a reported visual, timing or sound issue, use the supplied reference and a comparable run where available. Inspect the relevant interval at playback speed, then examine nearby frames or audio around the first mismatch. Keep timestamps, frame indices and observed symptoms separate from explanations. Recheck the repaired interval and its neighbours.
- Use only media and tools available in the session. If playback, capture or a target platform is unavailable, verify what other evidence supports and state the remaining gap. Keep recordings and temporary harnesses outside tracked assets.

## Documentation site

Use the separate `gh-pages` worktree described in the [AGENTS documentation workflow](../../../AGENTS.md#documentation-workflow). After code verification, check the frontend with its lint, type-check and build commands; preview under `/Ludork/` and exercise affected version, language, navigation and embedded routes. The documentation commit hook rebuilds and stages generated output. Local preview and build checks do not establish GitHub Pages deployment. Keep documentation-only checks in that worktree; main-branch editor builds do not consume website sources.

## Completion

When a check fails, distinguish a product defect from an environment or probe failure. Fix the cause within scope and rerun the affected path. Reuse successful results for unchanged inputs, configurations and dependencies.

For authorized commits inspect both working tree and index in each affected worktree. Include intended new files and deletions. Run `.tools/Toolchain/ludork-check global-functions .` before business commits and verify any staged Server manifest against its tracked paths. Let the documentation hook include its generated outputs. Verify the resulting SHA, remaining changes and any unrun checks.
