# GlobalCore : Carte et brouillard

Cette page documente les services de carte natifs, les contrôleurs de brouillard et de panorama, le rendu de carte partagé et d’aperçu statique, ainsi que l’état de streaming des mondes composites. Les tables de méthodes d’instance omettent le receveur implicite `self`, exposé comme première broche cible Blueprint ; les méthodes statiques et les constructeurs ne prennent pas de receveur.

## FogController

Construisez un `GlobalCore.FogController` par session de carte avec `GlobalCore.FogController.new()`. Le contrôleur possède la configuration du brouillard tandis que le moteur de rendu partagé possède les ressources GPU. Le projet Game attache un contrôleur distinct à chaque `GameMap`, de sorte que configurer une carte n’écrase jamais le brouillard d’une autre carte.

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `new` | — | `GlobalCore.FogController` | Statique. |
| `applyFromMapData` | `settings: Engine.MapFogSettings` | — | Remplace la configuration de base en conservant les régions du monde existantes. |
| `applyWorldFromMapData` | `settings: Engine.MapFogSettings` | — | Lua uniquement. Démarre une configuration du monde en effaçant les régions précédentes. |
| `setWorldRegionFog` | `key: string`, `cellRect: sf.IntRect`, `settings: Engine.MapFogSettings` | — | Lua uniquement. Définit un brouillard régional rogné à `cellRect`. |
| `removeWorldRegionFog` | `key: string` | — | Lua uniquement. |
| `clearFog` | — | — | Efface la configuration du brouillard de base et des régions. |
| `getSettings` | — | `Engine.MapFogSettings` | Renvoie une copie des paramètres de base. |
| `getWorldRegionSettings` | `key: string` | `Engine.MapFogSettings \| nil` | Lua uniquement. Renvoie une copie des paramètres ou `nil`. |

Le brouillard n’a pas d’appels globaux `update` ou `drawOverlay` :

