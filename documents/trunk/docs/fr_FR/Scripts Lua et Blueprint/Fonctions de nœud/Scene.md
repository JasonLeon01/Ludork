# GlobalFunctions.Scene

`GlobalFunctions.Scene` fournit des nœuds de Blueprint pour les transferts de carte, les minuteries, les tutoriels, les dialogues et les fenêtres de boutique, le contrôle de la caméra, l’édition du terrain, la création dynamique d’acteurs et les enregistrements de persistance.

**Source des métadonnées :** `Scripts/GlobalFunctions/Scene_meta.lua`

## Scene

### Fonctions et événements

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `GotoMap` | `mapPath: string = ""`, `blockTransition: bool = false`, `position: sf.Vector2i` | — | Transfère vers `position` sur `mapPath`. Les métadonnées `Transfer` relient `position` à `mapPath`. |
| `GameOver` | — | — | Déclenche la séquence de Game Over. |
| `AddTimer` | `interval: float`, `blocking: bool = false` | `Engine.AsyncOperation` | Latent. Branche : `TimeUp` (`true`). Attend `interval` secondes. |
| `ShowEnemyBook` | — | — | Ouvre la fenêtre du manuel des monstres lorsque c’est autorisé. |
| `ShowTutorial` | `key: string` | `Engine.AsyncOperation` | Latent. Branche : `Finished` (`true`). Affiche le tutoriel configuré pour `key`. |
| `ShowMessageByTag` | `name: string`, `message: string`, `refActorTag: string = ""` | `Engine.AsyncOperation` | Latent. Branche : `FinishedDialogue` (`true`). Affiche un message de dialogue positionné par rapport à l’acteur correspondant à `refActorTag`. |
| `ShowMessage` | `name: string`, `message: string`, `actor: Engine.Actor` | `Engine.AsyncOperation` | Latent. Branche : `FinishedDialogue` (`true`). Affiche un message de dialogue positionné par rapport à `actor`. |
| `ShowVoiceMessageByTag` | `name: string`, `message: string`, `voiceFileName: string`, `refActorTag: string = ""` | `Engine.AsyncOperation` | Latent. Branche : `FinishedDialogue` (`true`). Chemin (`voiceFileName`) : `/Game/Assets/Voices`. |
| `ShowVoiceMessage` | `name: string`, `message: string`, `voiceFileName: string`, `refActor: Engine.Actor`, `minDistance: float = 64` | `Engine.AsyncOperation` | Latent. Branche : `FinishedDialogue` (`true`). Chemin (`voiceFileName`) : `/Game/Assets/Voices`. |
| `ShowSelection` | `name: string = ""`, `options: string[] = {}`, `refActorTag: string = ""`, `allowCancel: bool = true` | `Engine.AsyncOperation` | Latent. Branches : `Selected0` (`0`), `Selected1` (`1`), `Selected2` (`2`), `Selected3` (`3`), `Cancelled` (`-1`). |
| `ShowRefSelection` | `name: string = ""`, `options: string[] = {}`, `refActor: Engine.Actor`, `allowCancel: bool = true` | `Engine.AsyncOperation` | Latent. Branches : `Selected0` (`0`), `Selected1` (`1`), `Selected2` (`2`), `Selected3` (`3`), `Cancelled` (`-1`). |
| `LockCamera` | — | — | Verrouille la caméra de la scène. |
| `UnlockCamera` | — | — | Déverrouille la caméra de la scène. |
| `AttachCamera` | `actor: Engine.Actor` | — | Attache la caméra de la scène à `actor`. |
| `MoveCamera` | `delta: sf.Vector2f` | — | Déplace la caméra de la scène de `delta`. |
| `RecordTelepoint` | `mapPath: string = ""`, `x: int = 0`, `y: int = 0`, `tag: string = ""` | — | Enregistre une destination de téléporteur d’étage sur `mapPath`. |
| `CreateActorFromBPPath` | `bpPath: string = ""`, `layerName: string = "default"`, `position: sf.Vector2i`, `tag: string = ""`, `emitCreateEvent: bool = true` | `actor: Engine.Actor` | Sélecteur de classe Blueprint sur `bpPath` (`BlueprintClassVars`). Crée un acteur sur `layerName`. |
| `CreateActorFromBPPathWithDefaults` | `bpPath: string = ""`, `defaults: any = {}`, `layerName: string = "default"`, `position: sf.Vector2i`, `tag: string = ""`, `emitCreateEvent: bool = true` | `actor: Engine.Actor` | Sélecteur de classe Blueprint sur `bpPath` (`BlueprintClassVars`). Crée un acteur avec des valeurs par défaut remplacées. |
| `DestroyTerrain` | `layerName: string`, `position: sf.Vector2i`, `tileID: any` | — | Détruit une tuile de terrain sur `layerName` à `position`. |
| `DestroyTerrainList` | `layerName: string`, `positions: sf.Vector2i[] = {}`, `tileID: any` | — | Détruit les tuiles de terrain sur `layerName` à chaque position de `positions`. |
| `GetTerrainTile` | `layerName: string`, `position: sf.Vector2i` | `tileID: any` | Pure. Renvoie l’ID de tuile sur `layerName` à `position`. |
| `GetTerrainTilePositions` | `layerName: string`, `tileID: any` | `positions: sf.Vector2i[]` | Pure. Renvoie toutes les positions de `layerName` correspondant à `tileID`. |
| `RecordAddedActor` | `actor: Engine.Actor` | — | Enregistre `actor` comme ajouté dans la persistance de carte. |
| `SelfRecordAdded` | — | — | Enregistre l’acteur propriétaire du graphe actuel comme ajouté dans la persistance de carte. |
| `RecordActorPosition` | `actor: Engine.Actor` | — | Enregistre la position actuelle de `actor` dans la persistance de carte. |
| `SelfRecordActorPosition` | — | — | Enregistre la position de l’acteur propriétaire du graphe actuel dans la persistance de carte. |
| `RecordDestroyedActor` | `actor: Engine.Actor` | — | Enregistre `actor` comme détruit dans la persistance de carte sans le détruire. |
| `SelfRecordDestroyed` | — | — | Enregistre l’acteur propriétaire du graphe actuel comme détruit dans la persistance de carte. |
| `RecordAndDestroyActor` | `actor: Engine.Actor` | — | Enregistre `actor` comme détruit, puis le détruit. |
| `SelfRecordAndDestroy` | — | — | Enregistre l’acteur propriétaire du graphe actuel comme détruit, puis le détruit. |
| `OpenPlayerName` | — | `Engine.AsyncOperation` | Latent. Branche : `Closed` (`true`). Ouvre la fenêtre de renommage du joueur. |
| `OpenShop` | `items: string[] = {}`, `canSell: bool = true`, `actor: Engine.Actor = nil` | `Engine.AsyncOperation` | Latent. Branche : `Closed` (`true`). Ouvre une fenêtre de boutique d’objets. |
| `OpenAttrShop` | `actor: Engine.Actor`, `shopName: string = ""`, `shopDescription: string = ""`, `abilities: any = {}`, `price: any = 0`, `priceIncrement: int = 1`, `moneyName: string = "GOLD"` | `Engine.AsyncOperation` | Latent. Branche : `Closed` (`true`). Ouvre une fenêtre de boutique d’attributs pour `actor`. |
| `OpenAttrShopByTag` | `actorTag: string = ""`, `shopName: string = ""`, `shopDescription: string = ""`, `abilities: any = {}`, `price: any = 0`, `priceIncrement: int = 1`, `moneyName: string = "GOLD"` | `Engine.AsyncOperation` | Latent. Branche : `Closed` (`true`). Ouvre une fenêtre de boutique d’attributs pour l’acteur correspondant à `actorTag`. |

