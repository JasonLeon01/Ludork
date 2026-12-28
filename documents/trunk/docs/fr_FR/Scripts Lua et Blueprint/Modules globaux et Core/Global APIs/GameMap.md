# Global.GameMap

`Global.GameMap` déclare l’API du projet au niveau de la carte pour la recherche du joueur et des acteurs, la création et la destruction d’acteurs, la praticabilité, la liaison de la caméra, les cartes de tuiles, les tuiles de terrain et l’environnement de carte. Les tables de méthodes d’instance de cette page omettent le receveur implicite `self` (`Global.GameMap.GameMap`), que les nœuds Blueprint exposent comme première broche de cible.

Source des métadonnées : `Scripts/Global/GameMap_meta.lua`

## Données de carte et constructeurs de région

Les déclarations partagées de données de carte appartiennent à `Global.GameMap.*` et `Global.WorldGameMap.*` dans leurs stubs respectifs. Ce sont des types d’annotation Lua ; ils n’ajoutent aucun constructeur et ne changent pas le format de fichier de carte.

| Espace de noms | Types |
|---|---|
| `Global.GameMap` | `MapDataBase`, `SerializedMapData`, `MapData`, `MapLayerData`, `MapEnvironmentData`, `SerializedMapFogSettings` |
| `Global.GameMap` | `SerializedTileCell`, `SerializedAutoTileCell`, `SerializedTileRow`, `SerializedAutoTileRow` |
| `Global.WorldGameMap` | `WorldMapData`, `WorldRegionData`, `WorldRegionEnvironmentData` |

`SerializedMapData` décrit les enregistrements de carte chargés, tandis que `MapData` décrit les données d’acteur normalisées et les valeurs d’environnement natives. Le module de projet `Source.SceneComponents.MapBuilder.MapDataParser` fournit des opérations d’analyse partagées pour les cartes ordinaires et les cartes enfants chargées en streaming :