- **Rendu procédural :** la composition de la carte échantillonne le bruit procédural GPU en coordonnées du monde au temps absolu de l’image, après la composition des matériaux et des lumières et avant la météo et les particules au premier plan. Aucun chemin de texture de brouillard n’est requis.
- **Superposition du monde :** le brouillard de base du monde se compose en premier, suivi du brouillard des enfants résidents, rogné à leur placement, dans un ordre de placement stable. Des paramètres et un temps identiques produisent un bruit continu entre placements voisins.
- **Éclairage :** le brouillard éclairé échantillonne la lumière ambiante et directe de la scène ; le brouillard non éclairé affiche sa couleur configurée. Voir [Engine.MapFogSettings](<../Engine/Cartes et matériaux.md#mapfogsettings>) pour les champs et les valeurs par défaut.

## PanoramaController

Gère le panorama de fond rendu derrière la carte. Toutes les méthodes sont statiques.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `applyFromMapData` | `mapData: GlobalCore.MapPanoramaSettings` | — | Statique. |
| `clear` | — | — | Statique. |
| `isActive` | — | `bool` | Statique. Pure. |

`MapPanoramaSettings` accepte une table Lua avec un champ de chaîne `panorama` :

- Un `panorama` absent ou `nil` vaut `""` par défaut, ce qui désactive le fond.
- Les champs de carte supplémentaires sont ignorés ; un type invalide lève une erreur.
- `applyFromMapData` et `applyWorldFromMapData` partagent cette configuration. Un chemin non vide charge la texture immédiatement et propage les échecs de chargement.

`getPath()` renvoie le chemin du panorama actuel. Le rendu du panorama passe par le compositeur partagé, avec une mise à l’échelle de couverture et un défilement dépendant de la caméra.

## GameMapBase

Fournit aux cartes un cache natif de praticabilité, le suivi de l’occupation par les acteurs, les requêtes de franchissement entre cases et la visibilité des régions déconnectées.

- **Caches indépendants :** la praticabilité du terrain et l’occupation par les acteurs actifs sont mises en cache séparément. La création et la destruction d’acteurs, la synchronisation de la vue et l’endormissement ou le réveil du monde mettent à jour l’occupation sans reconstruire la grille du terrain.
- **Synchronisation incrémentale :** la synchronisation retire les acteurs qui quittent la vue active et ne met à jour que les acteurs ajoutés ou les empreintes modifiées, en conservant l’occupation inchangée et l’ordre relatif des acteurs conservés. Les acteurs masqués restent enregistrés et appliquent leur visibilité actuelle lors des requêtes.
- **Maintenance du cache :** `rebuildPassabilityCache(size)` reconstruit la praticabilité du terrain, actualise l’occupation par les acteurs et renvoie la grille booléenne du terrain (ou une grille vide pour un monde creux). `invalidatePassabilityCache()` marque la praticabilité du terrain et la visibilité des régions déconnectées pour actualisation sans effacer l’occupation par les acteurs ; les API d’édition de terrain du projet Game l’appellent automatiquement.
- **Mises à jour manuelles de l’occupation :** après avoir modifié manuellement la position sur la carte ou les limites d’un acteur actif, appelez `updateActorOccupancy(actor)` pour actualiser ses cellules occupées. Cette méthode n’enregistre pas un acteur absent de la vue active (y compris un acteur de monde endormi). Les mises à jour de cycle de vie et par lots purgent l’occupation en attente avant les requêtes d’acteurs suivantes.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `playParticleOnce` | `particleKey: string`, `worldPosition: sf.Vector2f`, `parameters: table<string, number\|sf.Color\|sf.Vector2f> = nil`, `sourcePosition: sf.Vector2f = nil` | `float`, `Engine.AnimationTimeTag[]` | Joue un cycle à une position fixe en pixels dans le monde. Le sélecteur Blueprint utilise `Enums.Particle`. |
| `generateDataFromMap` | `size: sf.Vector2u`, `materialMap: any[][]`, `smooth: bool` | `sf.Texture` | — |
| `rebuildPassabilityCache` | `size: sf.Vector2u` | `bool[][]` | — |
| `updateActorOccupancy` | `actor: Engine.Actor` | — | — |
| `getActorsAt` | `x: int`, `y: int` | `Engine.Actor[]` | — |
| `getActorsInRange` | `x: int`, `y: int`, `radius: int` | `Engine.Actor[]` | — |
| `getCollisionAt` | `x: int`, `y: int`, `selfActor: Engine.Actor` | `Engine.Actor[]` | — |
| `getOverlapsAt` | `x: int`, `y: int`, `selfActor: Engine.Actor` | `Engine.Actor[]` | — |
| `setTilemap` | `tilemap: Engine.Tilemap` | — | — |
| `syncActorsRef` | `actors: any` | — | — |
| `setHideDisconnectedRegions` | `enabled: bool` | — | — |
| `setVisibilityObserver` | `position: sf.Vector2i? = nil` | — | — |
| `isCellVisible` | `position: sf.Vector2i` | `bool` | Pure. |
| `isActorVisibleOnMap` | `actor: Engine.Actor` | `bool` | Pure. |
| `getVisibilityRevision` | — | `int` | Pure. |

`playParticleOnce` attend une clé sensible à la casse, relative à `Data/Particles`, sans extension. La méthode désactive la boucle et le préchauffage pour cette instance uniquement, en conservant les réglages des rafales du cycle et de l’animation des textures. Elle renvoie le maximum de `delay + duration` en secondes sur les pistes visuelles indépendantes actives, puis les étiquettes temporelles de l’effet par ordre chronologique ; ni la durée des extraits audio ni la disparition progressive d’un ruban ne prolongent la durée renvoyée. Une clé vide ou une ressource valide sans piste visuelle indépendante active renvoie `0` et une liste vide ; une [piste sonore](<../../../../Guide de l’éditeur/Particules communes.md#pistes-sonores>) active avec des événements sans piste visuelle indépendante active lève une erreur, tout comme une clé non vide invalide ou une coordonnée non finie. Les pistes sonores jouent une fois à `worldPosition`, et les particules vivantes se terminent naturellement sauf si la carte change ou si la scène se termine.

Le troisième argument facultatif fournit les valeurs initiales des [paramètres nommés](<../Engine/Temps, rendu et particules.md#emitter>) pour cette lecture uniquement ; un nom inconnu, un type incompatible ou une valeur invalide déclenche une erreur. Dans le modèle Tour magique, cet appel teinte les étincelles et les braises tout en réduisant de moitié le nombre d’étincelles et l’intensité de l’onde de choc :

```lua
local duration, tags = map:playParticleOnce("Sparks", position, {
    HitTint = sf.Color.new(255, 180, 120, 255),
    Intensity = 0.5,
    Size = 1.2,
    DistortionStrength = 0.5,
})
```

Le quatrième argument facultatif indique l’origine de l’attaque en pixels du monde. Pour les [arcs](<../../../../Guide de l’éditeur/Particules communes.md#rubans-et-traînées>), l’angle de cette origine vers `worldPosition` s’ajoute à `rotationOffset` (omettez-le ou passez la position cible pour conserver la direction configurée ; les sprites gardent leur propre direction). Passez `nil` pour la table de paramètres lorsque seule l’origine est nécessaire :

```lua
local duration, tags = map:playParticleOnce("SwordSlash", targetCentre, nil, attackerCentre)
```

Cet appel ne renvoie aucune référence à l’émetteur. Pour suivre une cible mobile, utilisez le composant `EmitterComponent` d’un acteur ou un `EmitterView` dans l’interface et [mettez à jour la cible nommée](<../Engine/Temps, rendu et particules.md#emitterforcefield>) de son émetteur.

Les méthodes réservées au runtime (`metadata = false`) couvrent les requêtes synchrones de transition de chemin (`_createPathTransitionQuery`), l’état de préparation des régions creuses, `getSparseWorldRegionIndexAt(position)` indexé à partir de 1, ainsi que l’installation et le retrait des régions.

### Requêtes sur les instances de sprites

Ces méthodes de la carte active permettent d’identifier chaque [instance de sprite](<../Engine/Types de gameplay.md#instancedspritecomponent>). Un résultat contient l’acteur hôte, le composant et l’identifiant stable `instanceId`. Conservez le composant avec l’identifiant, car deux composants peuvent attribuer le même numéro. Une instance qui couvre plusieurs cases ne figure qu’une fois dans la liste.

`cell` et `position` désignent des cases de la carte, numérotées à partir de zéro. Les autres coordonnées, les dimensions et le rayon s’expriment en pixels logiques du monde. Les tests utilisent le rectangle englobant aligné sur les axes après transformation de l’image entière, pixels transparents compris. Le déplacement des sommets par le matériau n’affecte que le rendu. Une instance masquée, sans texture ou de surface nulle est ignorée, tout comme celles d’un acteur masqué, inactif ou placé sur un calque masqué.

| Méthode | Paramètres | Retour | Comportement |
|---|---|---|---|
| `getInstanceHitsAt` | `cell: sf.Vector2i` | `Engine.InstancedSpriteHit[]` | Toutes les instances occupant cette case sur les calques visibles. |
| `pickInstance` | `point: sf.Vector2f` | `Engine.InstancedSpriteHit?` | L’instance au premier plan à ce point, ou `nil`. |
| `getInstanceHitsInRect` | `rect: sf.FloatRect` | `Engine.InstancedSpriteHit[]` | Toutes les instances dont l’intersection avec le rectangle a une surface positive. |
| `getInstanceHitsInCircle` | `center: sf.Vector2f`, `radius: float` | `Engine.InstancedSpriteHit[]` | Toutes les instances qui touchent ou recouvrent le disque, même partiellement. |
| `getInstanceHitsOverlappingActor` | `actor: Engine.Actor` | `Engine.InstancedSpriteHit[]` | Toutes les instances qui croisent le sprite principal ou une instance de l’acteur. L’acteur lui-même et ses descendants sont exclus. |
| `traceInstanceSegment` | `start: sf.Vector2f`, `end: sf.Vector2f` | `Engine.InstancedSpriteHit?` | L’intersection la plus proche de `start` sur le segment qui va jusqu’à `end`, ou `nil`. À distance égale, l’instance au premier plan est prioritaire. |
| `getInstanceCollisions` | `actor: Engine.Actor`, `position: sf.Vector2i` | `Engine.InstancedSpriteHit[]` | Les instances qui bloquent l’empreinte de l’acteur à la destination tentée. Les deux acteurs doivent avoir activé les collisions. |
| `getInstanceOverlaps` | `actor: Engine.Actor` | `Engine.InstancedSpriteHit[]` | Les instances qui occupent une case en commun avec l’acteur à sa position actuelle, quel que soit le réglage des collisions. |

Les six requêtes spatiales de `getInstanceHitsAt` à `traceInstanceSegment` sont des nœuds Blueprint purs qui ne possèdent que des broches de données. Elles détectent aussi la partie d’une instance visible déjà chargée qui dépasse les limites de la carte. Le déplacement et la recherche de chemin restent limités à la carte. Aucune nouvelle région n’est chargée par une requête.

**Requêtes par case, point, zone ou segment :** la visibilité suit `isActorVisibleOnMap`, y compris le masquage des régions déconnectées. Les résultats vont du premier plan vers l’arrière-plan. Sur un même calque, le dernier acteur dessiné est prioritaire, puis la dernière instance ajoutée à son composant. Ces requêtes fonctionnent même si les collisions sont désactivées. Le champ `blocking` indique alors la valeur de `collisionEnabled` de l’hôte. Les coordonnées doivent être finies. Une dimension ou un rayon négatif provoque une erreur.

Le champ `point` contient le point sélectionné, la première intersection le long du segment ou le point du rectangle englobant le plus proche du centre du disque. Pour un rectangle, un acteur ou une case, il indique le centre de la zone commune.

**Requêtes de déplacement :** ces requêtes ignorent l’acteur en mouvement et ses descendants, puis examinent le calque occupé le plus haut de chaque case. Le masquage des régions ne modifie que l’affichage. Dans une case, les collisions suivent l’ordre inverse du dessin et les chevauchements suivent l’ordre du dessin. Le champ `cell` conserve la première case touchée et `point` donne le centre de son intersection avec l’instance. Le champ `blocking` vaut `true` pour les collisions et `false` pour les chevauchements.

La modification des instances actualise automatiquement les cases occupées. Les espaces entre elles restent libres. Un hôte sans sprite principal occupe uniquement les cases de ses instances. Les méthodes `getActorsAt`, `getActorsInRange`, `getCollisionAt` et `getOverlapsAt` renvoient toujours l’hôte une seule fois.

### Visibilité des régions

Pour les cartes ordinaires finies, les API de visibilité fonctionnent ainsi :

- `setHideDisconnectedRegions(enabled)` active ou désactive le masquage des régions (`getHideDisconnectedRegions()` est un getter réservé au runtime).
- `setVisibilityObserver(position)` accepte une cellule `sf.Vector2i` pour les aperçus ; passer `nil` reprend le suivi du joueur.
- `isCellVisible(position)` renvoie `true` pour une cellule infranchissable, même si le rendu remplace son décor par des tuiles de mur. Pour une cellule praticable, la fonction indique si sa région est visible.
- `isActorVisibleOnMap(actor)` vérifie l’acteur et chacun de ses ancêtres selon leurs indicateurs de visibilité et les règles de région : les ancres praticables utilisent leur région, tandis que les ancres infranchissables exigent que le rectangle d’image transformé chevauche une cellule praticable visible.
- `getVisibilityRevision()` renvoie la révision actuelle pour les caches d’affichage et d’aperçu, en suivant les modifications de terrain même lorsque le masquage est désactivé. Les requêtes de visibilité purgent les mises à jour en attente avant de renvoyer leur résultat.

Les modifications de terrain reconstruisent la connectivité et les sources de remplacement. Se déplacer au sein d’une même région réutilise le masque ; entrer dans une autre région ou basculer le masquage échange des calques d’affichage distincts sans modifier la carte de tuiles sous-jacente, en réutilisant les ressources du moteur de rendu et l’état d’occlusion des calques, de sorte que seules les lumières affectées par les cellules modifiées se redessinent. Pour les règles de sélection et les effets sur le gameplay, voir [Global.GameMap](<../../Global APIs/GameMap.md#régions-déconnectées>).

## Rendu de carte partagé

`GlobalCore.GameMapRenderer` adapte l’état vivant de la carte et des acteurs au `MapRenderer` de Core :

- `renderFrame(ambientLight, time, applyPlayerCover, materialRevision, drawLayerEffects, drawOverlay)` rend les matériaux, l’éclairage, la réflexion, le panorama et le brouillard. Il recueille aussi les déplacements des émetteurs d’acteurs et des effets à lecture unique pour la [composition de la caméra](<Caméra et focus.md#camera>).
- `drawLayerEffects(layerName, target, states)` s’exécute une fois par calque et par image, et `drawOverlay()` une fois par image pour les surcouches des composants. Ces deux callbacks dessinent uniquement dans la vue principale et sont exclus des reflets ; le gameplay avance lors des mises à jour normales.
- `drawContent` préserve les états de rendu fournis pour le dessin hors écran.
- `prewarm(ambientLight, time)` rend une image éclairée complète vers la cible hors écran du moteur de rendu lorsqu’elle est appelée explicitement (le rendu normal des cartes et des mondes ne l’appelle pas automatiquement) ; `setFogController(controller)` attache le contrôleur de brouillard de la carte et `setLayerOrder(names)` suit les changements de calques du monde.

Attendez la fin de l’appel à `renderFrame`, `drawContent` ou `prewarm` avant de rappeler l’une de ces méthodes sur le même moteur de rendu. Par exemple, lancer une seconde image depuis `drawOverlay` provoque une erreur. Dessinez la superposition dans l’image en cours ou reportez le rendu suivant à la fin de cette image.

Pour le moteur de rendu partagé et le flux de données des aperçus de l’éditeur, voir [PreviewHost : architecture et flux de données](<../../../../PreviewHost/Architecture et flux de données.md>). Pour les options d’affichage de l’éditeur, voir [Aperçus de carte et de monde](<../../../../PreviewHost/Aperçus de carte et de monde.md>).

## Rendu d’aperçu statique

`GlobalCore.PreviewSprite` et `GlobalCore.GameMapRenderer` sont des API Lua réservées au runtime (`metadata = false`) et ne créent pas de nœuds Blueprint. `PreviewSprite.new(table)` accepte ces champs :

| Champ | Type | Valeur par défaut | Description |
|---|---|---|---|
| `layer` | `string` | — | Nom du calque cible. |
| `texture` | `sf.Texture \| nil` | `nil` | Texture conservée. Avec `nil`, le sprite principal est ignoré, mais la transformation et le rôle de parent sont conservés. |
| `instancedSpriteComp` | `Engine.InstancedSpriteComponent \| nil` | `nil` | Groupe de sprites facultatif, dessiné même si le sprite principal n’a pas de texture. |
| `rect` | `sf.IntRect` | — | Rectangle source en pixels de texture. |
| `position` | `sf.Vector2f` | — | Ancre en pixels, en coordonnées de carte. |
| `mapPosition` | `sf.Vector2i` | — | Cellule utilisée pour les vérifications de visibilité de région. |
| `translation` | `sf.Vector2f` | — | Décalage d’affichage en pixels. |
| `rotation` | `float` | `0` | Rotation en degrés. |
| `scale` | `sf.Vector2f` | `[1, 1]` | Facteurs d’échelle. |
| `origin` | `sf.Vector2f` | — | Origine en pixels. |
| `visible` | `bool` | `true` | Indicateur de visibilité propre à l’enregistrement. |
| `parentIndex` | `int` | `-1` | Index à partir de zéro d’un enregistrement parent antérieur, ou `-1` pour une racine. |
| `surfaceProperties` | [`Engine.SurfaceProperties`](<../Engine/Cartes et matériaux.md#surfaceproperties>) | `{}` | Teinte, opacité, blocage de la lumière et influence de l’éclairage. |
| `material` | `string` | `""` | Chemin de la ressource de matériau. |
| `materialParameters` | `Dict[string, any]` | `{}` | Surcharges de paramètres de matériau par instance. |

L’installation et les mises à jour des aperçus statiques suivent ces règles :

- `renderer:setPreviewSprites(records)` exige un moteur de rendu créé avec `previewOnly = true`. Il conserve les ressources d’affichage et préserve l’ordre des enregistrements au sein de chaque calque configuré. Les parents doivent précéder les enfants ; des index de parent invalides font échouer l’appel sans remplacer les enregistrements installés. Passer un tableau vide ne dessine aucun sprite statique ; avant l’installation d’enregistrements, le moteur de rendu utilise son contrat ordinaire de rendu des acteurs.
- `renderer:setPreviewVisibility(flags)` exige des enregistrements installés et un booléen par enregistrement, dans le même ordre. Il met à jour la visibilité propre de chaque enregistrement, tandis que la visibilité effective applique aussi les ancêtres et les règles de région de la carte. La géométrie est déjà résolue en coordonnées de carte ; `parentIndex` contrôle la visibilité, pas la composition des transformations.
- Le dessin des matériaux statiques utilise l’image actuelle, les paramètres d’instance et le temps absolu fourni (`0` pour les aperçus d’étage), en combinant les transformations du sprite et de l’appelant, y compris les décalages du monde. Un matériau invalide lève une erreur. `GameMapBase::isSpriteVisibleOnMap(position, bounds, transform)`, réservé au natif, partage le test de visibilité géométrique avec les acteurs vivants et n’est pas lié à Lua.

## WorldStreamingState

Suit les files de demande, l’ordonnancement par caméra, la comptabilité du cache LRU, l’éviction et les statistiques de streaming des mondes composites, avec des index de région à partir de 1. Toutes les méthodes sont réservées au runtime (`metadata = false`) ; Blueprint utilise des nœuds contextuels de carte du monde.

- **Énumérations :** `WorldRegionState` expose `Unloaded`, `Reading`, `Prepared`, `Active` et `Dormant`. `WorldRegionDemand` expose `None`, `Prepared` et `Active`.
- **Ordonnancement par priorité :** l’ordonnancement par caméra place les régions Active d’abord, puis trie par distance au carré des centres, en départageant les égalités par index de région.
- **Intégration à la boucle Lua :** Lua appelle `updateCameraCenter` et `updateDemand`, consomme `takeReadBatch` et `takePublishItem`, signale l’achèvement ou l’annulation des lectures et des publications, marque l’activation, la désactivation et l’éviction, et interroge `getEvictionList` et `getStats`. Les fichiers, les constructeurs et les charges utiles restent détenus par Lua.
