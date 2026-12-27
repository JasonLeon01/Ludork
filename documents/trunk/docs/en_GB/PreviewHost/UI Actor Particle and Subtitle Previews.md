# UI, Actor, Particle and Subtitle Previews

Each asset editor uses PreviewHost to display live appearance and timing within the [preview/gameplay boundary](<Overview.md#preview-and-gameplay>). For host availability, rebuilds and errors, see [Build, Publish and Troubleshooting](<Build Publish and Troubleshooting.md>).

## UI previews

The [UI Asset Editor](<../Editor User Guide/UI Asset Editor.md>) renders the authored asset without running its Lua Controller. Select **Refresh Preview** to display pending edits; after modifying native controls, rebuild the project before checking the result.

Provide representative placeholder content for model-dependent areas. Use `previewText`—part of the node's design-only `editor` data—for runtime strings, and supply representative `#TAB` and `#ITEM` entries alongside Game visuals so tabs, lists and character displays stay readable during authoring.

Placeholders are not fallback game data: business code must supply localised labels and populate dynamic collections before display. See [Declarative UI Authoring Workflow](<../Lua and Blueprint Scripting/Declarative UI/Authoring Workflow.md>) for runtime ownership.

Select an animation in the Timeline, then use play, pause, stop and scrubbing to inspect it without modifying the saved Slot layout. With no animation selected, the Designer shows the authored UI appearance. See [UI Timeline](<../Editor User Guide/UI Asset Editor.md#timeline>) for animation definitions, inherited Global animations and instance overrides.

For nested-asset and repeated-template editing, see [UI Asset Editor](<../Editor User Guide/UI Asset Editor.md>); control properties, children and Slot rules are documented in [UI Controls in the Palette](<../Editor User Guide/UI Controls in the Palette.md>).

## Actor previews

Selecting a Blueprint JSON file in a file selector previews its current appearance and animation, including unsaved changes. A missing appearance or texture displays the file icon.

**File Explorer** thumbnails and Actor Blueprint editing surfaces display resolved appearances: texture regions, character frame animation, `surfaceProperties`, `material` and `materialParameters` come from current Blueprint values, with map instances applying their own overrides. Updating inherited defaults (including Undo/Redo) refreshes affected previews.

The Blueprint editor’s preview includes child Actors and emitter effects. Editing a child Blueprint, particle or particle curve refreshes the scene without reopening the parent. The view frames visible sprites and emitter positions, including sprite groups far from an Actor with no main texture. Static scenes redraw on changes. Animations, particles and materials keep updating while the preview is visible.

See [Actor placement and Actor Info](<../Editor User Guide/Blueprints Common Functions and Actors.md#actor-placement-and-actor-info>) for selecting Blueprints and editing instances, and [Map and World Previews](<Map and World Previews.md>) for map lighting, selection aids and Live Debug display.

## Material previews

Material, Actor, map and UI previews receive unsaved material snapshots, which the native host compiles in memory without modifying exported files. An invalid preview displays an error rather than a stale render. See [Preview and diagnose](<../Editor User Guide/Materials.md#preview-and-diagnose>) for the shared compiler, preview controls and error navigation.

## Particle previews

Open a particle from **Database → Common Particle Overview** (`F6`) or **File Explorer**. The preview can isolate the selected track and provides Play/Pause, Stop, Restart, single simulation step, time entry, seeking, playback speed and zoom controls.

When you isolate a child track, its source still simulates while staying hidden. The collapsible parameter panel lists bound names, types and tracks, letting you override values live without restarting playback, modifying the asset or touching undo history. You can reset individual overrides or clear them all; overrides persist across restarts and track switches, keep matching names and types on reload, and clear when the preview closes.

A step advances `1 / simulationRate` seconds. Seeking pauses playback and can take longer for later times. Preview controls leave the saved resource unchanged. Track, property and time tag edits follow the normal Save and Undo workflow. A fixed resource seed supports repeatable authoring on the same runtime and GPU, not cross-device deterministic simulation.

Enable **Ribbon guides** to inspect the centreline, sample points and width edges. For a [trail](<../Editor User Guide/Common Particles.md#ribbons-and-trails>), choose **Back and forth** for repeatable playback and seeking, **Drag with mouse** (hold the left button while playing; each new drag starts a separate section) to sketch a path, or **Stationary** to keep the host still.

Normal playback applies the game’s [sound track rules](<../Editor User Guide/Common Particles.md#sound-tracks>), including the limit of 16 triggers per emitter per update. **Mute sounds**, pausing, stopping and closing the preview release active clips, while stepping, seeking and rebuilding the preview stay silent. If a clip is missing, its duration cannot be read or playback fails to start, the preview keeps the path and cause visible across subsequent frames (with loading, rendering and curve errors taking priority) until you pause, stop, mute, reload, seek or close the preview. Audio event edits are saved and support Undo, whereas guides, test motion, mouse input and mute remain session-only.

For [screen distortion](<../Editor User Guide/Common Particles.md#screen-distortion>), inspect displacement against the default grid or a project image chosen under **Preview background** (clear the image to restore the grid). Pause and toggle **Show distortion** to compare the same frame without losing the playback position. These preview controls stay out of the asset and undo history. Without a selected image or distortion grid, `multiply` and `screen` fall back to an opaque mid-grey preview background so brightness changes remain visible.

Missing resources or unsupported GPU capabilities report an error; particle preview uses the native GPU implementation with no CPU fallback. See [Common Particles](<../Editor User Guide/Common Particles.md>) for resource fields, emission and ownership rules, GPU requirements and feature limits.

## Subtitle previews

Open a document under `Data/Subtitles` in the [Subtitle Editor](<../Editor User Guide/Video Subtitles.md>). Use Play/Pause, Stop, current time, timeline playhead and preview language to check timing. Without a reference video, playback uses a plain background and stops at the last section's end time. An empty subtitle document is editable.

Select a project video for temporary reference, or clear it to return to the plain background. The video preserves its aspect ratio and plays synchronised audio with a mute toggle; seeking pauses audio and restores the previous playback state once positioning finishes. Preview duration is the longer of the video and subtitle durations, and any subtitles after the video ends appear over the plain background.

Selecting a video in a project without FFmpeg reports that it is not an FFmpeg project, while subtitle editing and plain-background preview work normally. Reference video, preview language, playhead and mute are window-session state and are not saved to the subtitle document.

Native preview and runtime playback share subtitle layout. Subtitle data, language editing, font, wrapping and layout rules are documented in [Video Subtitles](<../Editor User Guide/Video Subtitles.md>).
