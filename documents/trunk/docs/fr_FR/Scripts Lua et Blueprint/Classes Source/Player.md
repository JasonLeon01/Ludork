# Source.MapActors.Player

La base de projet Vide fournit une classe `Source.MapActors.Player` minimale et stationnaire afin qu’un projet puisse placer, afficher et persister un acteur joueur sans imposer de mécaniques de déplacement, de combat ni d’inventaire. Le modèle Tour magique remplace ce module par une implémentation complète de Character et de Battler ; voir [Tour magique : Source.MapActors.Player](<../../Modèles de jeu/Tour magique/Classes Source/Player.md>).

**Source de métadonnées :** `Scripts/Source/MapActors/Player_meta.lua`

**Hérite de :** [`Engine.Actor`](<../Modules globaux et Core/Core Modules/Engine/Types de gameplay.md#actor>)

## Propriétés

| Champ | Type | Par défaut | Notes |
|---|---|---|---|
| `ID` | `string` | `"Player"` | Clé de joueur stable utilisée par `Source.MapGameInstance` et les enregistrements de sauvegarde. |

## API runtime Lua

Les méthodes d’instance omettent le récepteur implicite `self` (`Source.MapActors.Player`) ; les fonctions statiques s’appellent directement sur `Player`.

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `InitPlayer` | `path: string` | `Source.MapActors.Player` | Statique. Construit un Player à partir d’un chemin de classe Blueprint et l’enregistre sur l’instance. |
| `FromDict` | `data: SaveData` | `Source.MapActors.Player` | Statique. Reconstruit le Player depuis les champs enregistrés `playerClass`, `tag` et `position`. |
| `asDict` | — | `SaveData` | Sérialise `{ playerClass, tag, position }` pour `Source.MapGameInstance`. Lors de la sauvegarde du groupe, `SaveCodec` ajoute le [champ facultatif `childActors`](<../Gameplay par défaut/Données d’exécution, configuration et sauvegardes.md#persistance-des-acteurs-enfants>) à la fiche du joueur. |
| `getClassPath` | — | `string` | Renvoie le chemin de classe Blueprint reconstructible. |
| `setClassPath` | `path: string` | — | Définit le chemin de classe Blueprint reconstructible. |
