# Materials

Author 2D materials in a visual node graph to control sprite colour, alpha, local emission, scene lighting response, light blocking, reflection strength and vertex displacement. Actors, `CharacterView` controls, tiles, autotiles and tile layers reference material assets beneath `Data/Materials`.

Each Actor, `CharacterView`, tile or autotile accepts at most one custom material. Leave `material` empty (`""`) for ordinary drawing, which uses the source texture with scene lighting and no emission, reflection, light blocking or displacement. Expand **Surface Properties** (`surfaceProperties`) to adjust four built-in values that remain active even when you change or clear `material`:

| Property | Default | Range | Effect |
|---|---|---|---|
| `hue` | `0` | `[-360, 360]` | Rotates the final base colour in degrees. |
| `opacity` | `1` | `[0, 1]` | Multiplies the final alpha (`0` makes the surface fully transparent). |
| `lightBlock` | `0` | `[0, 1]` | Controls how much light the surface blocks. |
| `lightingWeight` | `1` | `[0, 1]` | Blends from unlit colour at `0` to full scene lighting at `1`. |

## Create and assign

Create a shared material under `Data/Materials` via **New Material** in File Explorer or the **File** menu, or double-click an existing `.json` asset to edit it. An empty Actor Blueprint material field also offers creation; once a material is assigned, use the open action beside the field to edit it.

