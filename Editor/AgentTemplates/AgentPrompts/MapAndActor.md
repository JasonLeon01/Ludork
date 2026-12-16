# Maps, worlds and Actors

> On [map] paint [tile pattern] on [layer], then place [Actor Blueprint] at [cell]. Keep [protected region] unchanged and verify the route to [destination].

1. Locate the map, tileset and Blueprint with `ludork_resource_list`. Read each with `ludork_resource_read`. Check dimensions, layer order, tileset assignment, passability and occupied cells. Use `ludork_resource_create` for a new map.
2. Use `ludork_map_layers` for layer edits. Removing a layer also removes its tiles and Actors. Use `ludork_map_paint` with the map key, visible layer and a batch of zero-based cells. Each cell needs a `tile` index or an `autoTile` key. Omitting both erases that cell. Use `ludork_map_actors` for Actor edits and record the returned tags. Pass the current project revision each time.
3. For a composite world, verify child ownership and placement with `ludork_resource_read`. Use `ludork_world_place` for placement changes and target the child map for tile edits. Check boundaries and neighbouring placements.
4. Read the affected area again. Verify tile and Actor changes, including the protected region. If validation reports an overlap or missing tileset, inspect the conflicting position or assignment before retrying. Use `ludork_project_validate` and [Play](BuildAndDebug.md) to check navigation when authorised.
