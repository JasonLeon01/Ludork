# Source.Scenes.SceneMap

Dans la base de projet Vide, `Source.Scenes.SceneMap` hérite directement de `Source.Scenes.MapSceneBase` (`Scripts/Source/Scenes/MapSceneBase.lua`) pour charger les cartes ordinaires et les mondes composites, lier le Player et la `GameInstance` actifs et fournir les fenêtres de sauvegarde (`S`) et de chargement (`L`). Les modèles de jeu étendent ou remplacent `SceneMap` avec leurs propres contrôles et fenêtres ; voir [Tour magique : Source.Scenes.SceneMap](<../../Modèles de jeu/Tour magique/Classes Source/SceneMap.md>). [Tir en barrage](<../../Modèles de jeu/Tir en barrage.md#scripts-effets-et-hud>) étend cette base pour gérer la progression des vagues, la simulation des projectiles et son HUD.

**Sources de métadonnées :** `Scripts/Source/Scenes/MapSceneBase_meta.lua`, `Scripts/Source/Scenes/SceneMap_meta.lua`

**Hérite de :** `Source.Scenes.MapSceneBase` → [`GlobalCore.SceneBase`](<../Modules globaux et Core/Core Modules/GlobalCore/Scènes et système.md#scenebase>)

## Services de scène

`MapSceneBase` possède `inst` (`Source.GameInstance`, héritant de `Source.MapGameInstance`) et `player`, expose `getGameInstance()`, `getPlayer()` et `getGameMap()`, et coordonne ces modules partagés :

| Module | Responsabilité |
|---|---|
| `Source.Scenes.SceneMap.MapSession` | Carte chargée, chemin de carte, `Source.SceneComponents.MapBuilder`, transferts en file d’attente et commandes de persistance de carte/monde. |
| `Source.Scenes.SceneMap.SaveWindows` | Handles paresseux de la fenêtre Save/Load (`openSaveUI`, `openLoadUI`) et requêtes différées de sauvegarde/chargement. |
| `Source.Scenes.SceneMap.Environment` | BGM/BGS de carte, filtres audio, réglages de panorama, restauration au retour de scène et transitions de lumière ambiante de monde. |

`MapSceneBase:onEnter()` affiche le [joystick virtuel](<../Gameplay par défaut/Fenêtres, menus, entrées et contrôles.md#joystick-virtuel>) s’il est disponible et `MapSceneBase:onQuit()` le masque. Si vous redéfinissez ces méthodes, appelez celles de la classe de base.

## Fonctions

Les méthodes d’instance omettent le récepteur implicite `self` (`Source.Scenes.MapSceneBase` / `Source.Scenes.SceneMap`), que les nœuds Blueprint exposent comme première broche cible.

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getGameMap` | — | `gameMap: Global.GameMap` | Pure. Renvoie la `GameMap` chargée ou un `WorldGameMap` compatible. |
| `peekGameMap` | — | `Global.GameMap \| nil` | Lua uniquement. Renvoie la carte chargée ou `nil` si elle est indisponible. Utilisez `getGameMap()` si la carte doit être chargée. |
| `applyLoadedGame` | `inst: Source.GameInstance` | — | Relie le joueur et les fenêtres depuis `inst` et force un rechargement de carte. |
| `recordAddedActor` | `actor: Engine.Actor` | — | Enregistre un acteur racine doté d’un tag de carte. Les enfants rattachés sont ignorés. |
| `recordActorPosition` | `actor: Engine.Actor`, `position: sf.Vector2i = nil` | — | Enregistre la position actuelle de l’acteur, ou `position` lorsqu’elle est fournie. Pour un [enfant du joueur](<../Gameplay par défaut/Données d’exécution, configuration et sauvegardes.md#persistance-des-acteurs-enfants>), la sauvegarde retient son décalage relatif réel, même si vous indiquez une case. |
| `recordDestroyedActor` | `actor: Engine.Actor` | — | Consigne la destruction et laisse l’acteur en jeu. |

## Pile de scènes et comportement en monde composite

- **Remplacement de carte et sortie de scène** : annulent les transferts en attente et les minuteries de scène, et écartent les requêtes différées de sauvegarde/chargement. Empiler une autre scène arrête la BGM/BGS de la carte et efface la météo et le panorama ; `SceneManager.popScene()` restaure l’audio et le panorama configurés sans recharger la carte ni répéter l’`onCreate` des acteurs.
- **Mondes composites** : `gotoMapAndPos(mapPath, pos, blockTransition?)` accepte des coordonnées monde pour un manifeste `_world.json` ou des coordonnées locales pour un enfant placé et enregistre le manifeste comme carte du joueur principal. Pour un tag de carte ordinaire, `recordDestroyedActorTag` écarte l’arbre résident sans charger les régions absentes. Pour [un enfant du joueur](<../Gameplay par défaut/Données d’exécution, configuration et sauvegardes.md#persistance-des-acteurs-enfants>), l’appel consigne la destruction pour le membre actif et laisse l’arbre en jeu.
