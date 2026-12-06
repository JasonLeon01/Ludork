# Engine : Types de gameplay

Cette page documente les types d’objets de gameplay principaux sous `Engine` : `Actor`, `BPBase`, `Character`, `Component`, `BillboardComponent` et `LightComponent`. Les tables de méthodes d’instance omettent le receveur implicite `self`, exposé comme première broche de cible Blueprint ; les méthodes statiques et les événements n’ont pas de receveur.

## Actor

Entité de carte de base possédant une transformation, un sprite, un matériau, un itinéraire de déplacement, une hiérarchie, un graphe Blueprint et des composants attachés.

- **Matériaux :** `material` référence une ressource de matériau 2D formelle et `materialParameters` stocke les remplacements propres à chaque acteur. Changer de matériau efface les anciens remplacements, et les écritures de paramètres sont validées contre la ressource sélectionnée ; voir [Ressources de matériau](<Cartes et matériaux.md#ressources-de-matériau>) pour les chemins, les valeurs par défaut, l’éclairage et le masquage.
- **Limites du matériau :** `getMaterialBounds()`, réservé à Lua (`metadata = false`), renvoie les limites visuelles en espace monde, incluant le déplacement maximal de sommets déclaré par le matériau et la transformation de l’acteur. Les effets de capture utilisent ces limites pour éviter de rogner les pixels déplacés, sans modifier les limites de collision ni les cellules de carte occupées.
- **Hiérarchie et graphe Blueprint :** `collectTree()` (`metadata = false`) renvoie un instantané en parcours en largeur, racine en premier, qui préserve l’ordre des enfants et leur propriété, et lève une erreur en cas de doublons ou de cycles. `setGraph` stocke une instance d’`Engine.Graph` (renvoyée par `getGraph`) ; passer `nil` l’efface.
- **Visibilité :** `visible` vaut `true` par défaut (`getVisible()` le lit ; `isVisibleInHierarchy()` vérifie aussi chaque ancêtre). Un acteur invisible conserve son instance, son cycle de vie et son comportement de Tick, mais ignore le dessin, les lumières attachées et le blocage de lumière, la collision, le chevauchement et l’obstruction à la recherche de chemin.
- **Écritures de visibilité hiérarchique :** `setVisible(value, applyToChildren = true)` met à jour par défaut les indicateurs propres des descendants ; passez `false` pour les préserver tout en soumettant le sous-arbre à la visibilité du parent. L’affectation directe ne met à jour que l’indicateur propre de l’acteur.
- **Requêtes d’emprise :** `getOccupiedMapCellsAtMapPosition(mapPosition)` calcule l’emprise de l’acteur placée à `mapPosition * CellSize`, en conservant l’origine, la translation, la rotation et l’échelle actuelles, mais en excluant le décalage de déplacement à l’intérieur de la cellule (des limites vides renvoient la cellule demandée). `getOccupiedMapCells()` sans argument renvoie l’emprise réelle, y compris les cellules traversées en cours de pas.
- **Chemin de texture dans l’éditeur :** `texturePath` stocke un chemin `/Game/Assets/...`, en ouvrant `Assets/Characters` par défaut. La case à cocher **Depuis le tileset** indique si le chemin se trouve sous `/Game/Assets/Tilesets` : la cocher réécrit `/Game/Assets/Characters/...` vers le chemin relatif correspondant sous `/Game/Assets/Tilesets`, la décocher restaure `/Game/Assets/Characters`, et la réouverture de l’acteur restaure la case à cocher d’après le chemin stocké.

### Itinéraires et durée de vie des opérations

`actor:setRoute(route)` renvoie une `Engine.AsyncOperation` qui émet `0` au démarrage et se termine avec `1` lorsque l’itinéraire et le déplacement en cours sont terminés. Le nœud Blueprint natif `setRoute` poursuit immédiatement par `default` ; utilisez les [nœuds Movement](<../../../Fonctions de nœud/Movement.md>) pour les branches `Started` / `Finished`.

- **Déclencheurs d’annulation :** démarrer un nouvel itinéraire, appeler `stop()`, désactiver le déplacement, détruire l’acteur ou changer sa carte annule toute opération d’itinéraire inachevée.
- **Pas interrompus :** `stop()` et `setMoveEnabled(false)` calent l’acteur sur la cellule de carte la plus proche. Si un pas interrompu aboutit dans une cellule différente de la cellule de départ, le déplacement est effacé et l’occupation mise à jour avant que la séquence d’arrivée ne s’exécute une seule fois : l’`onOverlap` de l’acteur en déplacement, l’`onOverlap` de chaque contact valide restant, puis `_onArrivedAtMapCell()`. S’arrêter dans la cellule de départ, arrêter un itinéraire non démarré ou répéter `stop()` n’émet aucune notification d’arrivée.
- **Callbacks réentrants :** les arrivées normales et interrompues cessent de distribuer les notifications de l’ancienne cellule si un callback détruit ou masque l’acteur en déplacement, change sa carte ou l’éloigne de la cellule d’arrivée (le déplacement normal jette aussi le temps d’image restant). `stop()` efface l’ancien déplacement avant l’exécution des callbacks d’annulation, de sorte qu’un nouvel itinéraire démarré depuis un callback est préservé.

Ces méthodes réservées à Lua gèrent des opérations supplémentaires liées à l’acteur (comme des animations de porte) :

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `trackAsyncOperation` | `operation: Engine.AsyncOperation` | — | Lua uniquement. Enregistre une opération à annuler lorsque l’acteur est détruit, libéré ou change de carte ; annule immédiatement si l’acteur est déjà détruit. |
| `cancelAsyncOperations` | — | — | Lua uniquement. Annule les opérations d’itinéraire et enregistrées sans arrêter leurs animations sous-jacentes. |

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `scriptMixin` | `bool` | `false` | Blueprint uniquement. |
| `scriptPath` | `string` | `""` | Blueprint uniquement. Visible lorsque `scriptMixin == true` ; chemin de projet sous `Scripts/Mixins` (`*.lua`). |
| `tag` | `string` | `""` | — |
| `switchInterval` | `float` | `0.2` | — |
| `animatable` | `bool` | `false` | — |
| `visible` | `bool` | `true` | — |
| `material` | `string` | `"Data/Materials/Global/Standard.json"` | Chemin `Data/Materials/*.json`. |
| `materialParameters` | `Dict[string, any]` | `{}` | — |
| `collisionEnabled` | `bool` | `false` | — |
| `tickable` | `bool` | `false` | — |
| `speed` | `float` | `64` | — |
| `autoSound` | `string` | `""` | Chemin sous `/Game/Assets/Sounds`. |
| `autoSoundInterval` | `float` | `0` | Actif lorsque `autoSound ~= ""`. |
| `autoSoundParams` | `Engine.AutoSoundParams` | `{ volume = 100, minDistance = 64, attenuation = 1, loop = false, maxDistance = 0 }` | Actif lorsque `autoSound ~= ""`. |
| `texturePath` | `string` | `""` | Chemin sous `/Game/Assets/Characters` (ou `/Game/Assets/Tilesets`). |
| `defaultRect` | `sf.IntRect` | `[0, 0, 32, 32]` | Limites validées contre `texturePath`. |
| `defaultTranslation` | `sf.Vector2f` | `[0, 0]` | — |
| `defaultRotation` | `float` | `0` | — |
| `defaultScale` | `sf.Vector2f` | `[1, 1]` | — |
| `defaultOrigin` | `sf.Vector2f` | `[0, 0]` | — |
| `lightComp` | `Engine.LightComponent` | — | Composant. |
| `emitterComp` | `Engine.EmitterComponent` | — | Composant ; voir [Lecture de particules GPU](<Temps, rendu et particules.md#emittercomponent>). |
| `billboardComp` | `Engine.BillboardComponent` | — | Composant ; voir [BillboardComponent](#billboardcomponent). |

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getCollisionEnabled` | — | `bool` | Pure. |
| `setCollisionEnabled` | `enabled: bool` | — | Exécution (`default`). |
| `getPathfindingBlocks` | — | `bool` | Pure. |
| `setPathfindingBlocks` | `blocks: bool` | — | — |
| `isDestroyed` | — | `bool` | Pure. |
| `markDestroyed` | `destroyed: bool` | — | — |
| `update` | `deltaTime: float` | — | — |
| `lateUpdate` | `deltaTime: float` | — | — |
| `fixedUpdate` | `fixedDelta: float` | — | — |
| `getPosition` | — | `pos: sf.Vector2f` | Pure. |
| `getRelativePosition` | — | `pos: sf.Vector2f` | Pure. |
| `getMapPosition` | — | `pos: sf.Vector2i` | Pure. |
| `getOccupiedMapCells` | `worldPosition: sf.Vector2f = nil` | `cells: sf.Vector2i[]` | Pure. |
| `getOccupiedMapCellsAtMapPosition` | `mapPosition: sf.Vector2i` | `cells: sf.Vector2i[]` | Pure. |
| `getRelativeMapPosition` | — | `pos: sf.Vector2i` | Pure. |
| `getLocalBounds` | — | `sf.FloatRect` | Pure. |
| `getGlobalBounds` | — | `sf.FloatRect` | Pure. |
| `setPosition` | `position: sf.Vector2f` | — | Exécution (`default`). |
| `setRelativePosition` | `position: sf.Vector2f` | — | Exécution (`default`). |
| `setMapPosition` | `position: sf.Vector2u` | — | Exécution (`default`). |
| `setRelativeMapPosition` | `position: sf.Vector2u` | — | Exécution (`default`). |
| `move` | `offset: sf.Vector2f` | — | Exécution (`default`). |
| `getRotation` | — | `angle: sf.Angle` | Pure. |
| `getRelativeRotation` | — | `angle: sf.Angle` | Pure. |
| `setRotation` | `angle: sf.Angle` | — | Exécution (`default`). |
| `rotate` | `angle: sf.Angle` | — | Exécution (`default`). |
| `setRelativeRotation` | `angle: sf.Angle` | — | Exécution (`default`). |
| `getScale` | — | `scale: sf.Vector2f` | Pure. |
| `getRelativeScale` | — | `scale: sf.Vector2f` | Pure. |
| `setScale` | `factors: sf.Vector2f` | — | Exécution (`default`). |
| `scale` | `factor: sf.Vector2f` | — | Exécution (`default`). |
| `setRelativeScale` | `scale: sf.Vector2f` | — | Exécution (`default`). |
| `getOrigin` | — | `origin: sf.Vector2f` | Pure. |
| `setOrigin` | `origin: sf.Vector2f` | — | Exécution (`default`). |
| `getTranslation` | — | `translation: sf.Vector2f` | Pure. |
| `setTranslation` | `translation: sf.Vector2f` | — | Exécution (`default`). |
| `setAlignment` | `alignment: sf.Vector2f` | — | Exécution (`default`). |
| `getMap` | — | `map_: Engine.ActorMapService` | Pure. |
| `setMap` | `inMap: Engine.ActorMapService` | — | Exécution (`default`). |
| `getParent` | — | `Engine.Actor` | Pure. |
| `setParent` | `parent: Engine.Actor` | — | — |
| `getChildren` | — | `Engine.Actor[]` | Pure. |
| `addChild` | `child: Engine.Actor` | — | Exécution (`default`). |
| `removeChild` | `child: Engine.Actor` | — | — |
| `getVisible` | — | `visible: bool` | Pure. |
| `isVisibleInHierarchy` | — | `bool` | Pure. |
| `setVisible` | `visible: bool = nil`, `applyToChildren: bool = true` | — | Exécution (`default`). |
| `getAnimatable` | — | `animatable: bool` | Pure. |
| `setAnimatable` | `animate: bool = nil`, `applyToChildren: bool = true` | — | Exécution (`default`). |
| `getSpriteTexture` | — | `texture: sf.Texture` | Pure. |
| `getTexture` | — | `texture: sf.Texture` | Pure. |
| `setSpriteTexture` | `texture: sf.Texture = nil`, `resetRect: bool = false` | — | Exécution (`default`). |
| `setTexture` | `texture: sf.Texture = nil`, `resetRect: bool = false` | — | Exécution (`default`). |
| `setTextureRect` | `rectangle: sf.IntRect` | — | — |
| `getTextureRect` | — | `sf.IntRect` | Pure. |
| `getMaterial` | — | `material: string` | Pure. |
| `setMaterial` | `material: string` | — | Exécution (`default`). |
| `getMaterialParameter` | `id: string` | `any` | Pure. |
| `setMaterialParameter` | `id: string`, `value: any` | — | — |
| `resetMaterialParameter` | `id: string` | — | — |
| `setGraph` | `graph: Engine.Graph` | — | Exécution (`default`). |
| `getGraph` | — | `Engine.Graph` | Pure. |
| `hasGraph` | — | `bool` | Pure. |
| `getMapTag` | — | `string` | Pure. |
| `setMapTag` | `value: string` | — | — |
| `ensureMapTag` | — | — | — |
| `onCreate` | — | — | Événement. Exécution (`default`). |
| `onTick` | `deltaTime: float` | — | Événement. Exécution (`default`). |
| `onLateTick` | `deltaTime: float` | — | Événement. Exécution (`default`). |
| `onFixedTick` | `fixedDelta: float` | — | Événement. Exécution (`default`). |
| `onDestroy` | — | — | Événement. Exécution (`default`). |
| `onWorldSleep` | — | — | Événement. Exécution (`default`). |
| `onWorldWake` | `elapsedSeconds: float` | — | Événement. Exécution (`default`). |
| `onCollision` | `other: Engine.Actor[]` | — | Événement. Exécution (`default`). |
| `onOverlap` | `other: Engine.Actor[]` | — | Événement. Exécution (`default`). |
| `destroy` | — | — | Exécution (`default`). |
| `MapMove` | `offset: sf.Vector2i` | `bool` | Branches d’exécution : `success` (`true`), `fail` (`false`). |
| `getTickable` | — | `tickable: bool` | Pure. |
| `setTickable` | `tickable: bool = nil`, `applyToChildren: bool = true` | — | Exécution (`default`). |
| `intersects` | `other: Engine.Actor` | `intersects: bool` | Pure. |
| `isMoving` | — | `isMoving: bool` | Pure. |
| `isInRoute` | — | `isInRoute: bool` | Pure. |
| `setRoute` | `route: sf.Vector2i[] = {}` | `Engine.AsyncOperation` | Exécution (`default`). Métadonnées de l’éditeur : `MoveRouteVars = { "route" }`. |
| `getRoute` | — | `route: sf.Vector2i[]` | Pure. |
| `getMoveEnabled` | — | `moveEnabled: bool` | Pure. |
| `setMoveEnabled` | `enabled: bool` | — | Exécution (`default`). |
| `stop` | — | — | Exécution (`default`). |
| `getVelocity` | — | `velocity: sf.Vector2f` | Pure. |
| `BlueprintEvent` | `object: any`, `objectType: any`, `eventName: string`, `keywordArguments: any = nil`, `onComplete: any = nil` | — | Statique. |
| `HasBlueprintEvent` | `object: any`, `eventName: string` | `bool` | Statique. |
| `IsBlueprintEventEmpty` | `object: any`, `eventName: string` | `bool` | Statique. |
| `GenActor` | `actorModel: any`, `texture: any = nil`, `textureRect: any = nil`, `tag: string = nil` | `any` | Statique. |

`onWorldSleep` se déclenche lorsque le streaming du monde retire un acteur de la simulation active ; `onWorldWake` se déclenche lorsqu’il revient dans la simulation active, avec la durée écoulée en dormance. Les deux implémentations de base sont vides, et les cartes ordinaires n’émettent aucun de ces événements.

## BPBase

Aides statiques pour les événements Blueprint et l’exécution de graphes natifs.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `BlueprintEvent` | `object: any`, `objectType: any`, `eventName: string`, `keywordArguments: any = nil`, `onComplete: any = nil` | — | Statique. |
| `HasBlueprintEvent` | `object: any`, `eventName: string` | `bool` | Statique. |
| `IsBlueprintEventEmpty` | `object: any`, `eventName: string` | `bool` | Statique. |
| `ExecuteParentEvent` | `object: any`, `classType: any`, `eventName: string`, `arguments: any = nil`, `keywordArguments: any = nil`, `localGraph: any = nil`, `onComplete: any = nil` | `bool` | Statique. |
| `ExecuteGraph` | `graph: Engine.Graph`, `eventName: string`, `keywordArguments: any = nil`, `localGraph: any = nil`, `onComplete: any = nil` | `bool` | Statique. Lua uniquement (`metadata = false`). |

`ExecuteGraph` exécute un événement d’un `Engine.Graph` natif ; passer `nil` ou un objet qui n’est pas un `Graph` lève une erreur de type. Une réentrée alors que le même graphe et le même événement sont verrouillés ou ont du travail latent en attente est rejetée.

## Character

**Hérite de :** `Engine.Actor`

Acteur animé directionnel à quatre images (`defaultRect` est exclu des propriétés Blueprint modifiables via `InvalidVars: { "defaultRect" }`).

Les constantes de classe en lecture seule `Engine.Character.SPRITE_FRAME_COLUMNS` et `SPRITE_DIRECTION_ROWS` valent toutes deux `4` et comptent respectivement les colonnes d’animation et les rangées directionnelles. Le rectangle d’image par défaut divise la largeur et la hauteur de la texture par ces constantes ; les rectangles d’image personnalisés restent pris en charge.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `direction` | `Engine.Direction` | `0` | Énumération Blueprint : `Enums.Engine.Direction`. |
| `directionFix` | `bool` | `false` | — |
| `animateWithoutMoving` | `bool` | `false` | — |

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `setSpriteTexture` | `texture: sf.Texture = nil`, `resetRect: bool = false` | — | Exécution (`default`). |
| `setTexture` | `texture: sf.Texture = nil`, `resetRect: bool = false` | — | Exécution (`default`). |
| `setTextureRect` | `rectangle: sf.IntRect` | — | Exécution (`default`). |
| `MapMove` | `offset: sf.Vector2i` | `bool` | Branches d’exécution : `success` (`true`), `fail` (`false`). |
| `update` | `deltaTime: float` | — | — |
| `GenActor` | `actorModel: any`, `texture: any = nil`, `textureRect: any = nil`, `tag: string = nil` | `any` | Statique. |

## Component

Classe de base des composants d’acteur attachables.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `onAttach` | `owner: any` | `any[]` | — |

## BillboardComponent

**Hérite de :** `Engine.Component`

Attaché à `Actor.billboardComp` pour afficher au-dessus de la tête d’un acteur une pile d’étiquettes de texte et d’images, toujours verticales. Pour la configuration dans l’éditeur, voir [Composant Billboard](<../../../../Guide de l’éditeur/Composants d’acteur/Billboard.md>).

| Propriété | Type | Valeur par défaut | Description |
|---|---|---|---|
| `items` | `Engine.BillboardItem[]` | `[]` | Entrées d’image et de texte ordonnées de haut en bas. |
| `showRange` | `float` | `128` | Distance maximale entre les positions monde du joueur et de l’acteur, en pixels logiques de carte (incluse). |

### BillboardItem

| Propriété | Type | Valeur par défaut | Description |
|---|---|---|---|
| `kind` | `string` | `"text"` | `"text"` ou `"image"`. |
| `text` | `string` | `""` | Contenu textuel. |
| `fontSize` | `uint` | `12` | Taille de police du texte. |
| `color` | `sf.Color` | `[255, 255, 255, 255]` | Couleur RGBA du texte. |
| `image` | `string` | `""` | Chemin de la ressource d’image. |

Le texte est rendu avec la police par défaut du système et les images sont rendues à leur taille native en pixels. Les entrées s’alignent sur la ligne médiane horizontale de la tête de l’acteur (y compris chaque ligne d’un texte multiligne), sans espacement supplémentaire ; au repos, l’entrée du bas touche le centre supérieur des limites d’image de l’acteur. La pile reste verticale quelles que soient la rotation ou le miroir de l’acteur.

### Visibilité et animation

L’affichage exige que le joueur soit à portée de `showRange` et que les limites de l’acteur intersectent la vue de la caméra, sous réserve de la visibilité de l’acteur et de ses ancêtres, de l’activité de la région de carte et de la visibilité des calques (`tickable` n’affecte pas l’affichage). La pile est dessinée après son acteur et son émetteur attaché — ce qui permet aux acteurs et calques ultérieurs de la recouvrir — et est rognée à la fenêtre de carte.

L’entrée et la sortie animent une montée et un fondu sur `0.35` secondes à l’aide de quatre courbes système (les clés par défaut utilisent une interpolation linéaire et une extrapolation constante) :

| Ressource de courbe | Valeur sur `0–0.35` s |
|---|---|
| `Global/BillboardYIn` | `16` → `0` pixels logiques |
| `Global/BillboardAlphaIn` | `0` → `255` |
| `Global/BillboardYOut` | `0` → `-16` pixels logiques |
| `Global/BillboardAlphaOut` | `255` → `0` |

L’opacité de l’animation multiplie l’alpha des entrées. Inverser une transition poursuit en douceur depuis sa position et son opacité actuelles sur une nouvelle durée de `0.35` secondes ; quitter la vue de la caméra, masquer l’acteur ou le mettre en veille réinitialise l’affichage, de sorte que le retour déclenche une nouvelle entrée.

## LightComponent

**Hérite de :** `Engine.Component`

Attaché à `Actor.lightComp` pour émettre une lumière ponctuelle dynamique depuis un acteur. Pour la configuration dans l’éditeur, voir [Composant Light](<../../../../Guide de l’éditeur/Composants d’acteur/Light.md>).

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `lightColour` | `sf.Color` | `[255, 255, 255, 255]` | — |
| `lightRadius` | `float` | `16` | — |
| `lightOffset` | `sf.Vector2f` | `[0, 0]` | Mesuré depuis le centre des limites locales de l’acteur ; suit la transformation complète de l’acteur. |

> **Remarque :** un émetteur monté sur un mur nécessite un acteur séparé dont le `lightOffset` place la lumière du côté de la pièce, car le moteur de rendu ne cherche pas de cellule praticable voisine.