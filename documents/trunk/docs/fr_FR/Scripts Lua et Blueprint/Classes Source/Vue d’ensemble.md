# Vue d’ensemble des classes Source

Les classes Lua `Source.*` de base sont fournies dans le modèle de projet Vide sous `Scripts/Source/`. Les modèles de jeu étendent ou remplacent ces classes et ajoutent les leurs — voir [Vue d’ensemble de Tour magique](<../../Modèles de jeu/Tour magique/Vue d’ensemble.md>) pour `Battler`, `MotaActor`, `ConditionalActor`, `Enemy`, `Item`, `Equip`, `DoorBase`, `Teleporter`, `ChildActorComponent`, `Gameplay` ainsi que les versions étendues de `Player` et `SceneMap`.

## Classes de base

| Classe | Hérite de | Responsabilité | Page |
|---|---|---|---|
| `Source.MapActors.Player` | `Engine.Actor` | Acteur joueur stationnaire minimal prenant en charge le placement et la persistance de position | [Player.md](<Player.md>) |
| `Source.Scenes.SceneMap` | `Source.Scenes.MapSceneBase` | Scène de carte de base hébergeant `GameInstance`, `MapSession`, `SaveWindows`, `Environment` et `LiveDebug` | [SceneMap.md](<SceneMap.md>) |