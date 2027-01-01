# Engine : Types de gameplay

Cette page documente les types d’objets de gameplay principaux sous `Engine` : `Actor`, `BPBase`, `Character`, `Component`, `InstancedSpriteComponent`, `BillboardComponent` et `LightComponent`. Les tables de méthodes d’instance omettent le receveur implicite `self`, exposé comme première broche de cible Blueprint ; les méthodes statiques et les événements n’ont pas de receveur.

## Actor

Entité de carte qui possède le sprite, la transformation, le matériau, la hiérarchie et les composants.

Les coordonnées de carte sont exprimées en cases. `getMapPosition()` et `getRelativeMapPosition()` renvoient des coordonnées décimales, et `setMapPosition()` ainsi que `setRelativeMapPosition()` acceptent les fractions de case. Pour interroger une tuile, `getMapCell()` arrondit chaque composante vers le bas, donc `(-0.2, 1.75)` correspond à la case `(-1, 1)`. `getPosition()`, `setPosition()` et la translation immédiate `move()` utilisent des pixels logiques. Pour un déplacement progressif, voir [Global.BaseActor](<../../Global APIs/BaseActor.md>).

Lorsqu’un acteur enfant suit son parent, sa position logique est la somme de la position de son parent direct (`getPosition()`) et de sa propre position relative (`getRelativePosition()`). Un appel à `setTranslation()` décale le sprite et les limites de collision de l’acteur, ce qui peut modifier les cases renvoyées par `getOccupiedMapCells()`. Sa position logique, la case renvoyée par `getMapCell()` et les positions de ses descendants restent inchangées.

