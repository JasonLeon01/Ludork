# Official Random Map

Right-click an existing map and choose **Random Map Designer**. The **Lattice** and **Rooms** layouts generate terrain on one layer. **AI Map Generation** (Beta) uses MapML on your computer to preview a Magic Tower region with walls, enemies, doors and pickups before saving it. To populate an existing layout without changing the terrain, use [Mota Map Fill](<Mota Map Fill.md>).

## Requirements

- Install [Official release plug-ins](<../Installing and Managing Plug-ins.md#official-release-plug-ins>) and confirm Official Random Map reports **Loaded**.
- Open a project with at least one map, layer and valid tileset.
- Save any unsaved edits in the target map, or accept that a successful plug-in write includes them in its direct save of that map.

## Registration contract

`OfficialRandomMapPlugin` registers one `PluginMapContextMenuCommand` shown when right-clicking a map item. Its handler receives `PluginMapContextMenuContext`, casts `UserInterface` to `IAvaloniaPluginUserInterface` and opens `RandomMapWindow` with the host-supplied owner window. It uses `IMapEditorHost` for map snapshots, Blueprint previews, project evaluation and revision-checked saves.

## Generate terrain only

1. Open **Random Map Designer**. The terrain tools work without Python or downloaded models.
2. Choose the target map and layer (read from immutable `PluginMapSnapshot` and `PluginTilesetSnapshot` objects).
3. Pick a wall tile. The preview defaults to the full map; select **Select region** and drag between two cells for a rectangle (both endpoints inclusive, clamped to map bounds, zero-based origin), or select **Full map** to reset.
4. Select **Next**, choose a layout mode and target wall density, and optionally switch to **Place markers** to toggle required open cells inside the region. Markers are temporary and never saved; shrinking the region drops markers outside it, switching layers preserves the region and markers, and switching maps resets to the full map.
5. Select **Generate and Save** to overwrite Tiles and clear AutoTiles inside the selected rectangle on that layer. Cells outside the rectangle, other layers and all Actors stay unchanged; local generation does not inspect or connect to terrain outside the rectangle.
6. Inspect the result (reported density covers the selected region). Select **Generate Again** to roll another layout for the same region. Controls lock with a status animation while generating; a revision conflict reloads the map and resets the workflow.

## AI Map Generation (Beta)

Choose the AI button above the map list to switch modes in the same window. The project must support the [Magic Tower](<../../Game Templates/Magic Tower/Overview.md>) player, combat and Actor Blueprints. The plug-in runs the project's game executable locally to evaluate Actors. Save changes to Blueprints, scripts and other non-map data first. C++ Source projects also need an up-to-date **Construct**.

### Set up local generation

The first-use notice explains the requirements. Open **?** to read it again. Installing packages and downloading models each need separate approval.

- **Python.** Select a local interpreter if automatic detection fails. The plug-in checks that PyTorch (`torch`) and NumPy (`numpy`) can run inference on the CPU. There is no fixed Python version or GPU requirement. If packages are missing, you can approve a separate virtual environment in the plug-in's data directory. This downloads packages without changing the selected Python installation. Alternatively, select an environment that already has the dependencies. Generation uses up to four CPU threads for 11 × 11 maps and six for 13 × 13 maps, respecting lower PyTorch limits.
- **Models.** Each time you enter AI mode, the plug-in checks [Ludork MapML on Hugging Face](https://huggingface.co/JasonLeon/Ludork-MapML) for the highest numeric patch in the `v0.1.x` series, starting at `v0.1.0`. For example, `v0.1.10` takes precedence over `v0.1.9`. After approval it downloads all four sets of weights from the same revision, verifies their SHA-256 checksums and tests each model before switching versions. Weights without layout style statistics fail verification.
- **Offline use.** The active version appears in the window. The previous version stays available if you skip the update or if the check, download or verification fails. With a working interpreter and a verified cache you can generate offline. Without both, retry setup or return to the terrain tools. The [plug-in data directory](<../Installing and Managing Plug-ins.md#data-and-uninstall>) keeps the interpreter choice, first-use setting and model cache separate for each installation scope.

### Choose a region and entrances

Select the map, a visible terrain layer, a visible Actor layer and an impassable wall tile. Click or drag on the preview to position the square. The default is **13 × 13**. The plug-in selects **11 × 11** if either dimension is below 13 or you entered with that selection. Both map types require the entire square to fit.

Visible layers above the terrain layer can fix the passage of a cell. For example, the lava on the starting map of the Magic Tower template blocks movement. The generator keeps these cells blocked. It can still place Actors on tiles that allow movement.

Choose an entrance type and click a cell inside the square. A fixed wall cannot be an entrance. Click again to remove the marker or choose a different type to replace it. Moving the selection drops markers outside it. Changing the map or map type clears all markers.

| Map type | Manual positions | Automatic positions |
|---|---|---|
| Regular floor | Mark one or more up or down stairs. The plug-in places the corresponding stair Blueprints. | Each missing direction gets one staircase. |
| Big map | Mark one or more portal cells anywhere in the region. Each stays open and reachable. | Without markers, the plug-in picks one non-corner cell on each of two different edges. |

Portal markers only reserve space. They create no teleporter, destination or landing point. Connectivity is checked inside the selection. An edge inside a larger map may still need a path to the surrounding area. A project start position inside the selection stays open unless you explicitly mark an entrance there.

### Match the project's Actors

Select a reference player to calculate which enemies can be defeated and how much HP each fight costs under the project's combat rules.

| Source | Battle attributes |
|---|---|
| Initial player (default) | Uses the project's starting player Blueprint and initial equipment. |
| Save | Choose a local `.json` or `.ldc` save and a player. The first player is selected initially. Equipment, item abilities and states are restored. Saved map changes are ignored. |
| Manual | Enter positive HP and non-negative ATK and DEF as integers. A temporary player uses these values without starting equipment. The player Blueprint and save stay unchanged. |

Use **…** beside **Enemy Blueprint folder** to select a subfolder of the project's `Data/Blueprints`. The default `Enemies` includes all its subfolders. Choose a folder such as `Enemies/Area1` to restrict the available enemies to that area and its subfolders. Linked folders are not supported. Cancelling keeps your selection. Changing the folder clears the current preview.

The item folder defaults to `Items` under `Data/Blueprints`. Choosing `Items` also includes `Consumables` for attack and defence gems and healing bottles. Doors come from `Doors`, stairs from `Teleportations`. Yellow, blue and red doors each need one matching key (`KEY_Y`, `KEY_B` or `KEY_R`). The plug-in matches enemies by battle damage and pickups by effect, using the nearest available tier of the same kind.

Enable the temporary blocker option to place one enemy the reference player cannot yet defeat. A route through the region must remain available with that cell blocked. Generation needs at least one defeatable enemy, a suitable blocker if requested and a matching Blueprint for each required role.

### Preview and apply

Select **Generate preview** to see the seed, the number of candidates that passed the checks and how many Actors would be removed and placed. **Generate again** uses a new seed. Previewing and cancelling leave the map untouched.

MapML checks connectivity, doors, keys, rewards, crowding and empty space. It ranks candidates by layout statistics in the weights and by placement. It downloads no training maps and performs no duplicate check against the training set. Single-battle estimates cannot guarantee that the player can finish the floor.

> **Warning** — Applying the preview overwrites Tiles and clears AutoTiles in the selected part of the terrain layer. It also removes **every Actor** from the same region of the chosen Actor layer, including story events, NPCs, shops, stairs and teleporters. Their tags and instance overrides are lost. The generated Actors replace them. Other layers and cells outside the selection stay unchanged.

Review the selection and affected Actors before confirming **Apply and save**. Conflicting edits, incompatible passage across layers or occupied placement cells prevent the write. A successful application saves the whole target map, including its pending changes, in one Undo step. Undo restores the previous in-memory map. Save again to update the file on disk.

### Generate through MCP

Set up Python and models in the plug-in window first. The tools use the local cache. [Enable plug-in access](<../../Editor User Guide/Connecting AI tools with MCP.md#choose-permissions>) with `--allow-plugin Ludork.OfficialRandomMap`. Preview needs `run` permission and applying needs `edit`.

1. Call `ludork_plugin_ludork_officialrandommap_ai_preview` with the map `key`, visible `terrainLayer` and `actorLayer`, impassable `wall` tile index and `size` (11 or 13). The region starts at map coordinates `x`, `y` (both default to 0). Points in `up`, `down` and `portals` are relative to that origin. For `player: "save"`, supply only the file name in the project's save directory. Set `enemies` to the folder path relative to `Data/Blueprints`, for example `Enemies/Area1`.
2. Poll `ludork_task_status` with the returned `taskId`. On success, review `output.replacement` and the number of Actors to remove. Only the latest preview for the unchanged project can be applied.
3. Pass `output.previewId` as `previewId` and the current `revision` to `ludork_plugin_ludork_officialrandommap_ai_apply`. This creates one **unsaved** edit. [Review and save the changes](<../../Editor User Guide/Connecting AI tools with MCP.md#review-and-save-edits>) separately.

## Actor preview

The preview renders resolved [Actor snapshots](<../Registration and Hook Reference.md#map-item-context-menu-commands>) combining Blueprint/script classes and instance overrides, showing placeholders for missing assets and following the reference transform, opacity and `CellSize` scaling rules.

For terrain-only generation, Actor positions are visual guides. Place a marker on any Actor cell that must stay open. Character sprites show the first frame of their resolved direction, and native material previews evaluate time-dependent graph inputs and vertex displacement without running Actor gameplay.

## Terrain layouts and density

Both layout algorithms keep all empty cells four-way connected, leave markers open and forbid solid 2 × 2 wall blocks. Outermost cells of the region remain open to paths and rooms — generation does not enforce a closed perimeter ring.

- **Lattice:** Scatters single-cell walls and 2–3 cell straight segments with varied positions, orientations and spacing so separate wall components never touch orthogonally. Reserves single-cell gateways (walls on two opposite sides, open cells front and back) for doors or blocking Actors, protecting their supporting cells while filling towards the target density. Gateways block local passages while alternate routes may still bypass them. Lattice never carves rooms or room rings and rejects empty 4 × 4 areas. Minimum region size: **7 × 7 cells**.
- **Rooms:** Combines small rooms (interiors up to 9 cells, such as 2 × 2, 2 × 3, 2 × 4 and 3 × 3; adjacent rooms may share a one-cell wall), one-cell doorways and branching corridors. An 11 × 11 region produces 4–7 rooms and 1–2 loops for alternate routes, scaling up in larger regions. At least half of the rooms have a single entrance whose blockage disconnects the room from the main route; wide room interiors and wider corridors do not count as alternate routes. Minimum region size: **short side ≥ 7 cells and area ≥ 81 cells**.

Smaller rectangles can be selected in the UI but cannot be generated.

| Layout | Target wall density | Default |
|---|---|---|
| Lattice | 20–35% | 30% |
| Rooms | 30–45% | 36% |

Switching layouts updates the slider bounds and restores that layout's default. Target wall count equals the region cell count multiplied by the percentage (rounded to the nearest whole cell), with an allowed tolerance of 2% of region cells rounded up (minimum 1 cell). Density guides layout generation and the saved result reports the achieved wall percentage.

If the target density, markers and layout constraints cannot be met together, generation fails without saving. Identical dimensions, markers, layout mode, target density and seed reproduce the exact same layout. `RandomMapGenerator.GetDensityProfile(mode)` returns the min/max/default density values, and the `Generate` overload omitting density uses the mode's default.

## Saving contract

Terrain generation uses `PluginMapLayerWriteRequest`. AI generation uses `PluginMapRegionWriteRequest` to validate terrain and Actors together before a single revision-checked save. Both reject conflicting edits without partial writes. See [Map item context-menu commands](<../Registration and Hook Reference.md#map-item-context-menu-commands>) for the full save and Undo rules.

`IMapEditorHost` cannot create or resize maps, inject editor UI or bypass revision checks. Official Random Map registers no Pack hook. Generated maps use ordinary project data, so the game needs neither Python nor model weights.
