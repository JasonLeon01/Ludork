# Ludork

Ludork is a 2D RPG engine with an Avalonia/.NET 9 editor, a native C++ runtime, Lua gameplay and an optional Node.js project server.

## Working agreement

- Start with the requested outcome and the existing implementation. For a bug or performance report, check the current revision and reproduce the relevant behaviour where practical. Distinguish measured problems from hypotheses, especially after earlier fixes.
- Make routine reversible decisions from the repository. Ask only about missing information that materially changes the result or needs authorization. Continue independent work while waiting. Reconsider assumptions when evidence changes.
- Preserve staged, unstaged and untracked work. Leave task edits unstaged unless the user authorizes staging or a commit. Do not unstage, discard, reset or publish without explicit authorization. A local commit does not authorize a push.
- Prefer the simplest design that satisfies the contract. Replace superseded APIs, paths and data shapes directly. Add compatibility readers, migrations, fallbacks or aliases only when the task or documented contract requires them.
- Change first-party sources and build wiring. Regenerate outputs through their owners. Never hand-edit ignored third-party, generated, build or session files, patch or overlay third-party code, or force-add ignored paths.
- Keep probes outside the repository where practical. Remove task-created test code and scaffolding after verification. Preserve existing tests, Game assets and other people's artifacts.

## Repository map and task context

