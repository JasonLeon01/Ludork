# GlobalFunctions.GameMap

`GlobalFunctions.GameMap` fournit des nœuds purs pour rechercher des acteurs et le joueur principal sur la carte active.

**Source des métadonnées :** `Scripts/GlobalFunctions/GameMap_meta.lua`

## GameMap

### Fonctions et événements

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `GetActorByTag` | `tag: string` | `actor: Engine.Actor` | Pure. Renvoie l’acteur correspondant à `tag` sur la carte active. |
| `GetAllActors` | — | `actors: Engine.Actor[]` | Pure. Renvoie tous les acteurs de la carte active. |
| `GetPlayer` | — | `player: Source.MapActors.Player` | Pure. Renvoie l’acteur Player principal. |
