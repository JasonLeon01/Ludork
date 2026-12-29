---
name: ludork-ui
description: Edit Ludork Avalonia form inputs, declarative game UI, Controllers, UI assets and icons, or native UI adapters. The Server management website uses ludork-server.
---

# Ludork UI

Choose the relevant section; an editor form change does not need the declarative runtime documentation. Documentation paths below are relative to `documents/trunk/docs/en_GB/` in the local `gh-pages` worktree. Follow the [AGENTS documentation workflow](../../../AGENTS.md#documentation-workflow) to locate the worktree and update its pages.

## Editor form inputs

Use [Editor/Views/Utils/EditorInputs.cs](../../../Editor/Views/Utils/EditorInputs.cs) as the styling source of truth, matching Map Edit:

| Control | Factory or application API |
|---|---|
| Editable text | `CreateEditableTextBox()` / `ApplyEditable(textBox)` |
| Numeric input | `CreateNumericUpDown(...)` / `ApplyEditable(numeric)` |
| Browse-selected path or read-only display input | `CreateReadOnlyTextBox()` / `ApplyReadOnly(textBox)` |

Call these on `EditorInputs`; do not recreate their colours, borders, padding or focus behaviour. Read-only inputs must remain non-focusable, outside the tab order and free of an editable caret. Pure multiline display such as Markdown code blocks is exempt. Colour-picker numeric inputs may use `stretch: false` with a dedicated width.

## Game images

In the owning template, keep item and equipment icons in `Assets/Icons` and static system images, including HUD utility icons, in `Assets/System`. Use the icons declared by General Data for item and equipment actions. Reference the same system image path from both declarative assets and Controllers instead of duplicating it under Icons.

## Declarative assets and controllers

Read `Lua and Blueprint Scripting/Declarative UI/Authoring Workflow.md` and the affected section in `Lua and Blueprint Scripting/Declarative UI/Asset Schema and Control Registry.md` or `Lua and Blueprint Scripting/Declarative UI/Runtime Contract.md` before editing. For native adapters, read `Native C++ Development/Native UI Adapters.md`.

- Complete UIs live directly under `Data/UI`; internal parts belong in `Parts/<LargeUiName>` and shared parts in `Parts/Shared`. `Scripts/Internal/UI` and `Scripts/stub/Internal/UI` are fully generated asset mirrors; `Scripts/stub/Internal/UIWindows` contains generated public window declarations. Never hand-edit these outputs. Editor Export owns their generation alongside Export plug-in hooks; ordinary Save, Construct, direct run/pack and template creation do not generate them. The three generated directories are ignored and excluded from templates. `ui-assets generate` explicitly generates UI files only and does not publish the complete editor Export record. Handwritten foundations and genuine shared UI helpers belong in `Internal.UIBase`; window business Controllers are private classes in their owning window module; independent row and Scene Controllers retain their own modules. Do not organise by control shape.
- The sole asset identity is its extensionless path relative to `Data/UI`, with `/` separators. Nested references use `Project:<relative path>`. Do not add `assetId`, a UI Catalog or old-path aliases.
- When moving an asset, preserve asset-local unique node names, `palette.exposed` and `palette.category`. Update nested references in managed JSON and handwritten `require` paths or references to renamed nodes, then run `ludork-toolchain assets ui-assets generate <project>`. `Ui.DefineWindow(ViewClass, definition, nativeBase?)` and `Ui.Define(ViewClass, definition, base?)` derive the key from the generated View; its `controls` and `assets` fields supply typed references without handwritten lookup lists or type casts. Use `--check` to verify generation without writing; generation requires no Preview registry.
- Generated `View.new()` creates the complete UI tree without a Controller: `controls` holds native controls, `assets` holds recursively constructed child Views, and `instance` exposes the native asset instance. Mount or attach the View explicitly. Use `Ui.Define` for independent row or Scene Controllers, binding an existing matching View with `Controller.new(model, ui)`. Reuse `self.ui.assets.Name` for child behaviour instead of wrapping its native instance again. Pure display may use the generated View directly; Controller discovery is unnecessary.
- A window module contains a local private Controller and returns `Ui.DefineWindow(ViewClass, Controller, nativeBase?)`, defaulting to `Engine.Canvas`. The framework creates the host and complete View, binds them and attaches the root before optional business `init(...)`; `self.ui`, `self.view`, `self.root` and `self.host` are already usable. It then prepares the Controller, calls optional `ready` and applies the initial hidden state. An empty Controller displays the original template. Use `windowOptions` for initial host behaviour, `Window.new(...businessArgs):mount(uiManager)` to register a root, and `self:createChild(name, ChildWindow, ...businessArgs)` to bind an existing authored child View. Do not repeat native constructors, static rectangles, `addChild` or child disposal lists in business Controllers.
- Keep business state on the private Controller and use public host methods for native state. Write instance methods in `camelCase` and static helpers in `PascalCase`; the factory supplies public UI entry points. Maintain only the Controller type and methods in the matching window stub with bare `---@meta`; `ui-assets generate` derives public UI declarations under `stub/Internal/UIWindows`. A name such as `Source.Windows.WindowItem.Controller` is a private type, not a requireable module or public field. UI, Controller and generated View stay separate objects.
- Use `self:watch(target, field, Controller.method, immediate?)` for native field observations tied to Controller lifetime. It defaults to an immediate `(self, currentValue, Class.MISSING)` call and then receives `(self, newValue, oldValue)` on changes; the returned stop function cancels that subscription. Reuse native equality and nil-assignment rules, and do not implement recursive reactive proxies. Use `bindCallback` for native UI events and explicit refresh events for larger model changes.
- Keep static hierarchy, row kinds and layout in JSON, and reuse its generated instances. For model-dependent rows, use `self:createCollection(container, RowControllerClass)`, then `add(model, logicalSize?)`, `items`, `clear()` and `layout()`; do not maintain duplicate row construction or disposal lists. Views own their static children, bound Controller and dynamic collections. Dispose the owning window, View or Controller at the end of its lifetime. View disposal automatically clears native callbacks on generated controls; custom Controller disposal only releases resources or callbacks outside the owned View tree before inherited disposal.
- Keep JSON declarative. Controllers own callbacks, dynamic text and model access; native controls own rendering and primitive interaction. Apply [ludork-lua](../ludork-lua/SKILL.md) to Lua edits and [ludork-bindings](../ludork-bindings/SKILL.md) to binding changes.

## Inspect the interaction

Run the applicable [verification checks](../ludork-verify/SKILL.md). Compare the actual editor or running scene with the requested behaviour at the relevant size, locale and input mode. Exercise focus, hit testing or nested View ownership where affected. For a failure visible only during a transition, inspect the sequence from the triggering input through the final frame. Recheck the same interaction after the fix.