Identify the owner before editing. Read the applicable skills below, including when starting from the root. Combine them only where the change crosses those boundaries. Read the matching English documentation for behaviour in [documentation scope](#documentation-workflow). User instructions take precedence over skill guidance, subject to system and developer instructions.

| Work | Start here |
|---|---|
| Editor and plug-ins | `Editor/{Views,ViewModels,Models,Controls,Services}/`, `Plugins/`, `Ludork.csproj` |
| AI automation, MCP tools, project agent guides or client setup | [ludork-mcp](.agents/skills/ludork-mcp/SKILL.md) · `Editor/Services/Mcp/`, `Editor/AgentTemplates/` |
| C++ runtime, host, platform code and source layout | [ludork-native](.agents/skills/ludork-native/SKILL.md) · `Game/Application/`, `Game/Engine/{Runtime,Standard,Source}/` |
| Client Lua, Standard globals, Script Mixins or Default Gameplay | [ludork-lua](.agents/skills/ludork-lua/SKILL.md) · owning template's `Scripts/`, `Scripts/stub/`, `Data/` |
| Core bindings, bindgen or Blueprint metadata | [ludork-bindings](.agents/skills/ludork-bindings/SKILL.md) · annotated declarations, handwritten `*_meta.lua` and `Toolchain/core_bindgen/` |
| Blueprints, Script Mixin classes, Common Functions or General Data member graphs | [ludork-bindings](.agents/skills/ludork-bindings/SKILL.md#blueprint-compilation) · `Editor/Services/BlueprintLuaCompiler/`, `Game/Scripts/Global/Blueprint.lua` and `Game/Engine/Runtime/src/Blueprint/` |
| Avalonia inputs, game UI assets and icons, Controllers or native UI adapters | [ludork-ui](.agents/skills/ludork-ui/SKILL.md) · `Editor/Views/Utils/EditorInputs.cs`, owning template's `Data/UI/` |
| Project server, server Lua, game networking or server packaging | [ludork-server](.agents/skills/ludork-server/SKILL.md) · [Game/Server/README.md](Game/Server/README.md), `Game/Server/`, `Game/Engine/Source/Global/`, `Game/Scripts/Global/Net*` |
| Create, edit, pack or validate transparent 2D effects | [create-2d-vfx-animation](.agents/skills/create-2d-vfx-animation/SKILL.md) |
| Choosing or running checks, generators, builds, packages or CI | [ludork-verify](.agents/skills/ludork-verify/SKILL.md) · `Toolchain/`, [tools/README.md](tools/README.md) |

## MCP and project agent guides

- When adding, changing or removing an editor or engine development capability, check the corresponding AI workflow using [ludork-mcp](.agents/skills/ludork-mcp/SKILL.md). Update the tool, input schema, permissions, validation, affected project prompts and public documentation in the same change. Record why a purely visual or otherwise unsuitable operation has no MCP equivalent.
- Register each managed resource section and project operation in the MCP catalogue. Keep discovery, invocation and permission checks consistent. Use the editor's live project services, history, reference checks and operation locks. Never bypass them by editing files directly or exposing a general command interpreter.
- Exercise both the UI and the compiled MCP entry point. Keep project installation optional and disabled by default. The game developer's `AGENTS.md` comes from `Editor/AgentTemplates/`, separate from these engine maintenance rules.

## Blueprint and material changes

- Edit the graph, class fields, Mixin source or declaring metadata. Run project **Export** to regenerate `compiledContent` and keep it with the owning JSON in version control. Never hand-edit these chunks. Development projects store `lua` and `meta` as arrays of source lines. Join the lines with LF (`\n`). Only package staging may convert each array to a single Base64 bytecode string. Both fields must use the same representation.
- Use the project PreviewHost for material previews and Export. Export owns the material `compiledContent` with GLSL line arrays, uniform bindings and analysis data, including the built-in program in `Data/DefaultMaterial.json`. The game loads these programs and performs platform shader compilation without rebuilding GLSL from nodes. Map materials belong to tiles and autotiles.
- Only strip graph and layout data in player package staging. Preserve existing type, version, class, parameter and rendering fields and embedded outputs. Embedded GLSL follows Data encryption.
- When opening a C++ Source project with current build files and a successful export record, repair missing or damaged embedded output with Export alone only if saved inputs and dependencies still match. Leave source edits for manual Export.
- Keep the original definitions in development projects and editable templates for editing and inspection. The game executes generated Lua directly. Do not introduce a runtime graph interpreter or fall back to saved nodes and links when generated content is missing or invalid.

## Game templates

- Keep `Game/` runnable with Init, title commands, settings, save/load and a fullscreen `SceneMap` with one stationary Player. Empty gameplay databases and zero tilesets are valid. Tower movement, combat, HUD, menus, dialogue, data and assets belong to `GameTemplates/MOTA/`. Extend the shared scene and keep gameplay-specific Blueprint nodes in separate modules.
- Build Standalone and C++ Source with and without FFmpeg from `Game/`. New Project defaults to `EMPTY`. Apply only the selected `GameTemplates/<name>/` over the base. Each template owns its client scripts, shared Lua modules and server logic. Matching paths replace whole files, including JSON maps. The horizontal selector displays 96×96 PNGs from `Editor/Assets/GameTemplates/` above names localized by filename stem. Development packages bundle gameplay directories. Missing templates come from the matching release, one cross-platform archive per template.
- Edit the owning sources. Refresh ignored `.GameTemplatesLocal/` Source projects using [create_game_templates_local.py](tools/create_game_templates_local.py). Export and verify each affected composed project. Review local changes before using `--write-back <name>` to return intended edits and regenerated Blueprint and material JSON to their owners. Write back shared changes through `Empty` first to avoid unintended overlay copies. Keep this script outside the packaged Toolchain.
- Track `Game/Scripts/Entry.lua.in` and keep generated `Entry.lua` local. Use `LudorkSample` for the base, `LudorkSample_<UPPERCASE_TEMPLATE_KEY>` for composed projects and the user's application name for New Project. Keep settings and saves isolated.
- Both C++ Source templates include the editable sources from `Game/Server/`. After copying or extracting the base, remove `Server/` from the new project's staging directory unless **Include Server** is selected. Apply `Server/lua/` overlays only when selected. Exclude `Server/` from Standalone templates, Standalone conversions and player packages.
- Local samples enable FFmpeg and their own server by default. Refresh keeps the editor's **Run Local Server** choice. Track `Game/Server/lua/Common` as a directory symlink to `../../Scripts/Common`. Preserve the relative link in both C++ Source templates, their archives, local samples and projects that include the server. Empty tracks only `.gitkeep` in `Scripts/Common/`. Keep shared Lua portable and free of secrets. Write back authored sources only and copy shared Lua files into deployment packages.
- Keep save writers, readers and declarations on the current schema. Migrate affected development saves once when that schema changes.

## Documentation workflow

- Cover externally visible editor use, installation, project workflows, public plug-in APIs, Game development/runtime behaviour and the optional server. For mixed changes document only public behaviour. Pure editor internals require no documentation reading, writing, site build or documentation commit.
- Locate `gh-pages` with `git worktree list --porcelain`. Read its `AGENTS.md`, applicable nested instructions and the relevant Markdown directly under `documents/trunk/docs/en_GB/`. Check affected Default Gameplay and API pages for Game changes. For read-only access without a checkout, use `git ls-tree -r --name-only gh-pages -- documents/trunk/docs` and `git show "gh-pages:documents/trunk/docs/<path>"`.
- When editing requires another checkout, create it with the Codex worktree tool from the existing ref, then run `git switch gh-pages` there. Fetch remote-only history and create the local tracking branch there. Use an orphan only for the first documentation migration without local or remote history. Retain the worktree. Never switch or stash the business checkout for site work.
- After verifying code, update English first, then every affected locale, including `zh_CN` and `fr_FR`. Keep source Markdown in `documents/trunk/docs/`, raw images in `documents/trunk/images-raw/` and generated WebP in `documents/trunk/images/`. Do not create a business-branch `docs/`.
- Leave numbered snapshots frozen. Read one only for work on that release. `build_docs_release` creates them. Formal builds use the first two components of `EDITOR_VERSION` from `versions.conf`, development builds use `trunk`.
- Follow the site's `README.md` for dependencies, `.githooks`, checks and preview. For authorized commits, review pages and site, stage only intended inputs and let the pre-commit hook build and include outputs. Never hand-edit search indexes or generated site files. Isolate unrelated dirty inputs without bypassing the hook or folding them into the commit. Report the worktree path and any authorized commit SHA.

## Documentation authoring

- Assume introductory C knowledge and no Lua, OOP or Ludork experience. Explain relevant engine concepts and language differences. Omit general programming lessons, obvious UI steps and generic advice.
- Search trunk first. Keep one complete explanation in the owning section, updating obsolete text in place. Elsewhere retain task-specific details and a direct section link. Prefer existing sections. Add a heading or page only for a distinct topic.
- Preserve parameters, defaults, return values, ordering, ownership, errors, platform restrictions and data-loss risks. Resolve contradictions against source. Use natural terminology in each locale. Each minimal example should demonstrate a different mechanism.
- Describe settled usage. Omit implementation history, task reports, agent instructions, repeated templates, redundant captions and closing link lists. Unless requested, omit testing sections, checklists and follow-up tests. Keep product behaviour such as input validation, hit testing and local server configuration.
- Check overlapping pages for duplication and lost detail, then verify locale parity, links and images, especially after moves or deletions.

## Project server

- Use Node.js 24+ and npm with the committed lockfile. Keep `Game/Server/lua/Main.lua` limited to `require("Framework.Net")` with zero remote modules. Use `Game/Server/.emmyrc.json` and `Game/Server/lua/stub/` without client engine globals.
- Project Lua verifies players. Only a main VM RPC may bind the current connection after verification. Remote modules require a bound account unless they declare `AllowAnonymous = true`. VM resets retain identity. Disconnection clears it. Keep storage server-only.
- Preserve binary game values through clients, IPC, Wasmoon and storage. Separate `CallAsync` from unacknowledged `Send`. Never replay calls automatically.
- Use one instance per local SSD data directory. Preserve project isolation, atomic batches, immediate group commit, sync before acknowledgement and durable checkpoints before reclamation. Refuse unknown or damaged layouts. Never migrate or erase existing data implicitly.
- Local Play uses loopback. Keep credentials out of source, logs and `Main.proj`. Use an isolated server copy for tests. See [ludork-server](.agents/skills/ludork-server/SKILL.md) for implementation and verification boundaries.

## Editing conventions

- Apply both HarmonyOS API 22 toolchain restrictions to all first-party C++, including desktop-only targets such as PreviewHost, even in C++20 mode:
  - Do not use `std::ranges` algorithms. Pass iterator pairs to `<algorithm>` with explicit predicates or comparators instead of member projections.
  - Do not capture structured binding names directly in lambdas, explicitly or implicitly. For `const auto& [name, value]`, use an init-capture (`[&fieldName = name]` for a synchronous lookup, or `[fieldName = name]` when the lambda needs its own copy).
- Include direct C++ dependencies in the owning layer. Keep public headers independent of private headers and child implementations independent of parent-private headers. Standard `ClassRuntime` allows same-layer and downward dependencies in the order `Class → Composite → Instance → Native → Detail`. Handwritten Core code uses Runtime interfaces without direct or transitive Lua, LuaSF or LuaGlue dependencies.
- Keep the VM execution scope active from pushing a Lua reference through restoring the stack. Check peak additional slots, use absolute indices across pushes and restore the entry top on failure. Protect Lua C operations that can allocate or raise errors so a Lua error cannot skip C++ destructors. Translate C++ exceptions at Lua callback boundaries.
- Give each independent business class, component class or bound type its own class-named C#/C++ file or Lua module. Preserve partial layouts. Include or require direct dependencies after splitting. Keep data and interface collections, host-private helpers and genuine utilities together where appropriate. Judge utilities by responsibility. Follow the native, Lua and UI skills for owner-specific exceptions and generated boundaries.
- In editor C#, use explicit types unless excessively long. Do not add comments, docstrings or unnecessary `try/catch`. Prefer context menus for object actions in lists, trees and node canvases. Target the clicked object and retain shortcuts. Primary actions and dialog confirmation/cancellation are exempt.
- For independent file I/O use `min(batch size, logical processors available to the process)` workers. Apply the same processor limit to outstanding on-demand requests. In C# use [EditorValidationBatch](Editor/Services/EditorValidationBatch.cs). Preserve ordering for shared streams, dependencies, commits and rollbacks.
- Format each changed first-party C++ source/header with `Game/.clang-format`. Format authored Lua and stubs with EmmyLua and run full-workspace diagnostics. Keep types exact. No module-scope `require` in Blueprint function libraries under `Scripts/GlobalFunctions`. Run the GlobalFunctions check before commits and in PR validation.

## Execution and completion

- For work spanning layers, agree on the observable contract first. Trace a representative operation from its caller through the owner to the result and failure path. Check consumers, generated outputs, packaging and docs that actually depend on the change.
- Batch independent reads. When available and permitted, use subagents for useful independent investigation, implementation or review. Give each a bounded question or disjoint write scope, shared interface and expected evidence. Keep overlapping edits and shared builds sequential. The lead integrates and verifies the combined result. Pass later decisions to affected agents and check that their work still matches the current request. Small changes need no delegation or formal plan.
- For long tasks, track decisions, changed inputs, running checks and outstanding risks. After interruption, inspect the live diff, processes and outputs before resuming. Reuse valid evidence. If a check fails, investigate the cause and retry the affected path. Finish independent work while a blocker remains.
- Follow [ludork-verify](.agents/skills/ludork-verify/SKILL.md). Review the final diff including new files for scope, stale references and temporary probes. Report the outcome, checks actually run and remaining limitations concisely in the user's language. If a repository rule blocks progress, identify the file and rule.