### Attente et résultats en Lua

Les fonctions latentes renvoient `Engine.AsyncOperation` ; voir [Tâches asynchrones Lua](<../../Premiers pas/Ludork Lua avancé.md>) pour l’attente séquentielle. Les tutoriels, les messages, les minuteries et les opérations de fermeture de fenêtre se terminent avec `true`. Les sélections renvoient un index à partir de zéro, ou `-1` lorsque le joueur annule ; cette annulation emprunte la sortie Blueprint `Cancelled` au lieu d’annuler l’opération.

Les messages et les fenêtres se terminent après leur animation de fermeture. Un nouveau message ou une nouvelle sélection annule l’opération de dialogue précédente ; rouvrir une boutique remplace son opération, tandis que les requêtes répétées effectuées pendant que la fenêtre de nom du joueur est ouverte partagent une seule opération. La lecture vocale s’arrête lorsque son dialogue se termine ou est annulé. Le nettoyage de la scène et de la carte suit [SceneMap](<../Classes Source/SceneMap.md#opérations-de-script-et-cycle-de-vie>).

### Acteurs de boutique

`OpenShop(items, canSell, actor?)` utilise son acteur facultatif pour identifier une visite de boutique. Lorsqu’il est omis dans un Blueprint, le nœud utilise le propriétaire du graphe actuel si celui-ci est un acteur. Les appelants Lua directs fournissent l’acteur de boutique comme troisième argument pour enregistrer l’ouverture. `OpenAttrShop` utilise son argument `actor`, et `OpenAttrShopByTag` résout cet acteur sur la carte actuelle. Un acteur sans identité de carte ne crée pas d’enregistrement. Ces nœuds se terminent avec `Closed` ; voir [Boutiques visitées](<../Gameplay par défaut/Fenêtres, menus, entrées et contrôles.md#boutiques-visitées>) pour le comportement d’enregistrement et d’accès à distance.

### Destinations de carte du monde de GotoMap

`GotoMap` accepte les cartes ordinaires, les manifestes de carte du monde et les cartes enfants placées. Les positions issues d’un manifeste sont des coordonnées du monde, tandis que celles d’une carte enfant sont locales. `GotoMap` échoue sur les cartes enfants non placées, les données invalides et les positions hors limites. L’entrée dans une carte du monde attend que la fenêtre d’affichage cible soit complète. `blockTransition` ne saute que le masque visuel, pas les vérifications de disponibilité.

### ShowEnemyBook

`ShowEnemyBook()` ouvre le manuel des monstres de la carte actuelle lorsque le joueur le possède et que la scène autorise l’ouverture d’une fenêtre superposée.

### Tutoriels

`ShowTutorial(key)` affiche le guide configuré et se termine avec `true` après confirmation. Les requêtes en attente pour la même clé partagent une opération, même si la clé a déjà été enregistrée ; sinon, les clés déjà enregistrées se terminent immédiatement. Les clés différentes font la queue dans l’ordre, et les clés inconnues lèvent une erreur.

Lorsqu’une requête arrive en tête de la file, un texte localisé vide (`""`) saute la présentation et l’enregistrement et se termine par `Finished`. Les règles d’enregistrement sont décrites dans [Sauvegardes](<../Gameplay par défaut/Données d’exécution, configuration et sauvegardes.md#sauvegardes>).

Les Blueprints choisissent les clés de tutoriel et leur ordre ; voir [Introduction de carte](<../Gameplay par défaut/Fenêtres, menus, entrées et contrôles.md#introduction-de-carte>) pour la configuration de `Map_01`.

### OpenPlayerName

`OpenPlayerName()` ouvre la fenêtre de renommage du joueur principal. `Closed` reprend après l’animation de fermeture, que le renommage soit confirmé ou annulé.
