# Declarative UI

> In [window or reusable part], create [control hierarchy] aligned to [anchors] at [design size]. Preserve [existing names] and check behaviour at [target sizes].

1. Find the asset with `ludork_resource_list` and `ludork_resource_read`. Use `ludork_ui_controls` to check registry readiness, available controls, properties and child rules. Search the Controller with `ludork_source_search` for names that code depends on.
2. Use `ludork_resource_create` for a new `UI` asset. Keep node names unique within the asset. Put layout in child slots, static values in properties, and behaviour in the owning Lua Controller. A nested asset uses `Project:<key>` and must be exposed in its palette.
3. Preserve the full `root` subtree when replacing it. Keep unaffected timelines and referenced node names intact. Call `ludork_resource_validate` and resolve unknown controls, invalid slots or nesting cycles before `ludork_resource_edit`.
4. Read back the hierarchy and use [Export and Play](BuildAndDebug.md) to regenerate Views and check layout, focus, clipping and input. Distinguish validation from visual inspection if the running window is unavailable.
