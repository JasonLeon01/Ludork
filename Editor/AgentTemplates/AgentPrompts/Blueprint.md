# Blueprint and Common Function editing

> When [event] fires in [Blueprint or Common Function], make [condition] trigger [action]. Preserve the existing fallback behaviour. Verify both paths.

1. Find the target with `ludork_resource_list` and read it with `ludork_resource_read`. Inspect the parent, inherited events, declared attributes and current links. For a new class, choose an available parent before calling `ludork_resource_create`.
2. Check `ludork_api_search` for exact node identifiers, execution pins, argument types, defaults and ordered results. For Script Mixins, locate the Lua implementation with `ludork_source_search`. A Mixin runs its script, so editing a saved event graph cannot change its behaviour.
3. In `Blueprints`, preserve `attrDefs`, `attrs` and unaffected parts of `graph`. In `CommonFunctions`, preserve `nodeGraph` and `startNodes`. Check each new link against the correct event and pin. Leave generated `compiledContent` out of the proposal.
4. Pass the candidate changes to `ludork_resource_validate`. Resolve unknown nodes or mismatched pin types before calling `ludork_resource_edit` with the latest revision. Read back the changed graph.
5. Follow [Build and debug](BuildAndDebug.md) for an authorised save, Export and Play. Test the trigger with the condition both true and false. Trace compiler diagnostics to the indicated resource, graph and node.
6. For [Blueprint debugging](BuildAndDebug.md#blueprint-debugging), use `Blueprints/<key>` or `CommonFunctions/<key>`. Choose the graph that declares the executed event, including its parent when appropriate. Watch pure data outputs on the consuming execution node. A non-pure node may execute to supply an input even without an incoming execution link. For input or pure-node errors, enable break on error before triggering the event.

For a group of sprites from one atlas, set `attrs.instancedSpriteComp` with a shared `texture`, optional `material` and `materialParameters`, and an ordered `instances` array. Check `ludork_resource_schema` for the field formats. A tree at local pixel (96, 32) using a 32 × 64 frame could be `{"position":[96,32],"textureRect":[[0,0,32,64]]}`. Preserve every entry when replacing the array. Look up `Engine.InstancedSpriteComponent` with `ludork_api_search` to read preset IDs or update many instances at once. Keep IDs local to the live component.
