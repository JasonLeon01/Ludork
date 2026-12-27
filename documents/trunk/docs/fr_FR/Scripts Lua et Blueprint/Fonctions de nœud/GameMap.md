# GlobalFunctions.GameMap

`GlobalFunctions.GameMap` permet de rechercher les acteurs et le joueur principal et de contrôler les calques de la carte active.

**Source des métadonnées :** `Scripts/GlobalFunctions/GameMap_meta.lua`

## GameMap

### Fonctions et événements

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `GetCurrentGameMap` | — | `map: Global.GameMap.GameMap?` | Pure. Renvoie la carte active ou le monde composite. Renvoie `nil` en l’absence de scène, hors d’une scène de carte, avant le chargement ou après le déchargement. |
| `GetActorByTag` | `tag: string` | `actor: Engine.Actor` | Pure. Renvoie l’acteur correspondant à `tag` sur la carte active. |
| `GetAllActors` | — | `actors: Engine.Actor[]` | Pure. Renvoie tous les acteurs de la carte active. |
| `GetPlayer` | — | `player: Source.MapActors.Player` | Pure. Renvoie l’acteur Player principal. |
| `IsLayerVisible` | `layerName: string` | `visible: bool` | Pure. |
| `SetLayerVisible` | `layerName: string`, `visible: bool` | — | Exécution (`default`). |

Reliez la sortie `map` de `GetCurrentGameMap` à la broche cible des méthodes de [GameMap](<../Modules globaux et Core/Global APIs/GameMap.md#gamemap>), par exemple `pickInstanceAtScreenPosition`.

Sur une carte ordinaire, reliez un événement d’acteur à `SetLayerVisible`. Réglez `layerName` sur `bridge` et `visible` sur `false` pour masquer le calque du pont. Passez `true` pour le réafficher. `IsLayerVisible` lit son état actuel. Les deux nœuds lèvent une erreur si le calque est introuvable. Pour les effets sur les interactions et les sauvegardes, voir [Visibilité des calques en jeu](<../Modules globaux et Core/Global APIs/GameMap.md#visibilité-des-calques-en-jeu>).
