# GlobalFunctions.Scene

`GlobalFunctions.Scene` gère les transferts de carte, les minuteries, les caméras, le terrain, la création des acteurs et l’enregistrement des changements de carte.

**Source des métadonnées :** `Scripts/GlobalFunctions/Scene_meta.lua`

## Scene

### Fonctions et événements

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `GotoMap` | `mapPath: string = ""`, `blockTransition: bool = false`, `position: sf.Vector2i` | — | Transfère vers `position` sur `mapPath`. Les métadonnées `Transfer` relient `position` à `mapPath`. |
| `GameClear` | — | `Engine.AsyncOperation` | Latent. Branche : `Finished` (`true`). Exécute la séquence de victoire du projet sans changer de scène ; [l’implémentation par défaut](<../../Guide de l’éditeur/Intégration de l’API h5mota.md#personnaliser-sourcegameclear>) termine immédiatement lorsque l’intégration h5mota est désactivée. |
| `AddTimer` | `interval: float`, `blocking: bool = false` | `Engine.AsyncOperation` | Latent. Branche : `TimeUp` (`true`). Attend `interval` secondes. |
| `LockCamera` | — | — | Active immédiatement le [suivi du joueur](<../Modules globaux et Core/Core Modules/GlobalCore/Caméra et focus.md#camera>). |
| `UnlockCamera` | — | — | Arrête le suivi automatique pour permettre le déplacement manuel de la caméra. |
| `AttachCamera` | `actor: Engine.Actor` | — | Suit immédiatement `actor` avec les mêmes limites de viewport que `LockCamera`. |
| `MoveCamera` | `delta: sf.Vector2f` | — | Déplace la vue de `delta` dans les limites extérieures de la carte ou du monde. |
| `CreateActorFromBPPath` | `bpPath: string = ""`, `layerName: string = "default"`, `position: sf.Vector2i`, `tag: string = ""`, `emitCreateEvent: bool = true` | `actor: Engine.Actor` | Sélecteur de classe Blueprint sur `bpPath` (`BlueprintClassVars`). Crée un acteur sur `layerName`. |
| `CreateActorFromBPPathWithDefaults` | `bpPath: string = ""`, `defaults: any = {}`, `layerName: string = "default"`, `position: sf.Vector2i`, `tag: string = ""`, `emitCreateEvent: bool = true` | `actor: Engine.Actor` | Sélecteur de classe Blueprint sur `bpPath` (`BlueprintClassVars`). Crée un acteur avec des valeurs par défaut remplacées. |
| `DestroyTerrain` | `layerName: string`, `position: sf.Vector2i`, `tileID: any` | — | Détruit une tuile de terrain sur `layerName` à `position`. |
| `DestroyTerrainList` | `layerName: string`, `positions: sf.Vector2i[] = {}`, `tileID: any` | — | Détruit les tuiles de terrain sur `layerName` à chaque position de `positions`. |
| `GetTerrainTile` | `layerName: string`, `position: sf.Vector2i` | `tileID: any` | Pure. Renvoie l’ID de tuile sur `layerName` à `position`. |
| `GetTerrainTilePositions` | `layerName: string`, `tileID: any` | `positions: sf.Vector2i[]` | Pure. Renvoie toutes les positions de `layerName` correspondant à `tileID`. |
| `RecordAddedActor` | `actor: Engine.Actor` | — | Enregistre `actor` comme nouvelle racine s’il possède un tag de carte et n’a pas de parent. |
| `SelfRecordAdded` | — | — | Applique les mêmes critères de racine et de tag à l’acteur propriétaire du graphe. |
| `RecordActorPosition` | `actor: Engine.Actor` | — | Enregistre la position actuelle de `actor` dans la persistance de carte. |
| `SelfRecordActorPosition` | — | — | Enregistre la position de l’acteur propriétaire du graphe actuel dans la persistance de carte. |
| `RecordDestroyedActor` | `actor: Engine.Actor` | — | Consigne la destruction de `actor` en laissant l’instance en jeu. |
| `SelfRecordDestroyed` | — | — | Consigne la destruction du propriétaire du graphe en laissant l’instance en jeu. |
| `RecordAndDestroyActor` | `actor: Engine.Actor` | — | Enregistre `actor` comme détruit, puis le détruit. |
| `SelfRecordAndDestroy` | — | — | Enregistre l’acteur propriétaire du graphe actuel comme détruit, puis le détruit. |

Les nœuds ci-dessus utilisent les tags de carte pour les acteurs ordinaires. Pour les [enfants du joueur](<../Gameplay par défaut/Données d’exécution, configuration et sauvegardes.md#persistance-des-acteurs-enfants>), le jeu enregistre automatiquement les décalages et associe les destructions au membre concerné.

### Destinations de carte du monde de GotoMap

`GotoMap` accepte les cartes ordinaires, les manifestes de carte du monde et les cartes enfants placées. Les positions issues d’un manifeste sont des coordonnées du monde, tandis que celles d’une carte enfant sont locales. `GotoMap` échoue sur les cartes enfants non placées, les données invalides et les positions hors limites. L’entrée dans une carte du monde attend que la fenêtre d’affichage cible soit complète. `blockTransition` ne saute que le masque visuel, pas les vérifications de disponibilité.