- **Matériaux :** chaque acteur conserve ses [propriétés de surface intégrées](<Cartes et matériaux.md#surfaceproperties>) lorsque vous changez ou effacez `material`. Changer de chemin efface les `materialParameters` de l’ancien graphe, et les valeurs affectées sont validées par rapport au graphe sélectionné. Voir [Ressources de matériau](<Cartes et matériaux.md#ressources-de-matériau>).
- **Limites du matériau :** `getMaterialBounds()`, réservé à Lua (`metadata = false`), renvoie les limites visuelles en espace monde, incluant le déplacement maximal de sommets déclaré par le matériau et la transformation de l’acteur. Les effets de capture utilisent ces limites pour éviter de rogner les pixels déplacés, sans modifier les limites de collision ni les cellules de carte occupées.
- **Hiérarchie :** `collectTree()` (`metadata = false`) renvoie un instantané en parcours en largeur, racine en premier, qui préserve l’ordre des enfants et leur propriété, et lève une erreur en cas de doublons ou de cycles.
- **Visibilité :** `visible` vaut `true` par défaut. `isVisibleInHierarchy()` vérifie l’acteur, ses ancêtres et leurs calques respectifs. Un acteur invisible conserve son instance, son cycle de vie et ses mises à jour Tick. Il ne participe plus au dessin, à l’éclairage, à l’occultation des lumières, aux collisions ni aux tests de chevauchement et ne bloque plus la recherche de chemin.
- **Visibilité des calques :** en Lua, `actor:isLayerHierarchyVisible()` renvoie un booléen indiquant si les calques de l’acteur et de ses ancêtres sont visibles. La méthode ignore les indicateurs propres des acteurs, ce qui permet à un enfant masqué de détecter le retour de son calque à l’écran.
- **Instantanés de mise à jour :** chaque phase de mise à jour parcourt les Actors présents au début de la phase. Un Actor ajouté par un rappel peut participer à partir de la phase suivante. Si un rappel retire un Actor de la carte ou le détruit, ses rappels restants sont ignorés pour la phase en cours.
- **Écritures de visibilité :** la propriété Lua `actor.visible` lit ou modifie uniquement l’indicateur propre de l’acteur. En C++, utilisez `getOwnVisible()` et `setOwnVisible(value)`. Les méthodes virtuelles `getVisible()` et `setVisible(value, applyToChildren = true)` peuvent être redéfinies. Par défaut, `setVisible` actualise les descendants même si la valeur du parent est inchangée ; passez `false` pour préserver leurs indicateurs.
- **Requêtes d’emprise :** `getOccupiedMapCellsAtMapPosition(mapPosition)` calcule l’emprise de l’acteur placée à `mapPosition * CellSize`, en conservant l’origine, la translation, la rotation et l’échelle actuelles, mais en excluant le décalage décimal à l’intérieur de la cellule (des limites vides renvoient la cellule demandée). `getOccupiedMapCells(worldPosition)` arrondit `worldPosition / CellSize` vers le bas à une case et interroge cette emprise ; omettre `worldPosition` renvoie l’emprise réelle, y compris les cellules traversées pendant le déplacement.
- **Chemin de texture dans l’éditeur :** `texturePath` stocke un chemin `/Game/Assets/...`, en ouvrant `Assets/Characters` par défaut. La case à cocher **Depuis le tileset** indique si le chemin se trouve sous `/Game/Assets/Tilesets` : la cocher réécrit `/Game/Assets/Characters/...` vers le chemin relatif correspondant sous `/Game/Assets/Tilesets`, la décocher restaure `/Game/Assets/Characters`, et la réouverture de l’acteur restaure la case à cocher d’après le chemin stocké.

### Opérations liées à l’acteur

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `trackAsyncOperation` | `operation: Engine.AsyncOperation` | — | Lua uniquement. Enregistre une opération à annuler lorsque l’acteur est détruit, libéré ou change de carte ; annule immédiatement si l’acteur est déjà détruit. |
| `cancelAsyncOperations` | — | — | Lua uniquement. Annule les opérations enregistrées sans arrêter leurs animations sous-jacentes. |

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `scriptMixin` | `bool` | `false` | Blueprint uniquement. |
| `scriptPath` | `string` | `""` | Blueprint uniquement. Visible lorsque `scriptMixin == true` ; chemin de projet sous `Scripts/Mixins` (`*.lua`). |
| `tag` | `string` | `""` | — |
| `switchInterval` | `float` | `0.2` | — |
| `animatable` | `bool` | `false` | — |
| `visible` | `bool` | `true` | — |
| `surfaceProperties` | [`Engine.SurfaceProperties`](<Cartes et matériaux.md#surfaceproperties>) | `{}` | Teinte, opacité, blocage de la lumière et influence de l’éclairage. |
| `material` | `string` | `""` | Chemin `Data/Materials/...json` facultatif. |
| `materialParameters` | `Dict[string, any]` | `{}` | — |
| `collisionEnabled` | `bool` | `false` | — |
| `tickable` | `bool` | `false` | — |
| `speed` | `float` | `64` | Pixels logiques par seconde ; utilisé par les sous-classes de déplacement. |
| `autoSound` | `string` | `""` | Chemin sous `/Game/Assets/Sounds`. |
| `autoSoundInterval` | `float` | `0` | Actif lorsque `autoSound ~= ""`. |
| `autoSoundParams` | `Engine.AutoSoundParams` | `{ volume = 100, minDistance = 64, attenuation = 1, loop = false, maxDistance = 0 }` | Actif lorsque `autoSound ~= ""`. |
| `texturePath` | `string` | `""` | Chemin sous `/Game/Assets/Characters` (ou `/Game/Assets/Tilesets`). |
| `defaultRect` | `sf.IntRect` | `[0, 0, 32, 32]` | Limites validées contre `texturePath`. |
| `defaultTranslation` | `sf.Vector2f` | `[0, 0]` | — |
| `defaultRotation` | `float` | `0` | — |
| `defaultScale` | `sf.Vector2f` | `[1, 1]` | — |
| `defaultOrigin` | `sf.Vector2f` | `[0, 0]` | — |
| `components` | `Engine.Component[]` | `[]` | Lua uniquement. Cette propriété en lecture seule renvoie un instantané ordonné. Modifier le tableau laisse la liste de l’acteur intacte. Les éléments sont les objets actifs. |

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `findComponentByName` | `name: string` | `component: Engine.Component?` | Pure. Recherche le nom exact sur cet acteur en respectant la casse. Renvoie `nil` en son absence. Voir [Component](#component). |
| `getCollisionEnabled` | — | `bool` | Pure. |
| `setCollisionEnabled` | `enabled: bool` | — | Exécution (`default`). |
| `isDestroyed` | — | `bool` | Pure. |
| `markDestroyed` | `destroyed: bool` | — | — |
| `update` | `deltaTime: float` | — | — |
| `lateUpdate` | `deltaTime: float` | — | — |
| `fixedUpdate` | `fixedDelta: float` | — | — |
| `getPosition` | — | `pos: sf.Vector2f` | Pure. |
| `getRelativePosition` | — | `pos: sf.Vector2f` | Pure. |
| `getMapPosition` | — | `pos: sf.Vector2f` | Pure. |
| `getMapCell` | — | `cell: sf.Vector2i` | Pure. |
| `getOccupiedMapCells` | `worldPosition: sf.Vector2f = nil` | `cells: sf.Vector2i[]` | Pure. |
| `getOccupiedMapCellsAtMapPosition` | `mapPosition: sf.Vector2i` | `cells: sf.Vector2i[]` | Pure. |
| `getRelativeMapPosition` | — | `pos: sf.Vector2f` | Pure. |
| `getLocalBounds` | — | `sf.FloatRect` | Pure. |
| `getGlobalBounds` | — | `sf.FloatRect` | Pure. |
| `setPosition` | `position: sf.Vector2f` | — | Exécution (`default`). |
| `setRelativePosition` | `position: sf.Vector2f` | — | Exécution (`default`). |
| `setMapPosition` | `position: sf.Vector2f` | — | Exécution (`default`). |
| `setRelativeMapPosition` | `position: sf.Vector2f` | — | Exécution (`default`). |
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
| `setTexture` | `texture: sf.Texture = nil`, `resetRect: bool = false` | — | Exécution (`default`). Passez `nil` pour effacer la texture principale et son rectangle sans retirer le groupe de sprites. Une surcharge vide de `texturePath` sur la carte a le même effet. |
| `setTextureRect` | `rectangle: sf.IntRect` | — | — |
| `getTextureRect` | — | `sf.IntRect` | Pure. |
| `getMaterial` | — | `material: string` | Pure. |
| `setMaterial` | `material: string` | — | Exécution (`default`). |
| `getMaterialParameter` | `id: string` | `any` | Pure. |
| `setMaterialParameter` | `id: string`, `value: any` | — | — |
| `resetMaterialParameter` | `id: string` | — | — |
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
| `onInstanceCollision` | `other: Engine.Actor`, `hits: Engine.InstancedSpriteHit[]` | — | Événement. Exécution (`default`). |
| `onInstanceOverlap` | `other: Engine.Actor`, `hits: Engine.InstancedSpriteHit[]` | — | Événement. Exécution (`default`). |
| `destroy` | — | — | Exécution (`default`). |
| `getTickable` | — | `tickable: bool` | Pure. |
| `setTickable` | `tickable: bool = nil`, `applyToChildren: bool = true` | — | Exécution (`default`). |
| `intersects` | `other: Engine.Actor` | `intersects: bool` | Pure. |
| `BlueprintEvent` | `object: any`, `objectType: any`, `eventName: string`, `keywordArguments: any = nil`, `onComplete: any = nil` | — | Statique. |
| `HasBlueprintEvent` | `object: any`, `eventName: string` | `bool` | Statique. |
| `IsBlueprintEventEmpty` | `object: any`, `eventName: string` | `bool` | Statique. |
| `GenActor` | `actorModel: any`, `texture: any = nil`, `textureRect: any = nil`, `tag: string = nil` | `any` | Statique. |

`onWorldSleep` se déclenche lorsque le streaming du monde retire un acteur de la simulation active ; `onWorldWake` se déclenche lorsqu’il revient dans la simulation active, avec la durée écoulée en dormance. Les deux implémentations de base sont vides, et les cartes ordinaires n’émettent aucun de ces événements.

## BPBase

Méthodes statiques de vérification et de distribution des événements Blueprint.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `BlueprintEvent` | `object: any`, `objectType: any`, `eventName: string`, `keywordArguments: any = nil`, `onComplete: any = nil` | — | Statique. |
| `HasBlueprintEvent` | `object: any`, `eventName: string` | `bool` | Statique. |
| `IsBlueprintEventEmpty` | `object: any`, `eventName: string` | `bool` | Statique. |
| `ExecuteParentEvent` | `object: any`, `classType: any`, `eventName: string`, `arguments: any = nil`, `keywordArguments: any = nil`, `localGraph: any = nil`, `onComplete: any = nil` | `bool` | Statique. |

`BlueprintEvent` distribue l’événement à l’instance avec des arguments nommés facultatifs dans `keywordArguments` : un événement local connecté exécute sa méthode générée, tandis qu’un événement non connecté hérite de l’implémentation suivante. Pour les événements latents, `onComplete` attend la fin des opérations en cours ; une annulation supprime les branches restantes ainsi que le callback de fin.

## Character

**Hérite de :** `Engine.Actor`

Acteur animé directionnel à quatre images (`defaultRect` est exclu des propriétés Blueprint modifiables via `InvalidVars: { "defaultRect" }`).

Les constantes de classe en lecture seule `Engine.Character.SPRITE_FRAME_COLUMNS` et `SPRITE_DIRECTION_ROWS` valent toutes deux `4` et comptent respectivement les colonnes d’animation et les rangées directionnelles. Le rectangle d’image par défaut divise la largeur et la hauteur de la texture par ces constantes ; les rectangles d’image personnalisés restent pris en charge.

La méthode réservée à Lua `setMovementPresentation(moving, facingVelocity?)` (`metadata = false`) met à jour la présentation d’animation avant l’exécution de `update(deltaTime)` : `moving` sélectionne le cycle de marche ou la pose au repos (réinitialisée à la colonne `0` lorsqu’il vaut `false` et que `animateWithoutMoving` vaut `false`), et un vecteur `facingVelocity` (`sf.Vector2f`) non nul met à jour `direction` selon l’axe dominant (la verticale l’emporte en cas d’égalité), sauf lorsque `directionFix` est actif.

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
| `update` | `deltaTime: float` | — | — |
| `GenActor` | `actorModel: any`, `texture: any = nil`, `textureRect: any = nil`, `tag: string = nil` | `any` | Statique. |

## Component

`Engine.Component` est la classe de base des composants nommés configurés dans [Composants d’acteur](<../../../../Guide de l’éditeur/Composants d’acteur/Vue d’ensemble.md#configuration>). Son champ `name` est une chaîne en lecture seule. Chaque acteur possède ses propres instances. Utilisez `actor:findComponentByName(name)` pour accéder à une instance, modifier ses membres publics ou appeler ses méthodes. La recherche renvoie le composant actif ou `nil`. Une torche peut par exemple avoir un composant Light nommé `Lantern`.

Même pour une seule lumière ou un seul groupe de sprites, reprenez le nom exact indiqué dans la liste des composants en respectant la casse. En Lua, vérifiez le type avec `Class.isInstance`. Dans un graphe, reliez la sortie à un [nœud Cast](<../../../Scripts Blueprint/Flux d’exécution, événements et variables.md#connexions-typées>) pour la classe souhaitée.

```lua
local Engine = require("Engine")
local lamp = actor:findComponentByName("Lantern")
if Class.isInstance(lamp, Engine.LightComponent) then
    lamp.lightRadius = 48
end
```

Vérifiez le type concret avant d’appeler une méthode spécialisée comme `getEmitter()` de [`Engine.EmitterComponent`](<Temps, rendu et particules.md#emittercomponent>). Dans un Blueprint, testez la sortie du nœud **Rechercher un composant par nom** avec `IsValidValue` avant de relier le composant à l’entrée objet de `GetAttr` ou `SetAttr`.

Lors de l’initialisation de la carte, le moteur appelle `onAttach(owner)` après `onCreate` de l’acteur. Un composant Lua qui redéfinit cette méthode doit d’abord appeler `Engine.Component.onAttach(self, owner)`, puis renvoyer un tableau des acteurs créés ou `{}`. Le seul fait de renvoyer un tableau ne crée pas les acteurs.

Le code du jeu ne peut pas ajouter, supprimer, remplacer, renommer, réordonner ou rattacher des composants. Les méthodes `addChild` et `removeChild` gèrent séparément la hiérarchie des acteurs.

## InstancedSpriteComponent

**Hérite de :** `Engine.Component`

Dans le Blueprint, configurez un [composant de sprites instanciés](<../../../../Guide de l’éditeur/Composants d’acteur/InstancedSprite.md>) nommé `Trees` avec un atlas d’au moins 64 × 32 pixels. Dans `onCreate`, cet exemple ajoute un sprite au groupe existant et change son image sans modifier son identifiant.

```lua
local Engine = require("Engine")
local group = self:findComponentByName("Trees")
if not Class.isInstance(group, Engine.InstancedSpriteComponent) then
    return
end
local id = group:addInstance(Engine.SpriteInstance.new({
    position = sf.Vector2f.new(64, 32),
    textureRect = sf.IntRect.new(0, 0, 32, 32)
}))
group:setInstanceTextureRect(id, sf.IntRect.new(32, 0, 32, 32))
```

Le composant contient le chemin de l’atlas (`texture`, vide pour désactiver le dessin), le matériau (`material`, vide pour celui par défaut), les paramètres `materialParameters` et la liste `instances`, initialement vides. Changer de matériau efface ses paramètres. Lisez ces champs sur le composant. L’acteur garde son propre matériau et peut avoir un sprite principal distinct. Le composant reste attaché à son propriétaire. Un acteur peut en avoir un au maximum.

En Lua, `clonePreset()` renvoie une copie détachée de type `Engine.InstancedSpriteComponent` pour les aperçus. Elle partage l’atlas et copie les paramètres du matériau et la liste de sprites. Utilisez les identifiants de la copie. Ses modifications laissent l’original intact.

### SpriteInstance

Créez les données avec `Engine.SpriteInstance.new({...})`. Les positions sont en pixels logiques dans le repère de l’acteur. La transformation de l’acteur s’applique au groupe entier.

| Champ | Type et valeur par défaut | Rôle |
|---|---|---|
| `textureRect` | `sf.IntRect`, quatre zéros | Quatre zéros sélectionnent l’atlas entier. Tout autre rectangle doit tenir dans l’atlas et avoir deux dimensions non nulles. |
| `position`, `origin` | `sf.Vector2f(0, 0)` | Position du pivot dans le repère de l’acteur et coordonnées du pivot dans l’image, en pixels. |
| `rotation`, `scale` | `float` 0°, `sf.Vector2f(1, 1)` | Rotation horaire et mise à l’échelle autour du pivot. Une valeur négative inverse l’axe correspondant. |
| `color`, `visible` | `sf.Color` blanc opaque, `bool` `true` | Teinte RGBA et visibilité individuelle. Modifiez l’alpha pour un fondu et passez `visible` à `false` pour exclure aussi l’instance des interactions. |

### Modifier les instances

Chaque identifiant est un entier positif propre au composant. Supprimer une instance préserve les identifiants et l’ordre relatif de dessin des autres. `instances` et `getInstance(id)` renvoient des copies. Remplacer toute la liste ou appeler `clearInstances()` invalide tous les anciens identifiants. Conservez l’identifiant renvoyé à l’ajout ou utilisez `getInstanceIds()` pour les instances prédéfinies. Les identifiants peuvent changer d’une session à l’autre.

| Méthode | Résultat |
|---|---|
| `getInstanceCount()`, `getInstanceIds()` | Nombre et tableau des identifiants dans l’ordre de dessin, y compris les instances masquées. |
| `addInstance(instance)`, `addInstances(instances)` | Nouvel identifiant ou tableau des nouveaux identifiants dans l’ordre des entrées. |
| `isInstanceValid(id)`, `isInstanceVisible(id)` | Booléen. Les deux renvoient `false` si l’identifiant est inconnu. |
| `getInstance(id)`, `getInstanceBounds(id)` | Données ou `sf.FloatRect` dans le monde. Un identifiant invalide provoque une erreur. Les limites sont vides si l’instance est masquée ou sans atlas. |
| `updateInstance(id, instance)`, `updateInstances(ids, instances)` | Remplacent les valeurs en conservant les identifiants. Les deux tableaux se correspondent dans l’ordre. Des longueurs différentes provoquent une erreur. |
| `removeInstance(id)`, `removeInstances(ids)`, `clearInstances()` | Suppriment la sélection ou vident le groupe. Le vidage ne renvoie rien. |
| `setInstancePosition`, `setInstanceRotation`, `setInstanceScale`, `setInstanceOrigin`, `setInstanceTextureRect`, `setInstanceColor`, `setInstanceVisible` | Passez `(id, value)` avec le type du champ indiqué plus haut. |

Les mises à jour, suppressions par identifiant et modifications individuelles renvoient `true` en cas de succès. Un identifiant inconnu ou répété renvoie `false` sans appliquer une partie du lot. Un rectangle invalide ou une transformation non finie provoque une erreur. Pour animer plusieurs sprites, modifiez les copies et passez-les ensemble à `updateInstances`.

### Rechercher des instances

Ces requêtes du composant renvoient des tableaux d’identifiants dans l’ordre de dessin. Elles utilisent les rectangles englobants alignés sur les axes après transformation de l’instance et de l’acteur, indépendamment du blocage des déplacements. Le composant parcourt sa liste. Pour les sélections fréquentes ou les petites zones, utilisez l’index par case des [requêtes de la carte](<../GlobalCore/Carte et brouillard.md#requêtes-sur-les-instances-de-sprites>).

- `getInstancesAtCell(cell)` attend une case `sf.Vector2i`. `getInstancesAtPoint(point)` attend un `sf.Vector2f` en pixels du monde.
- `getInstancesOverlappingRect(rect)`, `getInstancesOverlappingCircle(center, radius)` et `getInstancesOverlappingActor(actor)` testent un `sf.FloatRect`, un cercle en pixels du monde ou les limites du sprite principal de l’acteur. Les dimensions et le rayon doivent être positifs ou nuls.
- `lineTrace(start, end)` renvoie uniquement l’identifiant de l’intersection la plus proche, ou `0` si aucune instance n’est touchée. Les extrémités sont des `sf.Vector2f` en pixels du monde. À distance égale, la dernière instance dessinée est retenue.

En Lua, `getInstanceIdAt(index)` renvoie l’identifiant à l’indice de dessin indiqué, à partir de zéro, ou `0` si l’indice est hors limites. `getInstanceIndex(id)` renvoie l’indice actuel ou `-1` si l’identifiant est inconnu. `moveInstance(id, index)` déplace un sprite sans changer les identifiants et renvoie `false` si l’identifiant ou la destination est invalide.

`getInstanceRevision()` compte les changements de liste et d’ordre de dessin. Remplacer une liste non vide par des valeurs identiques attribue de nouveaux identifiants et incrémente le compteur. Changer seulement l’atlas ou le matériau ne le modifie pas. Ces quatre méthodes sont réservées à Lua.

### InstancedSpriteHit

Le champ `collisionEnabled` de l’acteur commande le blocage pour tout le groupe. Les espaces entre les sprites restent libres. Désactiver le blocage conserve les événements de chevauchement et les requêtes explicites. Les déplacements visuels des sommets ne modifient pas les limites de collision.

Les modèles Tour magique et Tir en barrage émettent ces événements pendant les déplacements. Si vous programmez vos propres déplacements, interrogez la carte lors du contrôle de la destination et après l’arrivée.

`onInstanceCollision(other, hits)` signale un mouvement bloqué et `onInstanceOverlap(other, hits)` un chevauchement. L’acteur mobile et le propriétaire des instances reçoivent chacun l’autre acteur et le tableau des contacts avec ce propriétaire. Chaque entrée contient le propriétaire `actor`, son composant `component`, l’identifiant stable `instanceId`, la case `cell` (`sf.Vector2i`), le point du monde `point` (`sf.Vector2f`) et le booléen `blocking`. Une instance sur plusieurs cases ne produit qu’un contact. Ce Script Mixin d’objets à ramasser retire uniquement ses propres instances touchées.

```lua
function Pickups:onInstanceOverlap(other, hits)
    for _, hit in ipairs(hits) do
        if hit.actor == self and hit.component ~= nil then
            hit.component:removeInstance(hit.instanceId)
        end
    end
end
```

## BillboardComponent

**Hérite de :** `Engine.Component`

Un [composant d’affichage](<../../../../Guide de l’éditeur/Composants d’acteur/Billboard.md>) affiche au-dessus de l’acteur une pile d’images et de textes qui restent verticaux.

| Propriété | Type | Valeur par défaut | Description |
|---|---|---|---|
| `items` | `Engine.BillboardItem[]` | `[]` | Entrées d’image et de texte ordonnées de haut en bas. |
| `showRange` | `float` | `128` | Distance maximale entre les positions monde du joueur et de l’acteur, en pixels logiques de carte (incluse). |

En Lua, `getItemCount()` renvoie le nombre de lignes. `getItemIdAt(index)` renvoie l’identifiant à l’indice indiqué, à partir de zéro, ou `0` si l’indice est invalide. `getItemIndex(id)` renvoie l’indice actuel ou `-1` si l’identifiant est inconnu. Les identifiants sont propres à chaque composant. Remplacer `items` les invalide tous, même si les nouvelles lignes sont identiques.

`getItem(id)` renvoie une copie et signale une erreur si l’identifiant est inconnu. `addItem(item)` ajoute une ligne à la fin et renvoie son identifiant. `updateItem(id, item)`, `moveItem(id, index)` et `removeItem(id)` renvoient un booléen. Un identifiant inconnu ou une destination invalide donne `false`. Les autres lignes conservent leurs identifiants. `getItemRevision()` compte les modifications. Ces méthodes sont réservées à Lua.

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

L’affichage exige que le joueur soit à portée de `showRange` et que les limites de l’acteur intersectent la vue de la caméra, sous réserve de la visibilité de l’acteur et de ses ancêtres, de l’activité de la région de carte et de la visibilité des calques (`tickable` n’affecte pas l’affichage). La pile est dessinée après son acteur et tous les émetteurs qui lui sont attachés — ce qui permet aux acteurs et calques ultérieurs de la recouvrir — et est rognée à la fenêtre de carte.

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

Un acteur peut porter une seule lumière ponctuelle dynamique. Ajoutez le [composant d’éclairage](<../../../../Guide de l’éditeur/Composants d’acteur/Light.md>) dans le Blueprint, puis modifiez ses propriétés publiques.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `lightColour` | `sf.Color` | `[255, 255, 255, 255]` | — |
| `lightRadius` | `float` | `16` | — |
| `lightOffset` | `sf.Vector2f` | `[0, 0]` | Mesuré depuis le centre des limites locales de l’acteur ; suit la transformation complète de l’acteur. |

> **Remarque :** un émetteur monté sur un mur nécessite un acteur séparé dont le `lightOffset` place la lumière du côté de la pièce, car le moteur de rendu ne cherche pas de cellule praticable voisine.
