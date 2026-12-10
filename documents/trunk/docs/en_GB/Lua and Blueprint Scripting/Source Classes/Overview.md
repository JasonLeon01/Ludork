# Source Classes Overview

The base `Source.*` Lua classes ship in the Empty project template under `Scripts/Source/`. Gameplay templates extend or replace these classes and add their own — see [Magic Tower Source Classes](<../../Game Templates/Magic Tower/Overview.md>) for `Battler`, `MotaActor`, `ConditionalActor`, `Enemy`, `Item`, `Equip`, `DoorBase`, `Teleporter`, `ChildActorComponent`, `Gameplay` and Magic Tower's extended `Player` and `SceneMap`.

## Base classes

| Class | Inherits | Responsibility | Page |
|---|---|---|---|
| `Source.MapActors.Player` | `Engine.Actor` | Minimal stationary player Actor supporting placement and save-position persistence | [Player.md](<Player.md>) |
| `Source.Scenes.SceneMap` | `Source.Scenes.MapSceneBase` | Base map Scene hosting `GameInstance`, `MapSession`, `SaveWindows`, `Environment` and `LiveDebug` | [SceneMap.md](<SceneMap.md>) |
