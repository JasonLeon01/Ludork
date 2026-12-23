# Maps, worlds and Actors

> On [map] paint [tile pattern] on [layer], then place [Actor Blueprint] at [cell]. Keep [protected region] unchanged and verify the route to [destination].

1. Locate the map, tileset and Blueprint with `ludork_resource_list`. Read each with `ludork_resource_read`. Check dimensions, layer order, tileset assignment, passability and occupied cells. Use `ludork_resource_create` for a new map.
2. Use `ludork_map_layers` for layer edits. Removing a layer also removes its tiles and Actors. Use `ludork_map_paint` with the map key, visible layer and a batch of zero-based cells. Each cell needs a `tile` index or an `autoTile` key. Omitting both erases that cell. Use `ludork_map_actors` for Actor edits and record the returned tags. Pass the current project revision each time.
3. For a composite world, verify child ownership and placement with `ludork_resource_read`. Use `ludork_world_place` for placement changes and target the child map for tile edits. Check boundaries and neighbouring placements.
4. Read the affected area again. Verify tile and Actor changes, including the protected region. If validation reports an overlap or missing tileset, inspect the conflicting position or assignment before retrying. Use `ludork_project_validate` and [Play](BuildAndDebug.md) to check navigation when authorised.

For a complete rectangle use `ludork_map_replace_region` with the current revision, visible terrain and Actor layers, expected tileset, bounds, region-sized tile rows and map-absolute Actor placements. This clears AutoTiles and replaces every Actor in that region on the target Actor layer, including tags and overrides. Inspect the affected Actors before applying. Review all pending changes separately before saving.

With permission for `Ludork.OfficialRandomMap`, refresh discovery after connecting and look for the plug-in's `ai_preview` (run) and `ai_apply` (edit) tools. The user configures Python and model downloads in the plug-in window. Supply region-relative stair or portal positions, or omit them for random selection. Use a save file name only from the project's save directory. Poll `ludork_task_status`, review the proposed replacement and removed Actor count, then use the returned preview ID and current revision to apply. A changed project requires a fresh preview.
