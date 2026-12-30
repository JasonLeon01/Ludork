# Blueprint and Common Function editing

> When [event] fires in [Blueprint or Common Function], make [condition] trigger [action]. Preserve the existing fallback behaviour. Verify both paths.

1. Find the target with `ludork_resource_list` and read it with `ludork_resource_read`. Inspect the parent, inherited events, declared attributes and current links. For a new class, choose an available parent before calling `ludork_resource_create`.
2. Check `ludork_api_search` for exact node identifiers, execution pins, argument types, defaults and ordered results. For Script Mixins, locate the Lua implementation with `ludork_source_search`. A Mixin runs its script, so editing a saved event graph cannot change its behaviour.
3. In `Blueprints`, preserve `attrDefs`, `attrs` and unaffected parts of `graph`. In `CommonFunctions`, preserve `nodeGraph` and `startNodes`. Check each new link against the correct event and pin. Leave generated `compiledContent` out of the proposal.
4. Pass the candidate changes to `ludork_resource_validate`. Resolve unknown nodes or mismatched pin types before calling `ludork_resource_edit` with the latest revision. Read back the changed graph.
5. Follow [Build and debug](BuildAndDebug.md) for an authorised save, Export and Play. Test the trigger with the condition both true and false. Trace compiler diagnostics to the indicated resource, graph and node.
6. For [Blueprint debugging](BuildAndDebug.md#blueprint-debugging), use `Blueprints/<key>` or `CommonFunctions/<key>`. Choose the graph that declares the executed event, including its parent when appropriate. Watch pure data outputs on the consuming execution node. A non-pure node may execute to supply an input even without an incoming execution link. For input or pure-node errors, enable break on error before triggering the event.

## Actor components

Read `ludork_resource_schema` for the Blueprint key to check available types, unique components, members and inherited declarations. Keep local components in the ordered `components` array. Each item has a case-sensitive `name`, qualified `type` and member object `attrs`. Preserve all existing items when appending or editing. Set only changed inherited members under `componentOverrides[componentName]`. Use `actor:findComponentByName(name)` at runtime and check the result before changing a public member. The game cannot change the component list.

Keep every existing component name and type paired in `ludork_resource_edit`. Use `ludork_blueprint_component_rename` to update descendant and map overrides together. Check scripts that use the old name. Before deleting, call `ludork_blueprint_component_delete_preview` with `key`, `name` and the current `revision`, show the affected references and obtain confirmation. Pass the same key, name, revision and single-use confirmation to `ludork_blueprint_component_delete` on that connection within two minutes. Undo on the declaring Blueprint restores the removed overrides.

For a group of sprites from one atlas, add one named `Engine.InstancedSpriteComponent` to `components` and populate its `attrs` with a shared `texture`, optional `material` and `materialParameters`, and an ordered `instances` array. Check `ludork_resource_schema` for the field formats. A tree at local pixel (96, 32) using a 32 × 64 frame could be `{"position":[96,32],"textureRect":[[0,0,32,64]]}`. Preserve every entry when replacing the array. Look up `Engine.InstancedSpriteComponent` with `ludork_api_search` to read preset IDs or update many instances at once. Keep IDs local to the live component.

In a Blueprint graph, give `Engine.Actor.findComponentByName` the exact name of the group and connect its `component` output to the `value` input of `Cast.Engine.InstancedSpriteComponent`. Connect `result` to both `IsValidValue` and the `self` input of `Engine.InstancedSpriteComponent.addInstance`. Use `IF` to run the method only when the check succeeds. Recheck the lookup name after a component rename.

Use `ludork_api_search` to find the exact `Cast.` node for a native class, Lua class or project Blueprint. Use the full target path, such as `Cast.Data.Blueprints.Actors.BP_Tree`. Cast is pure. It returns the original object for the requested class or a subclass, and `nil` for a missing or incompatible value.
