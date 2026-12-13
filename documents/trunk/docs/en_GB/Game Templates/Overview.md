# Game Templates

Game templates provide optional gameplay content that layers on top of the **Empty** base project during [project creation](<../Getting Started/Project Templates.md>). The **Empty** template supplies the shared runtime, title, settings, save/load and fullscreen map foundations documented in [Editor User Guide](<../Editor User Guide/Start Page Workspace and Shortcuts.md>) and [Lua and Blueprint Scripting](<../Lua and Blueprint Scripting/Lua Runtime and Modules.md>). This chapter covers the specialised gameplay templates built on that base.

Each gameplay template adds its own `Assets`, `Data` and `Scripts` files and replaces matching base relative paths as whole files, including JSON maps and shared `Source.*` entry points such as `Source.MapActors.Player`, `Source.GameInstance` and `Source.Scenes.SceneMap`.

The editor applies only the chosen template; when **Include Server** is selected, it also overlays that template's `Server/lua/` scripts onto the base server. **Magic Tower** and **Bullet Hell** each maintain their own leaderboard modules and `Scripts/Common/` enums, while any new template starts from the **Empty** base (plus the base server when selected).

## Available templates

| Template | Summary | Start here |
|---|---|---|
| **Magic Tower** | Playable top-down tower RPG with grid movement, four-way A* pathfinding, turn-based battle resolution, General Data schemas, HUD, shops, dialogue, floor teleporters and sample maps. | [Magic Tower Overview](<Magic Tower/Overview.md>) |
| **Bullet Hell** | Playable vertical shooter (**Starfall**) with two stages, free movement, automatic fire, timed weapon upgrades, data-driven bullet patterns and boss encounters. | [Bullet Hell](<Bullet Hell.md>) |

## Online leaderboards

**Magic Tower** and **Bullet Hell** each maintain an independent leaderboard that appears whenever [**Run Local Server**](<../Simple Server/Deployment and Editor Settings.md#configure-the-development-client>) is enabled in Debug or [server integration is configured for a packaged client](<../Simple Server/Deployment and Editor Settings.md#configure-a-packaged-client>), and stays hidden when server integration is disabled. Select **Include Server** when creating the project to copy the matching server scripts.

On a new player's first leaderboard request, the client calls `Guest.Register`: the server generates a random user ID and login token, stores only a hash of the token and binds the account to the connection. The client saves both values to `Guest.json` in the application's user data directory, independently of save slots. Keep this file private — losing it means losing access to that guest identity. Subsequent connections verify the saved token through `Guest.Login`, and reconnecting re-authenticates automatically without replaying an interrupted submission.

`Leaderboard.GetTop` and `Leaderboard.Submit` both require a bound account. The server retains each player's highest non-negative integer score and returns both the personal best and the top ten entries, sorted from highest to lowest with ties broken by full user ID in ascending order. The UI displays only the last eight characters of each ID and highlights the current player's row. Because these samples trust the score reported by the client, a modified client can submit arbitrary values.

To customise authentication or leaderboard logic, edit `Scripts/Source/Net/Guest.lua`, `Scripts/Source/Net/Leaderboard.lua`, `Server/lua/Guest.lua` and `Server/lua/Leaderboard.lua`. The [shared enums](<../Simple Server/Deployment and Editor Settings.md#shared-lua-modules>) define the module and RPC names, network error codes, leaderboard types and submission results.
