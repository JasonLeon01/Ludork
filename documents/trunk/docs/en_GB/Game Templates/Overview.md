# Game Templates

Game templates provide optional gameplay content that layers on top of the **Empty** base project during [project creation](<../Getting Started/Project Templates.md>). The **Empty** template supplies the shared runtime, title, settings, save/load and fullscreen map foundations documented in [Editor User Guide](<../Editor User Guide/Start Page Workspace and Shortcuts.md>) and [Lua and Blueprint Scripting](<../Lua and Blueprint Scripting/Lua Runtime and Modules.md>). This chapter covers the specialised gameplay templates built on that base.

Each gameplay template adds its own `Assets`, `Data` and `Scripts` files and replaces matching base relative paths as whole files, including JSON maps and shared `Source.*` entry points such as `Source.MapActors.Player`, `Source.GameInstance` and `Source.Scenes.SceneMap`.

## Available templates

| Template | Summary | Start here |
|---|---|---|
| **Magic Tower** | Playable top-down tower RPG with grid movement, four-way A* pathfinding, turn-based battle resolution, General Data schemas, HUD, shops, dialogue, floor teleporters and sample maps. | [Magic Tower Overview](<Magic Tower/Overview.md>) |
| **Bullet Hell** | Playable vertical shooter (**Starfall**) with two stages, free movement, automatic fire, timed weapon upgrades, data-driven bullet patterns and boss encounters. | [Bullet Hell](<Bullet Hell.md>) |
