# h5mota API Integration

Ludork's WebGL packager and Lua runtime include built-in integration with the [h5mota creator API](https://h5mota.com/creator/api/). Enabling it adds new-game reporting, foreground play-time tracking, difficulty and floor metadata generation, and victory score submission across all game templates.

## Prerequisites and project identity

- **Project and target:** Requires a **C++ Source** project packaged for [WebGL](<Run Debug and Package.md#webgl>). Integration works independently of Ludork Server.
- **Registered game name (`APP_NAME`):** The integration submits `APP_NAME` from `Scripts/Entry.lua` as the platform's `name` parameter, so it must match the game's registered name in `/games/<APP_NAME>/` on h5mota. Changing `APP_NAME` also switches the [user data directory](<Project Settings and Asset Layout.md#game-configuration>) without migrating existing saves.
- **Existing project sources:** Older projects must include the current Web platform host template (`Engine/PlatformHosts/Web/index.html` with the h5mota configuration placeholder and `Engine/PlatformHosts/Web/main.js`). Run `ludork-toolchain pack web-pack --check --enable-h5mota-api <project>` to verify support and metadata before building.

## Enable and package for WebGL

Enable h5mota integration through any of the three WebGL packaging entry points:

- **Editor:** Open **File → Pack Project**, select **WebGL**, and check **Enable h5mota API**. This WebGL-only option resets to unchecked each time **Pack Project** opens.
- **Command line:** Run editor **Export** first, then run `ludork-toolchain pack web-pack --enable-h5mota-api <project> [dist]`. Pass `--check --enable-h5mota-api` to validate prerequisites, project support and metadata without building.
- **MCP:** With `run` permission on Windows or macOS, call `ludork_project_start` with `{"operation":"web-pack","enableH5motaApi":true}` (see [Connecting AI tools with MCP](<Connecting AI tools with MCP.md#run-a-project>)).

### Packaged files and local testing

With h5mota enabled, `index.html` loads a fixed lowercase `main.js` entry first. Deploy the [complete WebGL output directory](<Run Debug and Package.md#webgl>), including `main.js` and any generated `project/` directory (`project/data.js` and `project/floors.min.js`).

> **Warning:** Because h5mota's upload endpoint accepts cross-origin requests, testing an enabled package locally with a registered `APP_NAME` sends live statistics and scores to h5mota unless network requests are blocked or simulated.

## Configure difficulties and floor metadata

The packager reads two optional project files to generate metadata under `project/` for the platform:

### Difficulties (`Data/Configs/H5Mota.json`)

Without a difficulty config, the game reports an empty difficulty name with code `0`. To declare named difficulties, create `Data/Configs/H5Mota.json` with a `difficulties` array where each entry defines a unique non-empty `name`, a non-empty `title`, and a safe integer `hard`:

```json
{
  "difficulties": [
    { "name": "Easy", "hard": 1, "title": "Easy" },
    { "name": "Normal", "hard": 2, "title": "Normal" }
  ]
}
```

- At pack time, the packager validates the schema, checks for duplicate names and invalid UTF-8 in `name` or `title` (reporting the file path, array index and field on failure), and generates `project/data.js`.
- In the default map flow, set the game variable `H5MotaDifficulty` to the chosen difficulty's `name` before entering the first map. If unset, the runtime defaults to the first configured difficulty name.
- Register matching difficulties and endings on h5mota so completion counts are tallied accurately.

### Floor count (`Scripts/Source/Configs/RegionDict.lua`)

At pack time, the packager statically parses the literal two-level region table in `Scripts/Source/Configs/RegionDict.lua` (without executing project Lua) and generates `project/floors.min.js`. Duplicate floor paths are counted once, and each composite world counts as a single floor (giving the Magic Tower template four floors).

## Magic Tower victory settlement

The **Magic Tower** template provides a complete victory settlement flow out of the box.

On `Map_03`, touching the Actor at (9, 9) asks whether to finish the game. Choosing **No** or cancelling resumes play; choosing **Yes** runs [`GlobalFunctions.Scene.GameClear`](<../Lua and Blueprint Scripting/Node Functions/Scene.md#scene>) and then calls `BackToTitle`. The prompt appears even when WebGL h5mota integration is disabled, in which case **Yes** returns directly to the title screen. Neither defeat nor the built-in Ludork Server leaderboard triggers this flow.

When integration is enabled, settlement proceeds through four steps:

1. **Pick a ranking:** The player chooses a board from `H5MotaBoards.lua` (paginated automatically when more than three boards are configured) or skips submission.
2. **Enter a signature:** The separate `WindowH5MotaName` window opens with a blank field for a display name or h5mota ID. Leaving the field blank submits anonymously without changing the character's in-game name; when the player is signed in on h5mota and the signature contains their numeric account ID, the platform associates the score with that account.
   - **Keyboard and cancel controls:** Press **Tab** to cycle through the input field, **Cancel** and **Continue** (**Shift+Tab** reverses the order), **Up** to return to the input field, and **Left**/**Right** to select **Cancel** or **Continue**. The return button, right-click and **Esc** cancel the signature.
3. **Confirm and submit:** Selecting **Continue** shows the score summary for final confirmation. While the score is being sent, the progress message stays on screen and cannot be dismissed manually.
4. **Result and timeout:** Skipping submission, cancelling the signature or dismissing the result message resumes the Blueprint. If the request times out after 15 seconds, the game reports an uncertain result and does not retry automatically.

If another dialogue takes over, the player dies or the scene exits during settlement, the game cancels the flow without running the `Finished` branch, so the Actor does not return the player to the title screen. Any late network response is ignored and will not overwrite the new dialogue, though the platform may already have received the score.

### Configure rankings and translations

Each key in `Scripts/Source/Configs/H5MotaBoards.lua` is sent verbatim as `ending`, and its function runs once at the start of settlement to return the integer submitted as `hp`. The template includes only the first entry below; the second shows how to add a custom ranking:

```lua
local boards = {
    H5MOTA_HP = function (scene)
        return scene:getPlayer().attributes.HP
    end,
    ["Gold"] = function (scene)
        return scene:getPlayer().attributes.GOLD
    end
}
return boards
```

Add display translations for these keys on the **H5MotaEndings** sheet of `Data/Locale/Locale.xlsx` and run **Export**:

- Untranslated keys appear as written, and the selection menu sorts entries by key.
- For example, the default entry displays **HP** in English and **生命榜** in Chinese while submitting `H5MOTA_HP` in both locales. Use `["生命榜"]` as the key if you want to submit `生命榜` verbatim.
- Braces in ranking keys and translations are shown literally rather than interpolated.

## Lua runtime API and custom flows

Every template exposes `local api = require("Global.H5Mota")`, which is active only in WebGL builds packaged with h5mota enabled. Default map scenes automatically report a new game on first entry and resume timing when loading a save without reporting another start on map transfers or loads. Call the timing functions directly only if you replace that scene flow.

| Call | Behaviour |
|---|---|
| `api.IsEnabled()` | Returns whether this build integrates h5mota. |
| `api.BeginGame(newGame, difficulty?, elapsedMs?)` | Starts timing from `elapsedMs` (missing, negative or non-finite values default to `0`, including on load). Only `newGame = true` reports a new game; `difficulty` defaults to the first configured difficulty name, or an empty string. |
| `api.GetPlayTime()` | Returns foreground play time in milliseconds for the current run, or `0` when disabled. |
| `api.EndGame()` | Stops timing and flushes accumulated play time while keeping the current run's elapsed time available for score submission. |
| `api.SubmitScore(fields)` | Submits one player-approved victory score; awaiting the returned `Engine.AsyncOperation` yields `"success"`, `"failed"`, `"unknown"` or `"disabled"`. Only one submission may be in flight at a time, and requests are never retried automatically. |

### Score submission fields

Pass a table with the following fields to `api.SubmitScore(fields)`:

| Field | Type | Requirement and default |
|---|---|---|
| `username` | `string` | Required. Pass `""` for anonymous submission. |
| `ending` | `string` | Required. Sent verbatim as the ending/ranking identifier. |
| `hp` | `integer` | Required. Primary score value. |
| `lv`, `atk`, `def`, `mdef`, `money`, `experience`, `steps`, `seed` | `integer` | Optional; each defaults to `0`. |
| `route` | `string` | Optional; omit or pass `""` for an unverified score. |

When integration is enabled, missing or non-string `username`, `ending` or `route` values (or non-integer numeric fields) raise an error before sending.

### Play-time tracking and persistence

- **Per-run elapsed time:** The game submits the current run's elapsed whole seconds as `totalTime` and stores elapsed milliseconds in saves under the game variable `H5MotaPlayMs`.
- **Cross-run accumulation:** Across runs, the browser accumulates foreground milliseconds in `localStorage` under `<APP_NAME>_totalTime`. Losing window focus or hiding the page pauses timing and flushes pending time.
- **Account sync:** Accumulated play time is synced to h5mota periodically (every 60 seconds) and on pause only when hosted on the `https://h5mota.com` origin with a signed-in account.

### Customise Source.GameClear

The Blueprint node [`GlobalFunctions.Scene.GameClear`](<../Lua and Blueprint Scripting/Node Functions/Scene.md#scene>) delegates to `Source.GameClear.Run()`.

- **Empty** and **Bullet Hell** complete immediately.
- **Magic Tower** runs the ranking selection and score submission flow described above.

You can replace `Scripts/Source/GameClear.lua` in your project with custom settlement UI or score collection as long as `Run()` returns an `Engine.AsyncOperation` that completes with `true`.
