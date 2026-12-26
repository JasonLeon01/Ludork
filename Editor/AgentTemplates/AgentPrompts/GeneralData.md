# General Data, variables and settings

> Add [field or variable] with [type and initial value] to [target]. Apply [values] to [members], retain existing overrides and verify [consumer].

1. List and read the target using `ludork_resource_list` and `ludork_resource_read`. Check whether the owner is a shared record in `General`, a project variable in `GameVariables` or a setting in `Configs`.
2. For General Data, inspect the ordered `params`, defaults, member IDs, declared events and per-member graphs. Check existing callers with `ludork_file_references` and `ludork_source_search`. Use `ludork_api_search` to resolve types and enum names.
3. Use `ludork_resource_create` where supported. Prepare `changes` using `ludork_resource_schema` for the section. For `Configs`, include the configuration key to see its editable settings. Retain all existing members and events outside the request. Omit generated graph code. Validate with `ludork_resource_validate` before `ludork_resource_edit`.
4. Read back a changed member and an unaffected member. Check for invalid defaults or enum selections and run `ludork_project_validate`. Let the editor save the Game Variable Lua pair. Follow [Build and debug](BuildAndDebug.md) to test the consumer.
5. For [Blueprint debugging](BuildAndDebug.md#blueprint-debugging) of a member ability, use `General/<type>/<member>` and the exact event name. Inspect the event data and its target when identifying the affected Actor. Expand the captured payload in the current pause and respect the selected instance filter.