- `ValidateMapData(data)` vérifie un enregistrement `Global.GameMap.SerializedMapData` selon les [règles d’ordre des calques de carte](<../../../Guide de l’éditeur/Tilesets, AutoTiles et cartes.md#tilesets-et-autotiles>). Il lève une erreur pour des données invalides sans modifier l’enregistrement.
- `NormaliseActorData(actorData)` renvoie un nouvel enregistrement `Global.Data.ActorData` qui préserve `bp` et `tag` et convertit `position` en coordonnées de cellule natives non signées (`sf.Vector2u`). Les positions ou coordonnées absentes valent zéro par défaut.

`NormaliseMap` applique les deux opérations à une carte ordinaire. Une région en streaming valide ses données de carte au début de la construction, puis normalise chaque acteur placé de manière incrémentale plutôt qu’en une seule passe initiale.

Le constructeur de monde par défaut lit le terrain JSON ou LDC dans des blocs natifs 8×8. Il applique les modifications de terrain sauvegardées actuelles avant de construire les chunks de géométrie 32×32 demandés. Les enregistrements d’acteurs et les autres métadonnées de carte sont livrés incrémentalement au thread logique Lua. Une fabrique de région personnalisée reçoit la table `SerializedMapData` complète.

La façade du monde reçoit `WorldMapData` et une fabrique injectée correspondant à cette signature :

```lua
---@param region Global.WorldGameMap.WorldRegionData
---@param data Global.GameMap.SerializedMapData
---@param priorityRect Global.WorldGeometry.CellRect | nil
---@return Global.WorldGameMap.RegionBuildState
```

`RegionBuildState` expose la progression de construction, la charge utile de région, ainsi que `step`, `prepareActors`, `prepareRect`, `areActorsReady`, `isCellReady` et `isRectReady`. `Global` consomme cette interface sans importer le constructeur du projet. `Source.SceneComponents.MapBuilder.WorldRegionBuildState.State` l’étend avec `layerBuildStates` (éléments de type `Source.SceneComponents.WorldLayerBuildState`). Les descripteurs d’acteurs du projet, les enregistrements de persistance, l’état de construction des calques et les caches d’aperçu d’étage restent dans `Source`.

Les constructeurs de région implémentent aussi le contrat de durée de vie des ressources :

| Membre | Contrat |
|---|---|
| `waitingForResources` | `true` lorsque la dernière étape de construction s’est terminée parce que des ressources demandées étaient en attente. Une étape ultérieure peut réessayer ; l’attente ne marque pas la région comme prête. |
| `waitingForGeometry` | La dernière étape attend un chunk demandé. Le streaming en arrière-plan interroge à nouveau lors d’une mise à jour logique ultérieure. |
| `setResourcePriority(priority)` | Met à jour les abonnements en attente actuels et la priorité des dépendances découvertes plus tard. Le monde fournit `1` pour les régions Active ou explicitement forcées et `0` pour les régions Prepared. |
| `resolvePendingResources()` | Termine de manière synchrone les chargements de ressources en attente déjà découverts, pour un vidage explicite. N’avance ni la construction des calques, ni les acteurs, ni la publication ; ceux-ci progressent par les étapes normales du constructeur. |
| `cancel()` | Libère les abonnements de ressources et ferme la coroutine de construction. Peut être appelé sans danger à plusieurs reprises lorsque la publication est annulée, que la région est évincée ou que le monde est détruit. Un constructeur annulé ne peut plus avancer. |

Le chargement des textures pendant la construction des cartes et des régions suit ces règles :

- **Cartes ordinaires :** la carte met en file les tilesets distincts via `TextureManager.request` et les AutoTiles via `TextureManager.requestAutoTile` sur tous les calques, avant de les résoudre pour la construction des calques.
- **Régions en streaming :** demandent les tilesets via `TextureManager.request` et les AutoTiles via `TextureManager.requestAutoTile` au fur et à mesure que l’analyse des dépendances les découvre, y compris les AutoTiles introduits par les modifications de terrain sauvegardées (les modifications de terrain à l’exécution résolvent aussi les AutoTiles via `requestAutoTile`). Le constructeur par défaut rassemble les dépendances sur tous les calques avant de construire ces calques, réutilise les requêtes dupliquées et ne lit le nombre d’images des AutoTiles qu’une fois les textures prêtes. Les acteurs placés, ajoutés et déplacés utilisent la même file de requêtes pour la texture de leur classe Blueprint et toute surcharge de texture d’instance. [TextureManager](<../Core Modules/GlobalCore/Gestionnaires de ressources.md#texturemanager>) possède la sémantique des requêtes, de la préparation d’atlas, des erreurs et de la mémoire.
- **Budgets du streaming en arrière-plan :** une attente de ressource met fin à l’étape de construction en cours, et une région en attente n’est tentée qu’une fois au maximum par mise à jour logique, afin que les autres régions conservent du budget. Les échecs de textures requises se propagent au lieu de produire un calque partiel.
- **Vidages synchrones :** `ensureRegionLoadedAt` et la préparation explicite du viewport résolvent les ressources en attente en vidant le constructeur, tandis que la préparation en arrière-plan utilise son budget temps normal.

## GameMap

**Héritage :** `GlobalCore.GameMapBase`

Une sortie de `getGameMap` se connecte aux paramètres déclarés comme `GlobalCore.GameMapBase`, y compris `Camera.setMap`. `setTerrainTile` et `setTerrainTiles` exposent des broches d’exécution Blueprint parce qu’elles modifient le terrain, et leurs broches de résultat rapportent les changements.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `HideDisconnectedRegions` | `bool` | `false` | — |
| `DefaultCoverAlpha` | `int` | — | — |
| `MapViewRect` | `sf.IntRect` | `nil` | Écran logique entier si non défini. |

### Façade de monde composite

Pour les manifestes de monde, `WorldGameMap` expose des coordonnées du monde adossées à un index creux natif de régions qui fournit la praticabilité, le Dir4, les matériaux et le terrain des enfants placés. Les trous sont praticables, et les requêtes ne chargent pas les enfants distants. Si un script déplace un acteur directement vers une cellule d’enfant non préparée, l’acteur dort pendant le streaming de cet enfant et le rejoint une fois la cellule de destination prête ; le déplacement ordinaire avec collision exige toujours que les cellules de destination soient prêtes.

- `getTilemap()` renvoie le stockage sous-jacent creux plutôt qu’un monde aplati.
- `getActorByTag` n’effectue aucune E/S et recherche les racines résidentes Active ou précédemment activées.
- Après avoir rattaché un acteur enfant à un acteur déjà enregistré dans le monde, appelez `spawnActor` sur la carte pour enregistrer le calque de l’enfant. L’enfant se met en veille et se réveille avec la racine de son arbre. À la réactivation, il conserve son calque et se dessine après son parent si les deux partagent le même calque. `ChildActorComponent` effectue cet enregistrement automatiquement. Si [la position enregistrée de l’enfant](<../../Gameplay par défaut/Données d’exécution, configuration et sauvegardes.md#persistance-des-acteurs-enfants>) se trouve dans une autre région, la racine reste dans sa région actuelle.
- `getGameplayCellRect()` renvoie une copie du rectangle de cellules sans charger de régions : les bornes complètes pour une carte ordinaire, ou les bornes Active pour une carte du monde (avec repli sur les bornes visibles tant que la zone Active n’existe pas).
- `prepareViewportAt` met en file ensemble les cartes enfants froides du voisinage de caméra requis, réutilise les lectures déjà en cours, termine leurs acteurs et leur publication, et effectue le rendu de la destination avant de revenir. Les placements environnants continuent leur streaming de manière asynchrone ; les échecs d’un enfant, d’un acteur ou d’une publication requis se propagent.

### Rendu et brouillard

Les cartes ordinaires, les mondes composites et les aperçus d’étage délèguent le contenu de carte au `MapRenderer` natif partagé. L’adaptateur de jeu préserve les callbacks d’acteurs, les particules, les Billboards, les effets de calque et la couverture du joueur des cartes ordinaires. Les régions du monde se dessinent dans l’ordre global des calques, et les lumières d’acteurs et les bloqueurs de lumière des tuiles partagent les coordonnées du monde, si bien que l’éclairage traverse les frontières de placement.

Le composant `Engine.LightComponent` fournit la lumière ponctuelle d’un acteur. Utilisez `getAmbientLight` et `setAmbientLight` pour la lumière ambiante.

Chaque `GameMap` possède un contrôleur de brouillard distinct. Les méthodes Lua runtime `getFogSettings()` et `setFogSettings(settings)` lisent une copie de ses `Engine.MapFogSettings` ou les remplacent. `getRegionFogSettings(path)` renvoie les paramètres d’un enfant du monde, ou `nil` lorsqu’il n’a pas de configuration résidente.

> **Remarque :** modifier une valeur de paramètres renvoyée par `getFogSettings()` ne modifie pas la carte. Passez la valeur mise à jour à `setFogSettings(settings)`.

### Notifications de changement sur la carte

En Lua, chargez les clés avec `local keys = require("Enums.MapEventKey")`. Par exemple, après `local token = Engine.subscribe(keys.ActorVisualChanged, handler)`, chaque changement concerné déclenche un appel synchrone à `handler(actor)`. Appelez `Engine.unsubscribe(token)` pour mettre fin à l’abonnement.

| Clé | Argument du rappel | Déclenchement |
|---|---|---|
| `ActorVisualChanged` | Acteur | Un acteur rejoint, quitte ou change de carte. Sur la carte, un changement de parent, de visibilité propre, d’état de destruction ou de dimensions du rectangle de texture déclenche aussi cet événement. Un déplacement ou un simple changement d’origine du rectangle ne le déclenche pas. |
| `AbilitySystemRevisionChanged` | Propriétaire du composant | Le numéro de révision d’un système de capacités doté d’un propriétaire change. |
| `RenderScaleChanged` | `nil` | L’échelle de rendu effective change. |
| `TileLayerShown` | `nil` | Un calque redevient visible ou `addLayer` remplace un calque de même nom. Vérifiez la visibilité actuelle du calque concerné. |
| `PlayerChanged` (`MapPlayerChanged`) | Carte | `setPlayer` modifie le joueur associé à la carte. |

La méthode Lua `map:requestRenderUpdate(callback)` permet de regrouper plusieurs changements. La carte appelle `callback(map)` une seule fois avant le prochain rendu de son contenu, avec la caméra ou hors écran, même si vous soumettez plusieurs fois la même fonction. L’ordre des rappels est indéterminé. Les demandes faites pendant les rappels attendent le rendu suivant.

Passez la même fonction à `map:cancelRenderUpdate(callback)` pour annuler une demande en attente. L’annulation ne modifie pas le groupe de rappels déjà sélectionnés pour le rendu en cours.

### Visibilité des acteurs

`getAllActors` et les recherches par tag incluent les instances masquées. Les requêtes par position et par rayon, la collision, le chevauchement et la recherche de chemin excluent les acteurs masqués par leur propre indicateur `visible` ou par celui d’un ancêtre. Le rendu exclut aussi leurs lumières attachées et leur blocage de lumière.

Le projet Game filtre les acteurs masqués des listes d’ennemis et des dangers de déplacement. Les changements de visibilité actualisent le danger mis en cache avant la prochaine requête, sans attendre de Tick.

### Visibilité des calques en jeu

Sur une carte ordinaire, les calques sont visibles par défaut. Appelez `map:setLayerVisible("bridge", false)` pour masquer le calque `bridge` et passez `true` pour le réafficher. `map:isLayerVisible("bridge")` renvoie son état de visibilité. Les deux méthodes lèvent une erreur si le calque est introuvable.

Le moteur ignore un calque masqué lors du rendu et des tests de franchissement du terrain. Ses acteurs ne reçoivent plus les mises à jour de la carte ni les événements `onCollision` ou `onOverlap`. Les requêtes par position ou par rayon, les tests de collision et de chevauchement et la recherche de chemin les ignorent aussi. Ils restent accessibles par tag et via `getAllActors()`.

Masquer un calque conserve ses acteurs et leurs indicateurs `visible` respectifs. Le réafficher ne déclenche pas à nouveau `onCreate`. Par exemple, un coffre déjà masqué sur le pont reste masqué lorsque le pont réapparaît.

Le changement concerne uniquement l’instance actuelle de la carte. Pour rétablir l’état du pont après un changement d’étage ou le chargement d’une sauvegarde, conservez cet état dans une variable de jeu. Dans `onCreate` d’un acteur placé sur un calque toujours visible, lisez la variable et transmettez sa valeur à [SetLayerVisible](<../../Fonctions de nœud/GameMap.md#gamemap>).

### Régions déconnectées

`GameMap.HideDisconnectedRegions` active le masquage natif des régions pour les cartes ordinaires finies. Configurez sa valeur de démarrage avec [`hideDisconnectedRegions` dans Tour magique](<../../../Modèles de jeu/Tour magique/Configuration de gameplay et sauvegardes.md#configuration-gameplay-partagée>), définissez la valeur par défaut du module avant de construire des cartes, ou appelez `setHideDisconnectedRegions(enabled)` sur une carte existante. `GameMap` ignore cette valeur par défaut pour `sparseWorldConfig` ; appeler le setter natif avec `true` sur un monde creux lève une erreur.

La connectivité et le remplacement des tuiles suivent ces règles :

- **Connectivité :** les régions utilisent une connectivité à quatre directions fondée uniquement sur la praticabilité des tuiles, déterminée par le calque visible le plus haut qui contient des tuiles dans chaque cellule. Les bords de carte limitent la connectivité ; les portes et les autres acteurs ne divisent pas les régions.
- **Les murs de remplacement** doivent partager un côté avec un autre mur dont les tuiles et AutoTiles sont identiques sur tous les calques visibles. Si la carte ne comporte qu’une région ou qu’aucune paire ne remplit cette condition, tous les murs peuvent servir de source.
- **Les cellules praticables** restent visibles dans la région de l’observateur. Ailleurs, elles reprennent les calques du mur admissible le plus proche, avec leurs textures, formes d’AutoTile et animations. La distance de Manhattan additionne les pas horizontaux et verticaux. À distance égale, le moteur privilégie la cellule la plus haute, puis la plus à gauche.
- Les murs qui ne servent pas de sources sont des **décors isolés**, comme les montants d’une boutique. Chaque décor appartient à la région avec laquelle il partage le plus de côtés. Depuis les autres régions, on voit à sa place le mur admissible le plus proche. En cas d’égalité, le moteur compte les côtés que les cellules praticables voisines de chaque région partagent avec d’autres décors isolés. La région qui en compte le plus l’emporte. Si l’égalité persiste ou qu’aucune cellule praticable ne touche le décor, celui-ci reste visible partout.
- **Observateur absent :** sans observateur valide (pas de joueur, position hors limites ou cellule d’observateur impraticable), toutes les cellules praticables et tous les acteurs sont masqués tandis que les murs restent visibles. Les aperçus fournissent une cellule d’observateur explicite.

La visibilité des acteurs suit ces règles géométriques :

- **Ancrages praticables :** les acteurs ancrés sur des cellules praticables suivent la région de leur cellule d’ancrage.
- **Ancrages impraticables :** le rectangle d’image local de l’acteur est transformé par sa position, sa translation, son origine, sa rotation et son échelle ; le quadrilatère résultant doit chevaucher une cellule praticable visible avec une aire positive (toucher un bord ne suffit pas). Les images entièrement à l’intérieur des murs ou d’aire nulle restent masquées. Cela permet aux torches fixées aux murs de suivre la pièce où pénètrent leurs graphismes.
- **Hiérarchie et étendue :** le test est géométrique plutôt que fondé sur l’alpha par pixel, et une image couvrant plusieurs régions se dessine en entier dès qu’elle chevauche la région visible. Chaque ancêtre doit indépendamment satisfaire la règle et son propre indicateur `visible` ; un parent masqué masque tous ses descendants.

Entrer dans une région la révèle et la quitter la masque à nouveau, sans stocker d’état d’exploration dans les sauvegardes. Le rendu supprime les acteurs des régions masquées, leurs descendants, les particules et lumières attachées, ainsi que le texte de dégâts dans les cellules masquées, sans modifier les indicateurs `visible` des acteurs, les données de terrain, la collision, la recherche de chemin ni les événements. Le manuel des monstres filtre via `isActorVisibleOnMap(actor)` avant de regrouper les ennemis.

Toute modification du terrain ou de la visibilité d’un calque et tout déplacement de l’observateur prennent effet dès la prochaine requête de visibilité, sans attendre le rendu. Le calcul de la cellule d’un acteur respecte les redéfinitions de `getMapPosition()`. Voir [GameMapBase](<../Core Modules/GlobalCore/Carte et brouillard.md#gamemapbase>).

### Fonctions et événements

La carte délègue `findPath(start, goal, actor, excludedAnchors?)` à la méthode Lua `findPathResult(start, goal, excludedAnchors, self)` de l’acteur et renvoie ses décalages successifs. Lua peut obtenir le résultat complet avec `map:findPathResult(start, goal, actor, excludedAnchors?)`. Les acteurs dépourvus de `findPathResult` renvoient un chemin vide.

Un algorithme de recherche personnalisé en Lua peut appeler `map:preparePathTransitionQuery(actor, start, goal)` pour obtenir une fonction synchrone `(fromX, fromY, toX, toY) -> boolean` qui vérifie le passage entre deux cases adjacentes. Elle tient compte du terrain, des restrictions directionnelles et de l’empreinte des acteurs. Sur une `WorldGameMap`, la méthode renvoie `nil` si le départ ou la destination n’est pas encore prêt.

En chemin, la recherche automatique contourne les acteurs sans collision qui implémentent `onOverlap`. Si l’hôte implémente uniquement `onInstanceOverlap`, seules les cases occupées par ses instances sont contournées. Le départ et la destination sont exemptés de cette règle. Le joueur peut donc se rendre volontairement sur un déclencheur.

Utilisez les [requêtes sur les instances de sprites](<../Core Modules/GlobalCore/Carte et brouillard.md#requêtes-sur-les-instances-de-sprites>) pour identifier une image précise. Passez la position de la souris ou du contact tactile en pixels d’affichage à `screenToWorldPosition` ou à `pickInstanceAtScreenPosition`. Les deux méthodes tiennent compte de l’échelle d’affichage, du décalage de la vue de carte et de la caméra. Elles renvoient `nil` hors de la vue ou en l’absence de caméra.

Dans une scène de carte, ce code colore en jaune l’instance au premier plan sous le pointeur.

```lua
local Engine = require("Engine")
local Maps = require("GlobalFunctions.GameMap")

local map = Maps.GetCurrentGameMap()
if map ~= nil then
    local hit = map:pickInstanceAtScreenPosition(Engine.Input.getMousePosition())
    if hit ~= nil and hit.component ~= nil then
        hit.component:setInstanceColor(hit.instanceId, sf.Color.Yellow)
    end
end
```

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getPlayer` | — | `player: Engine.Actor` | Pure. |
| `setPlayer` | `player: Engine.Actor` | — | Exécution (`default`). |
| `getAllActors` | — | `actors: Engine.Actor[]` | Pure. |
| `getActorsByPosition` | `position: sf.Vector2i` | `actors: Engine.Actor[]` | Pure. |
| `getActorByLayerAndPosition` | `layer: string`, `position: sf.Vector2i` | `actor: Engine.Actor` | Pure. |
| `getActorsByRange` | `position: sf.Vector2i`, `radius: int` | `actors: Engine.Actor[]` | Pure. |
| `getActorByTag` | `tag: string` | `actor: Engine.Actor` | Pure. |
| `isPassable` | `actor: Engine.Actor`, `targetPosition: sf.Vector2i` | `passable: bool` | Pure. |
| `spawnActor` | `actor: Engine.Actor`, `layer: string`, `emitCreateEvent: bool = true` | — | Exécution (`default`). |
| `createActor` | `actorClass: Engine.Actor`, `layer: string`, `kwargs: any`, `emitCreateEvent: bool = true` | `actor: Engine.Actor` | Exécution (`default`). |
| `destroyActor` | `actor: Engine.Actor` | — | Exécution (`default`). |
| `screenToWorldPosition` | `position: sf.Vector2i` | `point: sf.Vector2f?` | Pure. Renvoie les coordonnées en pixels du monde. |
| `pickInstanceAtScreenPosition` | `position: sf.Vector2i` | `hit: Engine.InstancedSpriteHit?` | Pure. Renvoie `nil` si aucune instance n’est touchée. |
| `getCamera` | — | `camera: GlobalCore.Camera` | Pure. |
| `setCamera` | `camera: GlobalCore.Camera` | — | Exécution (`default`). |
| `getTilemap` | — | `tilemap: Engine.Tilemap` | Pure. |
| `isLayerVisible` | `layerName: string` | `visible: bool` | Pure. |
| `setLayerVisible` | `layerName: string`, `visible: bool` | — | Exécution (`default`). |
| `getTerrainTile` | `layerName: string`, `position: sf.Vector2i` | `tileID: any` | Pure. |
| `getTerrainTilePositions` | `layerName: string`, `tileID: any` | `positions: sf.Vector2i[]` | Pure. |
| `setTerrainTile` | `layerName: string`, `position: sf.Vector2i`, `tileID: any` | `success: bool` | Exécution (`default`). |
| `setTerrainTiles` | `layerName: string`, `positions: sf.Vector2i[]`, `tileID: any` | `positions: sf.Vector2i[]` | Exécution (`default`). |
| `getAmbientLight` | — | `ambientLight: sf.Color` | Pure. |
| `setAmbientLight` | `ambientLight: sf.Color` | — | Exécution (`default`). |
| `getSize` | — | `size: sf.Vector2u` | Pure. |
| `getTopMaterial` | `pos: sf.Vector2i` | `topMaterial: string?` | Pure. |
| `findPath` | `start: sf.Vector2i`, `goal: sf.Vector2i`, `actor: Engine.Actor`, `excludedAnchors: sf.Vector2i[] = {}` | `path: sf.Vector2i[]` | Pure. |
| `isPathfindingPassable` | `actor: Engine.Actor`, `targetPosition: sf.Vector2i` | `passable: bool` | Pure. |
| `hasPathBlockingOverlapActor` | `actor: Engine.Actor`, `targetPosition: sf.Vector2i` | `hasActor: bool` | Pure. |
| `getScene` | — | `scene: GlobalCore.SceneBase` | Pure. |
| `addCommonTip` | `text: string` | — | Exécution (`default`). |
| `addDamageText` | `text: string`, `position: sf.Vector2f` | — | Exécution (`default`). |