In [Blueprint resource fields](<Blueprints Common Functions and Actors.md#resource-previews>), **Actor Info** and UI properties, the thumbnail shows the first frame with the material editor’s sample texture, default lighting and the material’s own parameter defaults. The material picker opens on **Preview** so you can compare effects before confirming. Switch to **JSON** to inspect the current definition, including unsaved edits. To see the Actor’s texture and instance overrides together, use the Actor Blueprint’s **Preview** tab.

The material editor opens on the **Preview** tab with the parameter list on the left, selected parameter details beneath it, and **Preview** / **Node Graph** tabs on the right (drag dividers to resize). Switching tabs preserves selections, graph zoom and pan, preview settings and playback time. Editing a parameter default updates every instance that does not override that parameter.

- **Assignment paths:** Set `material` to a full `Data/Materials/...json` path. Recognised material and texture references participate in reference checks, renames and deletion guards under the shared [save and Undo rules](<Start Page Workspace and Shortcuts.md#editing-and-saving>); maintain dynamically constructed script paths manually.
- **Inheritance:** Child Blueprints and map instances inherit their parent’s `material` and each `surfaceProperties` field independently. Overriding `opacity` alone still lets later changes to the parent’s `hue` reach the instance; restoring a field re-inherits its value without disturbing other overrides (in a multi-selection, each Actor restores its own inherited value). Choose **Clear** to override an inherited material back to `""`, or remove the material override to inherit the parent’s material again; previews reflect the resolved settings.
- **Parameter overrides (`materialParameters`):** Check an exposed parameter to override it in `materialParameters`, or uncheck it to use the resource default. Changing the material clears the previous graph’s overrides in the same edit while preserving all four built-in surface properties. A child Blueprint that changes material stores an empty dictionary to block the old graph’s inherited overrides; resetting the full instance restores inheritance.
- **Tiles, autotiles and layers:** [Edit a tile or autotile](<Tilesets Autotiles and Maps.md#editing-tile-properties>) to apply the same settings everywhere it appears. On a tile layer, the renderer runs the tile or autotile graph first and the layer graph second; Actors on that layer use only their own settings.

## Exposed parameters

The left parameter list shows display names and types, with stable IDs and groups in tooltips. Right-click an entry or the background and choose **Add Parameter**, then provide a non-empty unique stable ID and a type (`float`, `vec2`, `vec3`, `vec4`, `color`, `bool` or `texture`). Delete entries from the context menu or with `Delete` (creation and deletion support Undo/Redo).

Edit the selected parameter's default value, display name, group and optional numeric range below the list:

- **IDs and types** are read-only after creation; editing the display name preserves the ID referenced by graph nodes and saved overrides.
- **Values and bounds:** Vectors use numeric arrays (numeric ranges apply per component with `min ≤ max`); colours use four channels in `[0, 1]`; textures use canonical `/Game/Assets/...` paths and accept PNG (`.png`) and JPEG (`.jpg`, `.jpeg`).
- **Deleted references:** Deleting a parameter used in the graph produces a diagnostic until affected Parameter nodes are reconnected or removed. Instance panels let you delete overrides whose IDs no longer exist.

## Edit the graph

Open **Node Graph** and right-click the canvas background to open **Add Node**, choose a category and node type, drag headers to move nodes, and drag between ports to connect values. Material-wide settings, including maximum vertex displacement, live in the initially collapsed **Rendering** section below the parameter pane.

![Reflection graph with three exposed parameters and two connected reflection outputs](../../../images/editor/material-editor-nodegraph.webp)

*Click **View Generated Shader** above the canvas to inspect the compiled vertex and fragment GLSL.*

### Editing and navigation

- **Inputs and constants:** Edit unconnected literal inputs directly below their pins and node properties inside the node (connected inputs hide value controls). Declared defaults display without writing an override; implicit and inherited inputs show **Default input** or **Pass-through**. Right-click an unconnected input pin for **Set Constant** or **Reset Input**.
- **Disconnecting links:** Right-click an input pin to disconnect its link, or an output pin to disconnect all outgoing links. A node's context menu also provides **Disconnect All Inputs** and **Disconnect All Outputs** (each batch action is one Undo step; unavailable actions are disabled). Disconnected inputs return to their default or pass-through behaviour without keeping pre-connection constants.
- **Selection, copy and pan:** Right-click a node to delete it (right-clicking a node inside a multi-selection preserves the group; right-clicking another node selects it first). The `Surface` output cannot be deleted. Right-drag pans the canvas without opening a menu on release. Copy/Paste assigns new node IDs while preserving internal links; standard Undo/Redo and focused control input apply.
- **macOS trackpad and zoom:** Two-finger scroll pans horizontally and vertically; pinch or `Command+wheel` zooms around the pointer (`10%–1000%`). Scrolling over a node's value control adjusts that control.
- **Constrained node properties:** Parameter pickers display names while saving stable IDs; numeric nodes offer supported scalar/vector dimensions; Compose offers `2`, `3` or `4` components; Swizzle offers an output-length selector and component drop-downs (`X/R`, `Y/G`, `Z/B`, `W/A`). The compiler validates that selected channels exist in the input and flags invalid saved values until fixed. Numeric fields enforce declared bounds without adding artificial limits to unrestricted values.

### Surface channels and data flow

Material graphs are pure data-flow graphs with one protected `Surface` output and no gameplay events or Blueprint execution.

The native runtime's node registry supplies available nodes (surface inputs, exposed parameters, time, positions, sprite/texture sampling, arithmetic, vector composition, swizzles and degree-based `HueShift`). To halve the incoming light blocking, multiply `SurfaceInput.LightBlock` by `0.5` and connect the result to `Surface.LightBlock`.

| Surface input | Meaning |
|---|---|
| `BaseColor`, `Alpha` | RGB colour and transparency. |
| `Emission` | Local RGB emission independent of scene illumination (use a Light component to illuminate surrounding objects). |
| `LightingWeight` | Blend between unlit colour and scene lighting. |
| `LightBlock` | Light opacity per `CellSize` of penetration; see [light occlusion](<Tilesets Autotiles and Maps.md#lights-and-actors>). |
| `ReflectionStrength` | Reflection strength in `[0, 1]` (default `0`, no reflection). |
| `ReflectionUpwards` | `false` reflects the scene above downwards; `true` reflects the scene below upwards. |
| `VertexOffset` | Additional local vertex displacement in pixels. |

`SurfaceInput` initially receives the sprite’s RGB and alpha together with `lightBlock` and `lightingWeight`. Unconnected channels pass through unchanged, while connected outputs replace the incoming values. After both graphs run, `hue` shifts `BaseColor` once before lighting and reflection, and `opacity` multiplies the graph’s `Alpha` alongside the tint alpha. Fully transparent pixels neither block light nor receive reflections.

An unconnected `VertexOffset` adds zero displacement. Set `rendering.maxVertexOffset` to non-negative `[x, y]` bounds enclosing every possible displacement (including parameter ranges) for culling and preview framing. Texture sampling is fragment-only; invalid stage connections report compiler diagnostics.

## Lakes and wall mirrors

Assign `Data/Materials/Reflection.json` to any surface that should display a reflection (reflected objects can leave `material` empty). Set `reflectionStrength` in `[0, 1]` (default `0.5`) and select the direction via `reflectUpwards`. The receiving surface's `LightBlock` and `LightingWeight` do not alter reflection strength.

| Direction | Reflection axis | Appearance |
|---|---|---|
| Top to Bottom (`false`, default) | Top edge | Lakes mirror the scene above upside down in normal draw order. |
| Bottom to Top (`true`) | Bottom edge | Wall mirrors reflect the scene below: tiles and autotiles flip vertically, while Actors remain upright. |

- **Reflection axis:** A reflective Actor uses the world-space edge of its transformed sprite bounding box. On a tile layer, each vertical run of adjacent cells reflecting in the same direction shares one axis (a tile and an autotile in the same cell count once when their direction matches, whereas opposite directions form separate runs). Gaps such as an island break the run. Runs span chunk boundaries and neighbouring loaded regions, and panning the camera does not shift the axis.
- **Wall-mirror placement and layering:** Wall mirrors reflect the bottom edge of each Actor's bounding box to the same distance above the axis as the original sits below it, keeping feet level across Actors of different heights. Mirrors draw layers in `layerOrder` and regions by ascending `priority`; within each priority, tiles and autotiles draw first, followed by Actors sorted by descending foot world Y (preserving original order on ties) so nearer Actors cover farther ones while higher-layer roofs can still occlude them.
- **Character facings:** For `Character` and its subclasses, wall mirrors swap the first and fourth rows (down and up) of an RMXP walking sheet only when the frame height is positive and the texture contains at least four full rows of that height; shorter sheets keep their original frame. Left and right facings and the active animation column stay unchanged.
- **Masks and silhouette clipping:** The receiving texture frame's alpha clips the reflection to its silhouette. To preserve a mirror frame, assign a greyscale texture to `reflectionMask`, which multiplies `reflectionStrength` by the mask's red channel and alpha (`R × A`): black or transparent keeps the frame colour, grey blends glass texture or highlights over the reflection, and opaque white applies the full strength (an empty mask behaves like opaque white). For atlases, match the layout of the source image.
- **Lighting and exclusions:** Inspect reflections in the [map preview](<../PreviewHost/Map and World Previews.md>). In **Lit** mode, each reflected point uses the lighting at its original world position and the reflected object's own `LightingWeight`; loaded objects off-screen remain visible in reflections using their region's ambient light (falling back to scene ambient light when unset), while point lights apply only within the main camera view. **Unlit** mode preserves material colour without scene lighting, and local emission appears in both modes. Reflections exclude other reflections, particles, layer effects, component overlays, fog and panorama, and never load additional regions.

## Preview and diagnose

On **Preview**, pick a **Preview Texture** and set integer frame bounds (`X`, `Y ≥ 0`; `Width`, `Height ≥ 1`), then adjust ambient light and the optional point light to inspect lighting and emission. These preview settings are temporary. The preview — along with Actor, map and UI previews — reads unsaved material snapshots directly. The source thumbnail shows the complete custom texture. The thumbnail beside the frame bounds shows the region before material effects. Texture parameters and unconnected texture inputs in the node graph also show their source image.

![Crystallize preview with no exposed parameters, showing frame and lighting settings](../../../images/editor/material-editor-preview.webp)

*Adjust the preview frame rectangle, ambient light and optional point light in **Preview Settings**.*

Compilation diagnostics appear below the right-hand tabs and highlight the offending node when identifiable; click an error to jump to **Node Graph** and focus it. **View Generated Shader** displays the generated vertex and fragment GLSL. Graphs compile to GLSL through the native compiler and do not accept raw shader source; normal maps, graph inheritance and subgraphs are not supported.

## Material combinations

Map tile-plus-layer combinations are discovered automatically during game initialisation. Open **Game → Material Combinations** only to register additional combinations used dynamically by scripts (such as assigning layer materials or building maps at runtime). Switching an Actor or UI control between individual materials, or changing built-in properties or parameter values, requires no extra entry.

| List | Contents |
|---|---|
| **Material** | All materials under `Data/Materials`, with **Default Material** first (evaluated before the layer). |
| **Layer** | The same materials without an empty/default entry. |
| **Existing Combinations** | Additional saved combinations only (`Material + Layer`); auto-detected map combinations are omitted. |

The lists show paths relative to `Data/Materials`, keeping subdirectories and omitting `.json`. The reflection material appears as `Reflection`. Select one entry each from **Material** and **Layer**, then click **Add**. The button stays disabled until both entries are selected and the ordered pair is new. `A + B` and `B + A` are distinct, and a material may combine with itself. Select a saved entry to enable **Delete**. Hover over a material thumbnail to preview its animation. Each saved pair shows the base and layer thumbnails side by side so you can inspect each effect separately.

Each addition or deletion saves immediately (opening or selecting writes nothing; failed saves show an error and preserve the list). Missing saved references are flagged and stay removable; runtime preparation reports missing references with their source location.

The editor manages `Data/MaterialCombinations.json` automatically (do not edit by hand), creating it on the first addition and deleting it when empty. Each `additionalCombinations` item stores full `Data/Materials/...json` paths in `material` (empty string for default) and `layer`. Templates and game packages include this file; updates take effect on the next material-cache preparation.

## Runtime generation

Save material changes before running the game. During `SceneInit`, the native material compiler generates GLSL shaders and metadata under `<user-data>/Assets/Shaders/MaterialGenerated` (independent of editor **Export**). Desktop previews compile unsaved snapshots in memory with the same compiler without writing the runtime cache.

- **Discovered programs:** Preparation compiles every individual material (plus the built-in default) and the deduplicated, path-sorted union of [additional combinations](#material-combinations) and map usage. Source reads follow [user-directory resource priority](<Project Settings and Asset Layout.md#runtime-resource-lookup>).
- **Map scanning:** Preparation recursively scans all ordinary maps under `Data/Maps` (including world-map children) regardless of startup map or visibility. Each layer with a material is paired with the base materials of tiles and autotiles placed on that layer (unassigned tiles use default; unused tileset entries are skipped). Scripts are not scanned or executed.
- **Cache layout:** `Data/Materials/Reflection.json` maps to `Assets/Shaders/MaterialGenerated/Materials/Reflection/`, and the built-in default maps to `Assets/Shaders/MaterialGenerated/Builtin/Default/`.

| Entry | Contents |
|---|---|
| `resource.json` | Parameter declarations, defaults and `maxVertexOffset`. |
| `single/` | Base material without a layer. |
| `layers/<relative path without .json>/` | Base material combined with the specified layer material. |

Every program directory contains `vertex.vert`, `color.frag`, `transmission.frag`, `source.frag` and `program.json` metadata (conflicting output mappings are rejected). Logical filenames map to encrypted shader suffixes and `.ldc` metadata when enabled by [packaging encryption settings](<Run Debug and Package.md#packaging>).

- **Cache validation:** Reused only when input content, generator version, encryption settings and generated-file hashes match; changed, missing or damaged files regenerate. Replacements build and verify atomically before publication (no partial output on failure or cancellation), pruning obsolete combinations and plaintext/encrypted forms on success.
- **Cache storage:** Always stored as loose files (even with `.ldpak`), excluded from templates and packages, and safe to delete while the game is stopped (recreated on next launch).
- **Initialisation order:** The default [initialisation scene](<../Lua and Blueprint Scripting/Default Gameplay/Default Template Overview.md#entry-and-modules>) finishes material preparation before creating shaders or material-dependent UI/graphics; custom initialisation scenes must do the same. See [Material cache preparation](<../Lua and Blueprint Scripting/Global and Core Modules/Core Modules/Engine/Maps and Materials.md#material-cache-preparation>). Drawing binds prepared runtime files and parameters directly.

## File format

Material JSON is fixed at version `1`:

```json
{
  "type": "material",
  "version": 1,
  "parameters": [],
  "graph": {
    "nodes": [{"id": "surface", "type": "Surface", "inputs": {}, "properties": {}}],
    "output": "surface"
  },
  "rendering": {"maxVertexOffset": [0, 0]},
  "editor": {"positions": {"surface": [400, 200]}}
}
```

Node inputs hold either literals or links (`{"node": "tint", "port": "Value"}`). Node positions and `editor.view` (zoom and offset; a continuous pan/zoom shares one Undo step) are saved as editor data.

Parameter entries store `id`, `type`, `default` and optional `displayName`, `group`, `min` and `max`; instance dictionaries store only ID-to-value overrides. Materials and referenced textures are included in normal packaging (including encrypted Data and `.ldpak`).
