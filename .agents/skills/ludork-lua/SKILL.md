---
name: ludork-lua
description: Edit or review Ludork client Lua, Standard globals, EmmyLua declarations, Script Mixins and gameplay templates. For server Lua use ludork-server.
---

# Ludork Lua

## Identify the Lua environment

For `Game/Server/lua/` and `GameTemplates/<name>/Server/lua/` use [ludork-server](../ludork-server/SKILL.md). Client class helpers, Standard extensions and the game stub tree are unavailable there. For a change spanning both ends of `Global.Net`, follow the networking contract and apply this skill only to the game side.

## Load the affected contract

Project source paths and commands are relative to the repository root. Documentation paths below are relative to `documents/trunk/docs/en_GB/` in the local `gh-pages` worktree. Follow the [AGENTS documentation workflow](../../../AGENTS.md#documentation-workflow) to locate the worktree and update its pages. For Lua/runtime changes, read `Getting Started/Ludork Lua Advanced.md` and `Lua and Blueprint Scripting/Lua Runtime and Modules.md`. These define native classes, containers, truth values, module boundaries and file ownership. Standard lives under `Game/Engine/Standard`; it is not an ordinary Lua library.

Read additional pages only for the affected behaviour:

- Script Mixins: `Lua and Blueprint Scripting/Script Mixins/Runtime Contract.md` and `Lua and Blueprint Scripting/Script Mixins/Metadata.md`.
- Shared actor behaviour lives in the relevant Engine or Global API page under `Lua and Blueprint Scripting/Global and Core Modules/`. Check the owning gameplay template before changing a shared class.
- For Magic Tower movement, combat or inventory read `Game Templates/Magic Tower/Actors Enemies Items and Equipment.md` and the affected type's API page. For STG read `Game Templates/Bullet Hell.md`.
- Attributes, abilities or Effects: `Lua and Blueprint Scripting/Global and Core Modules/Global APIs/Gameplay.md`. The ability system is native `GlobalCore`; do not recreate `Global.Gameplay` modules.
- General Data or saves: `Editor User Guide/General Data and Text Config.md` and `Lua and Blueprint Scripting/Default Gameplay/Runtime Data Configuration and Saves.md`.
- Blueprint Export, generated Lua, event execution or `_meta.lua`: [ludork-bindings](../ludork-bindings/SKILL.md). UI controllers/assets: [ludork-ui](../ludork-ui/SKILL.md).

## Implement against Native APIs

For native implementation changes, follow [ludork-native](../ludork-native/SKILL.md). Before adding a generic Lua helper, search the relevant declarations under `Game/Scripts/stub`: `Standard.d.lua`, `Engine.d.lua`, `GlobalCore.d.lua`, `GlobalFunctions.d.lua` and `LuaSF.d.lua`. Read matching signatures and implementations as needed; unrelated APIs need not be loaded. Reuse an API only when inputs, results, mutation, ordering, nil, equality and error semantics match. Domain-specific local functions remain appropriate. Add a missing reusable primitive once in the owning Native layer, with declarations, locale docs and focused verification.

For known bound value types that expose instance copying (such as LuaSF vectors, rectangles, colours and transforms), call `value:copy()` or `value:deepcopy()` directly. Use global `copy`/`deepcopy` for Lua tables and dynamic value graphs; their native protocol delegates bound values to the same LuaGlue copy entry points and preserves container aliases and cycles. Preserve documented identity/ownership policies for resource handles. Use `Class.isInstance` and `Class.isSubclass` directly, `bool` for ordinary truth tests, and explicit nil comparisons for absence/presence or protocol sentinels. Do not alias these checks, introduce `isinstance`, compare Lua `type` results or use `next` as an emptiness test. Use `math.type` only after a number check. Native `sf.*` values do not accept tuple/list/Pair adapters; `TypeAdapter` is unsupported.

## Keep implementation and declarations separate

- Define a plain class table and finalise it with `class(definition, ...)`. Editable/inheritable defaults, component fields and spawn defaults belong on that table. `init` owns constructor arguments and per-instance state; genuine static constants/caches remain shared. Direct Script Mixins initialise private state in lifecycle callbacks, not `init`.
- Instance methods use colon syntax and camelCase. Public module/static functions use PascalCase, public class constants use SCREAMING_SNAKE_CASE, and local helpers use camelCase. Keep private helpers local rather than exporting `_name`. Update callers and mirrored stubs with every public rename.
- Complete direct `require` calls in established order, then add a blank line before member aliases. Load root native modules in `Engine`, `GlobalCore`, `GlobalFunctions` order; use full paths for other modules. Lua Blueprint function libraries under `Scripts/GlobalFunctions` defer every `require`, including native modules, until a function needs it; no `require` executes at module scope. After splitting a module, require its direct dependencies and remove superseded aliases. Do not add directory `init.lua` aggregators, chain `require(...).Member`, or move cycle-breaking delayed loads out of their functions. Use injected `sf` directly.
- Do not alias `self` or a field/index chain rooted at `self`. Computed results, including method returns, may use locals.
- Pure-data enum modules under `Scripts/Enums` keep their EmmyLua enum annotations and API prose beside the constant table; do not create mirrored enum stubs. Native enum constants retain their native API value types through generated inline annotations.
- Pure constant modules and simple configuration tables may keep public annotations and API prose in their ordinary Scripts sources, without mirrored stubs or `---@meta`. Type-only declarations without runtime implementations stay in `Scripts/stub/**/*.d.lua`, use bare `---@meta` and need no runtime `require`. Add exact `workspace.moduleMap` entries for requireable source modules; preserve other stub mappings. Keep runtime values and authoritative type contracts unchanged.
- For other modules, keep public declarations and full existing API prose in mirrored `Scripts/stub/**/*.d.lua`; runtime files retain implementation annotations only. Requireable stubs declare their exact `---@meta Module.Path`; global-only stubs use bare `---@meta`. Stubs contain no `require` or runtime side effects. Use `@param`/`@return` forms, not backslash-prefixed Doxygen commands; preserve existing paragraphs and exact `sf.*` parameter types.
- Group implementation casts after a contiguous assignment block, before the first use requiring narrowing. Keep a cast earlier when a later initializer depends on it or after a real nil/instance check. Field types belong on the stub class, not each `self.field` assignment. Follow EmmyLua layout; Lua `if` bodies start on a new line after `then`.

## Preserve runtime boundaries

- Follow the [Blueprint compilation contract](../ludork-bindings/SKILL.md#blueprint-compilation). `ClassDict:getData` and `Global.Data.GetClassData` expose the shared definition. Changing that table does not rebuild a class. Export changed definitions and restart the VM. Keep compatible handwritten Mixin methods reloadable through `$r`.
- `Global.Data.GetCommonFunction(name)` returns a callable. Nested calls share the caller's owner and locals. Preserve parent argument fallback, event re-entry guards and cancellation across Lua callbacks. Keep `GlobalFunctions.NodeGraph.initLatent()` in the startup path for asynchronous updates.
- Use injected `PLATFORM` for platform logic, never path separators or environment heuristics. Do not add pickle readers/writers, pickle-only APIs or JSON substitutes under pickle names; saves use the documented Ludork format.
- Log through `Global.Utils.Logging`, with default `INFO` and `LEVEL:message` format. Use DEBUG for detail, INFO for stages/timings, WARNING for recoverable problems and ERROR for unrecoverable failures. Logging does not raise. Avoid routine tick/render/input/Actor-lifecycle/node logs and direct `print`/`io.stderr` calls.
- Required resource, data and type failures propagate to the host. Do not use `pcall`/`xpcall` just to log, swallow errors or continue with defaults. A protected probe is appropriate only when an exception is an intended protocol branch and no explicit state/type/result API covers it; stable APIs need no function-existence probes.
- Gameplay changes must preserve finite Base/Current values, integer attributes, side-effect-free previews and validation of required Effects before committing combat or settlement. General Data member functions run synchronously on explicit ability activation. The owner is `GameplayEventData`. Use its `target` for the affected Actor. Reject Latent nodes and return `NoGraph` for a missing implementation. Restore persistent abilities/Effects after batched Base restoration without replaying member events.

Finish with the affected checks in [ludork-verify](../ludork-verify/SKILL.md), including EmmyLua formatting and full-workspace diagnostics. Keep authoritative types exact; use a cast after a real runtime check or a narrow suppression only for a confirmed analyser limitation. Templates retain authored and native binding declarations. Export recreates UI and General Data declarations from the saved project inputs. Packaging removes the entire stub tree and compilation excludes `.d.lua`.
