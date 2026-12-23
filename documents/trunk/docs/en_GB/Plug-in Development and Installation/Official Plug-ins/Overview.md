# Official Plug-ins Overview

Ludork ships official C# plug-ins for localisation, map generation, Blueprint authoring and resource management. Their source directories under `Plugins/` also serve as reference implementations of the public plug-in API.

## Included plug-ins

| Plug-in | Purpose |
|---|---|
| [Official Locale Tools](<Locale Tools.md>) | Opens the translation workbook, provides editor text hints and exports Lua language catalogues |
| [Official Random Map](<Random Map.md>) | Generates terrain or previews and applies a Magic Tower layout with Actors using local MapML models |
| [Official Mota Map Fill](<Mota Map Fill.md>) | Populates map regions with doors, enemies and rewards using a saved player's battle damage |
| [Official Blueprint AI](<Blueprint AI.md>) | Discusses one existing Blueprint and applies a validated, reviewable proposal as a single Undo step |
| [Official Resource Cleanup](<Resource Cleanup.md>) | Finds statically unreferenced resources, protects keep-listed paths and moves confirmed candidates to the system Trash |
| [Official General Data Blueprint Export](<General Data Blueprint Export.md>) | Creates missing Actor Blueprints for General Data members |

For workbook authoring, Export integration and runtime `{ID}` resolution with Official Locale Tools, see [Game Localisation Workflow](<Game Localisation Workflow.md>).

## Installation and management

See [Installing and Managing Plug-ins](<../Installing and Managing Plug-ins.md>) for installer options, command-line installation, restart requirements, status diagnostics and retained data.

> **Warning:** Installing the official plug-ins replaces all existing global and project plug-ins, their registries and their data on every platform. Close Ludork and back up anything you need before installing.
