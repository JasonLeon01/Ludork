---
name: create-2d-vfx-animation
description: Create, repair or export transparent 2D game effect sequences such as JRPG spells, impacts, slashes and auras. Use for numbered PNGs, sprite sheets and motion previews. Excludes character cycles, skeletal rigs and video frame extraction.
---

# Create 2D VFX animation

## Choose the work

- For a new effect, deliver exactly the requested number of distinct frames. Default to a 12-frame one-shot at 12 fps, 512 × 512 RGBA PNG, front view, fixed camera, centred origin and a readable JRPG silhouette at gameplay scale.
- For an edit, inspect the source frames and preserve unmentioned pixels, timing and layout. For packing or validation alone, start with the supplied frames and skip generation.
- Use the requested output directory or a fresh `output/vfx/<effect-name>/` in the workspace. Keep numbered PNGs in `frames/`, starting with `frame_000.png`. Keep the phase map, filename checklist and applied generation prompts with the work. Do not write outputs into the skill or import them into game data unless requested.
- Resolve scripts and references relative to this file. In a cloud host materialise bundled resources through the host's skill tools. Use Python 3.10+ with Pillow. Check `"<python>" -c "from PIL import Image"` and install Pillow in a task virtual environment if missing. In PowerShell, precede a quoted executable path with `&`.

## Design the sequence

Read [effect-spec.md](references/effect-spec.md) for phase timing, looping, anchoring and acceptance. Record the action, element, palette, viewpoint, canvas, frame count, fps, anchor, exclusions and playback mode. Fill unspecified fields from the defaults.

Use a supplied reference for the aspects the user requested. If a clip or sound cue controls timing and the host can inspect it, locate the onset, impact and decay. Map their timestamps relative to the effect start onto the target frame rate. Recheck the frames around the hit. Keep observed cues separate from inferred timing. Generate original frames rather than extracting the footage.

Assign each frame a visible change. Distinguish anticipation, apex and dissipation. Keep a stable safe area, normally 85% of the canvas. For a loop, plan the transition from the last frame back to the first.

## Generate and resume

Use the host's built-in image generation and editing workflow. Load the `imagegen` skill when available and follow the tool's actual reference and output schema. Do not require a browser session or switch to a paid API. If generation or access to output bytes is unavailable, complete independent checks and report the missing capability and exact saved count.

Read [prompt-recipes.md](references/prompt-recipes.md) before generating. Preserve the same medium, edges, density, glow, palette, motifs, direction, canvas, origin and camera. Describe each frame's phase, footprint, opacity, fragments and energy distribution. Request real transparency. Exclude unrelated characters, scenery, floor shadows, text, borders, guides, checkerboards and mattes.

1. Inventory existing files first. Match each accepted frame to its assigned index. Reuse a valid apex or generate the missing apex as an internal reference at its assigned index. Continue without pausing unless the user requested a checkpoint or a material ambiguity remains.
2. Use one built-in image call per missing final frame, working outwards from the apex with the nearest accepted frames as references. Count the apex once. Never substitute a generated grid, duplicated image or single keyframe for the sequence.
3. Save each accepted result from its actual path or downloadable artifact. Check dimensions, alpha, clipping and consistency before marking its filename complete. If alpha fails, try a targeted transparent-background edit. Report unresolved transparency instead of silently colour-keying.
4. After interruption, reconcile the checklist with files on disk. Continue with missing or rejected frames. Repair only the affected frame and review both neighbouring transitions. Keep working through the requested count, reporting an incomplete count only if genuinely blocked.

## Export and review

After confirming all expected frames, run the [exporter](scripts/build_vfx_sheet.py) with the actual count and fps. Add `--loop` only for looping effects.

```text
"<python>" "<skill-dir>/scripts/build_vfx_sheet.py" "<output-dir>/frames" --output-dir "<output-dir>" --expected-frames 12 --fps 12
```

Inspect the APNG or GIF at playback speed, including at least three cycles for loops where playback is available. Examine adjacent PNGs for jumps in silhouette, centre of mass, opacity, palette, direction, alpha edges and spacing. Verify the intended one-shot ending or loop seam. Review exporter warnings. APNG and GIF are silent. For sound alignment, compare the actual cue time with the exported frame timing, including any duration rounding. If the relevant media cannot be inspected, state that limitation. A GIF is a lossy preview.

Report the saved count, fps, dimensions, playback mode, alpha and any unresolved warnings. Link the frames, `spritesheet.png`, `preview.apng`, `preview.gif` and `manifest.json` using actual artifact links or absolute local paths. For narrower requests deliver only the requested outputs.
