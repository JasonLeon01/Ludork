# GlobalFunctions.Video

The `PlayVideo` node waits until playback finishes or the player skips the video before continuing its execution branch. See [video playback and input](<../Default Gameplay/Resources Audio Video and Effects.md#video>).

**Metadata source:** `Scripts/GlobalFunctions/Video_meta.lua`

| Function | Parameters | Returns | Notes |
|---|---|---|---|
| `PlayVideo` | `videoFileName: string`, `mute: bool = false`, `skipable: bool = true`, `subtitleFileName: string = ""` | — | Plays a video file. Path (`videoFileName`): `/Game/Assets/Videos`. Path (`subtitleFileName`): `Data/Subtitles` (root `Data`, filter `*.json`). |

`subtitleFileName` is an optional project-relative `Data/Subtitles/...json` path; omit it or pass `""` for video-only playback. See [Video Subtitles](<../../Editor User Guide/Video Subtitles.md>) for format, language selection and editing.
