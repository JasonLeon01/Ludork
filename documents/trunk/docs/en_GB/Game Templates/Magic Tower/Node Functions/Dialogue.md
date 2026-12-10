# GlobalFunctions.Dialogue

Magic Tower’s `GlobalFunctions.Dialogue` nodes show messages, voice and choices on the active map.

**Metadata source:** `Scripts/GlobalFunctions/Dialogue_meta.lua`

## Dialogue

### Functions and events

| Function | Parameters | Returns | Notes |
|---|---|---|---|
| `ShowMessageByTag` | `name: string`, `message: string`, `refActorTag: string = ""` | `Engine.AsyncOperation` | Latent. Branch: `FinishedDialogue` (`true`). Displays a dialogue message positioned relative to the Actor matching `refActorTag`. |
| `ShowMessage` | `name: string`, `message: string`, `actor: Engine.Actor` | `Engine.AsyncOperation` | Latent. Branch: `FinishedDialogue` (`true`). Displays a dialogue message positioned relative to `actor`. |
| `ShowVoiceMessageByTag` | `name: string`, `message: string`, `voiceFileName: string`, `refActorTag: string = ""` | `Engine.AsyncOperation` | Latent. Branch: `FinishedDialogue` (`true`). Path (`voiceFileName`): `/Game/Assets/Voices`. |
| `ShowVoiceMessage` | `name: string`, `message: string`, `voiceFileName: string`, `refActor: Engine.Actor`, `minDistance: float = 64` | `Engine.AsyncOperation` | Latent. Branch: `FinishedDialogue` (`true`). Path (`voiceFileName`): `/Game/Assets/Voices`. |
| `ShowSelection` | `name: string = ""`, `options: string[] = {}`, `refActorTag: string = ""`, `allowCancel: bool = true` | `Engine.AsyncOperation` | Latent. Branches: `Selected0` (`0`), `Selected1` (`1`), `Selected2` (`2`), `Selected3` (`3`), `Cancelled` (`-1`). |
| `ShowRefSelection` | `name: string = ""`, `options: string[] = {}`, `refActor: Engine.Actor`, `allowCancel: bool = true` | `Engine.AsyncOperation` | Latent. Branches: `Selected0` (`0`), `Selected1` (`1`), `Selected2` (`2`), `Selected3` (`3`), `Cancelled` (`-1`). |

### Lua waiting and results

Wait for these nodes in Lua with `asyncio.await`. A message completes with `true` after its closing animation. A selection returns a zero-based index or `-1` if the player cancels, which follows the Blueprint `Cancelled` output. Starting a message or selection cancels the previous dialogue operation. Voice playback stops when its dialogue completes or is cancelled. See [Lua asynchronous tasks](<../../../Getting Started/Ludork Lua Advanced.md>) and [SceneMap](<../Source Classes/SceneMap.md#script-operations-and-lifetime>).
