# Animation and particles

> Create [effect] using [available sprites and sounds]. At [time] trigger [motion or burst]. Finish within [duration] and keep [visual detail] visible to the end.

1. Use `ludork_resource_list` to inspect `Animations`, `Particles` and `Curves`. Browse available media with `ludork_asset_list`. Read a similar resource with `ludork_resource_read` and check the timing units with `ludork_docs_search`. For new media follow [Asset management](AssetManagement.md).
2. Use `ludork_resource_create` for a new effect. For frame animation, check `frameRate`, asset indices, `timeLines` and `timeTags` together. For particles, inspect `simulationRate`, emission windows, lifetime, seed and child tracks. Include the full affected array in the candidate.
3. For map distortion set `tracks[].distortion.enabled` and choose `directional`, `radial`, `noise` or `texture`. Texture mode needs its own RG displacement map in `distortion.texture`. Animate strength with `curves.distortion` or bind a non-negative multiplier with `strengthParameter`. Use `distortionOnly` for a track with no visible sprite. UI controls skip distortion.
4. Run `ludork_resource_validate` and resolve missing textures, invalid track references or curve ranges before applying `ludork_resource_edit`. Reread the effect and verify the first frame, trigger time and last visible frame.
5. Follow [Build and debug](BuildAndDebug.md) and inspect playback at normal speed where available. Check that existing particles can finish after emission stops. The particle preview’s comparison switch and background are temporary visual aids in the editor. Leave them out of MCP resource edits. Report any visual or audio details that still need inspection.
