# Engine : Cartes et matériaux

Cette page documente les paramètres de brouillard de carte (`MapFogSettings`), les calques de tuiles et les cartes de tuiles (`TileLayer`, `Tilemap`, `TileLayerData`), les définitions de tilesets et d’AutoTiles (`AutoTile`, `Tileset`, `SurfaceProperties`), ainsi que le graphe de matériaux 2D et les API de préparation des caches graphiques. Les tableaux de méthodes d’instance omettent le receveur implicite `self`, exposé comme première broche cible Blueprint. Les constructeurs et les méthodes statiques ne prennent pas de receveur.

Les références de matériau utilisent des chemins complets `Data/Materials/...json`, tandis que `AutoTile.fileName` et `Tileset.fileName` utilisent des chemins de texture `/Game/Assets/Autotiles/...` et `/Game/Assets/Tilesets/...`.

## MapFogSettings

`Engine.MapFogSettings.new(table)` crée la configuration de brouillard typée consommée par les cartes et le moteur de rendu natif. Les champs omis conservent ces valeurs par défaut :

| Propriété | Type | Valeur par défaut | Description |
|---|---|---|---|
| `enabled` | `bool` | `false` | Active le calque de brouillard. |
| `colour` | `sf.Color` | `[255, 255, 255, 255]` | Couleur et alpha du brouillard (blanc opaque). |
| `density` | `float` | `0.5` | Densité dans `[0, 1]` ; `0` n’a aucun effet visible. |
| `scale` | `float` | `256` | Échelle de bruit positive, en pixels du monde. |
| `velocity` | `sf.Vector2f` | `[15, 15]` | Vitesse de dérive en pixels du monde par seconde. |
| `turbulence` | `float` | `0.5` | Intensité de déformation du bruit dans `[0, 1]`. |
| `seed` | `int` | `0` | Graine déterministe signée sur 32 bits. |

Les champs numériques doivent être finis. La construction Lua native accepte des valeurs `sf.Color` et `sf.Vector2f` ; les JSON sérialisés de carte et de monde stockent un objet `fog` complet contenant les sept champs, avec `colour` sous forme de quatre canaux entiers dans `[0, 255]` et `velocity` sous forme d’un tableau de deux nombres. Les champs inconnus et l’ancien format de brouillard texturé sont rejetés par l’analyseur de données de carte.

```lua
local settings = Engine.MapFogSettings.new({
    enabled = true,
    colour = sf.Color.new(210, 225, 240, 255),
    density = 0.4,
    scale = 256,
    velocity = sf.Vector2f.new(15, 15),
    turbulence = 0.5,
    seed = 42
})
gameMap:setFogSettings(settings)
```

## TileLayer

**Hérite de :** `Engine.TileLayerGraphics`

Stocke la géométrie de tuiles et d’AutoTiles organisée en chunks de `32×32` cellules, si bien que seuls les chunks qui intersectent la vue se dessinent. Construire avec `deferred = true` active la construction incrémentale des chunks à l’exécution ; le streaming des mondes creux interroge la disponibilité des chunks via `isCellBuilt(position)` (`metadata = false`).

Obtenez les textures d’AutoTile via `TextureManager.requestAutoTile` avant de construire les calques (surtout pour les cartes chargées en streaming), afin que les calques et les régions du monde réutilisent les pages d’atlas préparées. Lorsqu’on lui fournit directement une `sf.Texture` non gérée (par exemple issue de `TextureManager.load` ou d’une texture inscriptible), le calque capture un instantané GPU de ses pixels source pendant la construction — y compris en mode différé — et compose chaque page d’atlas à la première utilisation ; les copies d’affichage réutilisent les atlas du calque source. Voir [état de préparation des requêtes d’AutoTile](<../GlobalCore/Gestionnaires de ressources.md#textureloadrequest>).

La propriété Lua `layer.visible` donne directement accès à l’indicateur de visibilité du calque. En C++, utilisez `getOwnVisible()` et `setOwnVisible(value)`. Les méthodes `getVisible()` et `setVisible(value)` peuvent être redéfinies. Sur une carte ordinaire, la [visibilité des calques](<../../Global APIs/GameMap.md#visibilité-des-calques-en-jeu>) influe aussi sur les déplacements et les interactions.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `visible` | `bool` | `true` | — |

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getName` | — | `name: string` | Pure. |
| `getTiles` | — | `tiles: int[][]` | Pure. |
| `getAutoTiles` | — | `autoTiles: any[][]` | Pure. |
| `getAutoTilePool` | — | `pool: Engine.AutoTile[]` | Pure. |
| `getVisible` | — | `bool` | Pure. |
| `setVisible` | `visible: bool` | — | — |
| `hasContent` | `position: sf.Vector2i` | `bool` | Pure. |
| `isDirectionPassable` | `position: sf.Vector2i`, `directionIndex: int` | `bool` | Pure. |
| `getGridSize` | — | `sf.Vector2u` | Pure. |
| `buildNextChunk` | — | `bool` | Lua uniquement (`metadata = false`). |
| `buildChunk` | `chunkX: int`, `chunkY: int` | `bool` | Lua uniquement (`metadata = false`). |
| `buildChunks` | `chunkCoords: sf.Vector2i[]` | `bool` | Lua uniquement (`metadata = false`). Construit en lot les chunks demandés non encore construits (en parallèle sur les hôtes natifs multicœurs). |
| `requestChunkBuild` | `chunkX: int`, `chunkY: int`, `priority: int` | — | Met en file un instantané aux coordonnées de chunk indexées à partir de zéro. Répéter la requête peut augmenter sa priorité. |
| `publishChunkBuild` | `chunkX: int`, `chunkY: int`, `wait: bool` | `bool` | Publie une requête terminée. Renvoie si ce chunk est construit. Passez `true` pour attendre une requête en cours. Les changements de terrain peuvent invalider une requête ; redemandez-la donc avant de réessayer. |
| `cancelChunkBuilds` | — | — | Abandonne les requêtes en attente de ce calque. Les chunks publiés restent disponibles. |
| `isChunkBuilt` | `chunkX: int`, `chunkY: int` | `bool` | Lua uniquement (`metadata = false`). |
| `isBuildComplete` | — | `bool` | Lua uniquement (`metadata = false`). |

Les méthodes de rendu réservées au C++ (`TileLayer::updateBlock` et `setAnimationTime(seconds, interval)`) ne sont pas liées à Lua : `updateBlock` met à jour un bloc rectangulaire de cellules et reconstruit les chunks déjà construits affectés, y compris les voisins d’AutoTile, tandis que `setAnimationTime` échantillonne l’animation de façon absolue, si bien que rendre une miniature à l’instant zéro ne fait pas avancer une autre vue. La géométrie des tuiles, les changements de couleur et les changements réels d’image d’animation invalident les caches de rendu.

## Tilemap

Conteneur d’instances `Engine.TileLayer` ordonnées formant la géométrie de tuiles d’une carte.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `addLayer` | `layer: Engine.TileLayer` | — | — |
| `getLayer` | `name: string` | `layer: Engine.TileLayer` | Pure. |
| `getTilesData` | — | `tiles: any` | Pure. |
| `getAllLayers` | — | `layers: any` | Pure. |
| `getLayerNameList` | — | `layerNames: string[]` | Pure. |
| `getAutoTilesData` | — | `autoTiles: any` | Pure. |
| `getSize` | — | `size: sf.Vector2u` | Pure. |
| `updateAutoTileAnimation` | `deltaTime: float`, `frameInterval: float` | — | — |

## SurfaceProperties

`Engine.SurfaceProperties.new({ lightBlock = 0.4, opacity = 0.8 })` crée un ensemble de [propriétés de surface intégrées](<../../../../Guide de l’éditeur/Matériaux.md>) (une table vide utilise toutes les valeurs par défaut). Les nombres doivent être finis et dans la plage autorisée, et tout champ inconnu provoque une erreur. Un paramètre de graphe portant le même identifiant appartient à `materialParameters` et reste indépendant.

| Champ | Type | Défaut | Plage |
|---|---|---|---|
| `hue` | `float` | `0` | `[-360, 360]` |
| `opacity` | `float` | `1` | `[0, 1]` |
| `lightBlock` | `float` | `0` | `[0, 1]` |
| `lightingWeight` | `float` | `1` | `[0, 1]` |

Chaque acteur et chaque `CharacterView` possède son propre objet `surfaceProperties`, chaque lecture renvoyant la même instance. Écrivez `actor.surfaceProperties.opacity = 0.7` pour ne modifier que l’opacité ; affecter un objet ou une table au groupe entier copie ses valeurs dans l’objet existant en réinitialisant les champs omis aux valeurs par défaut du moteur (ainsi, `actor.surfaceProperties = Engine.SurfaceProperties.new({ opacity = 0.7 })` réinitialise aussi la teinte et les deux champs d’éclairage).

- **Copie et sérialisation :** `surface:copy()` renvoie un objet `Engine.SurfaceProperties` indépendant ; `surface:asDict()` renvoie une table Lua ne contenant que les valeurs qui diffèrent des valeurs par défaut du moteur.
- **Surveillance de champ :** utilisez `Class.monitor(actor.surfaceProperties, "opacity", callback)` pour [surveiller un champ](<../../../../Premiers pas/Ludork Lua avancé.md#utilitaires-de-classe>). Cet abonnement observe les écritures directes sur `opacity` ; remplacer l’objet `surfaceProperties` entier — y compris via le **Débogage en direct** — ne déclenche pas ce rappel.
- **Surcharges creuses :** les [surcharges de Blueprint et d’instance de carte](<../../../../Guide de l’éditeur/Matériaux.md#créer-et-affecter>) ne conservent que les champs explicitement définis à ce niveau, les champs omis restant hérités. Pour remplacer un `lightBlock` hérité de `0.4` par `0`, conservez le zéro explicite (que `asDict()` omettrait).

## AutoTile

`Engine.AutoTile.new(name, fileName, passable, material, surfaceProperties, materialParameters)` décrit un AutoTile (tous les arguments sont facultatifs). Les propriétés intégrées et les paramètres du graphe s’appliquent à la ressource entière ; un dictionnaire de paramètres non vide exige un matériau.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `name` | `string` | `""` | — |
| `fileName` | `string` | `""` | Chemin `/Game/Assets/Autotiles/...`. |
| `passable` | `bool` | `true` | — |
| `material` | `string` | `""` | — |
| `surfaceProperties` | [`Engine.SurfaceProperties`](#surfaceproperties) | `{}` | Propriétés intégrées, actives même si `material` est vide. |
| `materialParameters` | `Dict[string, any]` | `{}` | Surcharges par identifiant de paramètre exposé. |

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `asDict` | — | `any` | — |
| `fromData` | `data: any` | `Engine.AutoTile` | Statique. |

## Ressources de matériau

Les matériaux déclarés résident sous `Data/Materials/<name>.json` avec `type: "material"` et `version: 1`.

- **Valeurs par défaut et chemins :** un chemin vide (`""`) utilise la surface intégrée pour un acteur, un contrôle `CharacterView`, une tuile ou un AutoTile, chacun acceptant un seul matériau personnalisé. Un chemin non vide invalide provoque une erreur. Les textures auxiliaires utilisent des chemins canoniques `/Game/Assets/...`, et l’hôte fournit la texture du sprite, l’image actuelle, la transformation et le temps.
- **Programmes d’exécution :** le rendu lit `compiledContent` dans la ressource de matériau ; voir [Exportation des matériaux](<../../../../Guide de l’éditeur/Matériaux.md#exportation-des-matériaux>).
- **Surcharges d’aperçu en C++ natif :** `MaterialResource::load` charge les ressources d’exécution préparées, tandis que `MaterialResource::fromData` construit une ressource à partir d’une définition de graphe pour l’aperçu ou l’exportation dans PreviewHost. Les intégrations d’aperçu peuvent conserver un instantané `MaterialResource::Overrides` et l’activer par requête via `ScopedOverrides` sur le même thread d’aperçu (remplacez-le quand les documents changent ; les portées ne persistent pas entre les requêtes).

| Section du fichier | Contenu |
|---|---|
| `parameters` | Tableau d’entrées avec `id`, `type` et `default` stables, et `displayName`, `group`, `min` et `max` facultatifs. |
| `graph.nodes` | Nœuds avec `id`, `type` officiel, `inputs` et `properties`. Chaque entrée est un littéral ou `{ "node": "id", "port": "output" }`. |
| `graph.output` | ID du nœud de sortie `Surface`. |
| `rendering.maxVertexOffset` | Déplacement absolu maximal `[x, y]` en pixels locaux ; par défaut `[0, 0]`. |
| `editor.positions` | Map des ID de nœud vers leur position sur le canevas ; données d’éditeur uniquement. |

Les types de paramètre sont `bool`, `float`, `vec2`, `vec3`, `vec4`, `color` et `texture` (les vecteurs sont des tableaux numériques ; les couleurs sont quatre canaux normalisés dans `[0, 1]`). Le `displayName` facultatif ne change que le libellé dans l’éditeur, en laissant l’`id` stable inchangé. Les types non valides, les ID de paramètre inconnus et les valeurs hors plage échouent. Les graphes de matériau sont des graphes de flux de données typés et acycliques, sans broches d’exécution de gameplay ni nœuds GLSL personnalisés.

### Planification des caches graphiques

Après avoir défini le nom de l’application, appelez `Engine.planGraphicsCaches()` pour inspecter ensemble les sorties de matériau et les programmes de shader par défaut. Cette fonction renvoie un `Engine.GraphicsCachePlan` réservé à Lua (les appels répétés dans le même runtime partagent le plan actif). Interrogez `getStatus()` au fil des images successives :

| Statut | Action |
|---|---|
| `"planning"` | Attendez la fin des vérifications des entrées et du cache. |
| `"planned"` | Consultez `needsShaderCompilation()` pour le libellé de progression, puis appelez `startShaders()` même si le cache est valide afin de restaurer les programmes GPU. |
| `"shaders"` | La restauration ou la compilation des shaders est en cours. |
| `"ready"` | Appelez `getResult()` pour terminer. |
| `"failed"` ou `"cancelled"` | `getResult()` lève l’erreur d’échec ou l’erreur d’état d’annulation stockée. |

`getProgress()` indique la progression de l’étape en cours dans `0–1`. Attendez que la planification réussisse pour appeler `needsShaderCompilation()` et `startShaders()`.

> **Important :** le plan détient le verrou de préparation graphique tant qu’il attend dans `"planned"`, ce qui bloque les autres préparations. Appelez toujours `cancel()` pour arrêter le worker et libérer le verrou si vous abandonnez le plan ou quittez la scène prématurément. Pour des combinaisons d’étapes personnalisées, utilisez la [préparation des shaders](#préparation-des-shaders-en-mrb).

### Préparation des shaders en MRB

`Engine.prepareShaderCache(additionalPrograms = {})` renvoie un `Engine.ShaderCacheRequest` réservé à Lua (aucun nœud Blueprint). Appelez-la après avoir défini le nom de l’application, avant de charger les shaders du jeu ou de construire des éléments graphiques qui en ont besoin (le `SceneInit` par défaut utilise la [planification des caches graphiques](#planification-des-caches-graphiques)).

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getStatus` | — | `string` | Lua uniquement. Renvoie `"pending"`, `"ready"`, `"failed"` ou `"cancelled"` sans attendre. |
| `getProgress` | — | `float` | Lua uniquement. Renvoie la progression de la préparation dans `0–1`. |
| `getResult` | — | — | Lua uniquement. Ne renvoie rien sur Ready, relance l’erreur stockée sur Failed, ou lève une erreur d’état sur Pending/Cancelled. |
| `cancel` | — | — | Lua uniquement. Demande l’annulation et attend la fin du worker. |

Interrogez la requête au fil des images pour que l’écran d’initialisation puisse se mettre à jour, appelez `getResult()` sur Ready ou Failed pour propager les erreurs, et annulez la requête en quittant la scène d’initialisation.

- **Format de la liste de programmes :** `additionalPrograms` est un tableau de tableaux de chemins, chacun déclarant un programme avec des chemins `/Game/Assets/...` en `.vert`, `.geom` et `.frag` (en conservant les suffixes sources pour les ressources chiffrées). Lors de la préparation et du chargement, le moteur identifie le stade du shader sans tenir compte de la casse ASCII du suffixe tout en exigeant la casse exacte du nom de fichier dans le chemin (par exemple, `Fire.VERT` et `Fire.frag` dans le même répertoire forment une paire vertex/fragment). Les fichiers sans nom avant le suffixe (tels que `.frag`, contrairement à `.Fire.frag`) sont ignorés lors de l’analyse automatique et rejetés en cas de demande explicite.
- **Entrées automatiques et explicites :** la préparation par défaut couvre les programmes du moteur, les passes de matériau, les ressources autonomes et les paires vertex/fragment de même nom. Enregistrez les paires de noms différents, les programmes complets avec stade de géométrie, ou tout stade qui doit aussi se charger indépendamment de sa paire de même nom. Les entrées explicites excluent leurs chemins de l’appariement automatique et de l’inférence à stade unique ; listez donc chaque programme complet ou autonome que vous comptez charger.
- **Déduplication et conflits :** les entrées en double sont dédupliquées. Tant qu’une requête est en attente, un autre appel avec le même ensemble de programmes (quel que soit l’ordre ou les doublons) la réutilise, tandis qu’une liste de programmes différente est rejetée plutôt que fusionnée. Les stades de géométrie non pris en charge échouent sur le backend cible.

```lua
local request = Engine.prepareShaderCache({
    { "/Game/Assets/Shaders/Custom/Shared.vert", "/Game/Assets/Shaders/Custom/Tint.frag" }
})
```

Une fois l’état Ready atteint et `getResult()` réussi, les appels `ShaderManager.loadFull` correspondants peuvent charger ce programme ; les combinaisons non préparées échouent au lieu de compiler pendant le rendu. Voir [Rendu MRB](<../../../../Développement C++ natif/Compilation et organisation des modules.md#rendu-mrb>) pour les formats de plateforme, le chiffrement et la propriété du cache.

### Sorties Surface

| Sortie | Signification et valeur par défaut |
|---|---|
| `BaseColor` | RGB échantillonné depuis le sprite actuel. |
| `Alpha` | Transparence du sprite contrôlant la silhouette visible finale. |
| `Emission` | Émission RGB LDR locale (nulle par défaut) ; n’éclaire pas les autres objets. |
| `LightingWeight` | `1` accepte la lumière de la scène, `0` dessine sans éclairage, les valeurs intermédiaires mélangent. |
| `LightBlock` | Blocage de la lumière par pixel (`0` par défaut), combiné à l’`Alpha` final pour la transmission à travers la silhouette visible. |
| `ReflectionStrength` | Intensité du reflet dans `[0, 1]` (`0` par défaut), indépendante du blocage de la lumière et du poids de l’éclairage. |
| `ReflectionUpwards` | Booléen (`false` par défaut pour les reflets de lac vers le bas ; `true` pour les miroirs muraux vers le haut). |
| `VertexOffset` | Déplacement 2D local (nul par défaut). |

Règles d’évaluation du graphe et des nœuds :

- **Composition de surface :** `SurfaceInput` reçoit au départ le sprite échantillonné, `lightingWeight` et `lightBlock` ; un graphe peut laisser chaque canal non connecté pour le transmettre, lire sa valeur ou la remplacer. Après l’exécution des graphes, le moteur applique `hue` à la `BaseColor` obtenue avant l’éclairage et les reflets, puis multiplie l’`Alpha` obtenu une seule fois par `opacity` (y compris pour la transmission de la lumière et les reflets). La teinte et l’opacité de présentation de l’hôte s’appliquent chacune une seule fois. L’éclairage, l’émission et les reflets sont composés avant le mélange transparent afin que les objets au premier plan couvrent les surfaces émissives. Le HDR, le Bloom, les cartes de normales et le PBR ne sont pas pris en charge.
- **Nœuds officiels :** `Constant`, `Parameter` (`properties.id` sélectionne un paramètre exposé), `Time`, `LocalUV`, `TextureUV`, `LocalPosition`, `WorldPosition`, `FrameSize`, `SurfaceInput`, `SampleSprite`, `SampleTexture`, l’arithmétique scalaire/vectorielle, `Dot`, `Abs`, `Floor`, `Fract`, `Sin`, `Clamp`, `Smoothstep`, `Lerp`, `Compose`, `Swizzle` et `HueShift` (en degrés).
- **Coordonnées UV :** `LocalUV` fournit les coordonnées normalisées dans l’image courante, tandis que `TextureUV` les fournit sur toute la texture liée (les deux renvoient un `vec2` au stade fragment uniquement). Reliez `TextureUV.Value` à `SampleTexture.UV` pour échantillonner un atlas de masques reprenant la disposition du sprite.
- **Échantillonnage de sprite :** `SampleSprite` prend des UV locales à l’image et renvoie `Color`, `Alpha` et `RGBA`, en renvoyant transparent en dehors de l’image actuelle. Divisez les décalages en pixels par `FrameSize` avant de les ajouter à `LocalUV` ; l’échantillonnage d’AutoTile couvre la cellule complète assemblée, au-delà des jointures de demi-cellules.
- **Déplacement des sommets :** la branche `VertexOffset` peut utiliser des positions, le temps, des paramètres et des calculs, mais ne peut pas échantillonner de textures ; la sortie est bornée à `maxVertexOffset` et le culling tient compte de cette marge.

### Paramètres d’acteur

`actor.material` et `actor:getMaterial()` renvoient le chemin du matériau personnalisé ou `""` lorsqu’aucun matériau n’est affecté, [`actor.surfaceProperties`](#surfaceproperties) contient les réglages intégrés, et `actor.materialParameters` conserve les surcharges du graphe sélectionné dans un dictionnaire compatible JSON.

- Définissez le chemin avant les paramètres ; le modifier (y compris via `actor:setMaterial("")`) efface les anciennes surcharges tout en conservant les propriétés intégrées, tandis que réaffecter le même chemin conserve les surcharges.
- `getMaterialParameter(id)` renvoie la valeur effective ; `setMaterialParameter(id, value)` ne surcharge que cet acteur ; `resetMaterialParameter(id)` rétablit la valeur par défaut de la ressource. Remplacez l’ensemble des surcharges en affectant directement le dictionnaire (modifier une copie renvoyée ne met pas l’acteur à jour).

```lua
actor.surfaceProperties.opacity = 0.65
actor.surfaceProperties.hue = 20
actor:setMaterial("Data/Materials/Reflection.json")
actor:setMaterialParameter("reflectionStrength", 0.3)
```

Les valeurs par défaut du Blueprint et les surcharges de la carte enregistrent les propriétés intégrées, le chemin du matériau et le dictionnaire de paramètres. Persistez explicitement les modifications effectuées à l’exécution pour les conserver dans les sauvegardes ; la vitesse de déplacement est indépendante des matériaux.

[`Data/Materials/Reflection.json`](<../../../../Guide de l’éditeur/Matériaux.md#lacs-et-miroirs-muraux>) expose `reflectionStrength` (`0.5` par défaut), `reflectUpwards` (`false` par défaut) et `reflectionMask` (texture facultative, vide par défaut). Dans le modèle Tour magique, `Rainbow`, `Frozen`, `Burning`, `Petrify`, `Ghost`, `Poison`, `Crystallize` et `Hologram` n’exposent aucun paramètre, et `WaterWind` expose uniquement `strength`. Le moteur génère et lie les shaders ; les acteurs n’exposent ni chemins de shader bruts ni handles.

## TileLayerData

Enregistrement de données de construction pour construire un `Engine.TileLayer`. Le constructeur incrémental accepte les dimensions de la carte, après quoi `writeBlock` remplit des blocs rectangulaires indexés à partir de zéro ; des données aux dimensions incohérentes, aux lignes irrégulières ou hors limites échouent.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `layerName` | `string` | `""` | — |
| `layerTileset` | `Engine.Tileset` | — | — |
| `tiles` | `int[][]` | — | — |
| `autoTiles` | `any[][]` | — | — |
| `autoTilePool` | `Engine.AutoTile[]` | — | — |
| `autoTileKeys` | `string[]` | — | — |
| `layerTilesetKey` | `string` | `""` | — |

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `writeBlock` | `x: int`, `y: int`, `tileBlock: int[][]`, `autoTileBlock: any[][]` | — | Lua uniquement (`metadata = false`). |

## Tileset

Décrit une texture de tileset, la praticabilité par tuile, la praticabilité directionnelle sur quatre directions (`dir4`) et des surcharges de matériau creuses par tuile.

`Engine.Tileset.new(name, fileName, passable, materials, dir4, surfaceProperties, materialParameters)` accepte sept arguments facultatifs.

`materials`, `surfaceProperties` et `materialParameters` sont trois dictionnaires creux indexés par indice de tuile à partir de zéro (le JSON emploie des chaînes décimales comme clés et l’éditeur les enregistre dans l’ordre numérique). Omettez l’entrée de matériau pour un rendu normal ; une tuile peut ne définir que des propriétés intégrées, tandis que des surcharges de paramètres exigent un chemin de matériau non vide au même indice. `layer:getTilesetTileCount()` renvoie le nombre de tuiles de l’atlas, indépendamment de la taille de la carte.

Dans l’extrait de tileset ci-dessous, la tuile `3` bloque uniquement la lumière, tandis que la tuile `7` affiche aussi un reflet avec une opacité réduite :

```json
{
  "materials": { "7": "Data/Materials/Reflection.json" },
  "surfaceProperties": {
    "3": { "lightBlock": 1 },
    "7": { "lightBlock": 0.4, "opacity": 0.8 }
  },
  "materialParameters": { "7": { "reflectionStrength": 0.3 } }
}
```

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `name` | `string` | `""` | — |
| `fileName` | `string` | `""` | Chemin `/Game/Assets/Tilesets/...`. |
| `passable` | `bool[]` | — | — |
| `materials` | `Dict[int, string]` | `{}` | Map creuse des indices de tuile à partir de zéro vers les chemins de matériau. |
| `dir4` | `bool[][]` | — | — |
| `surfaceProperties` | `Dict[int, Engine.SurfaceProperties]` | `{}` | [Propriétés intégrées](#surfaceproperties) de chaque tuile. |
| `materialParameters` | `Dict[int, Dict[string, any]]` | `{}` | Surcharges par tuile et identifiant de paramètre exposé. |

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `asDict` | — | `any` | — |
| `fromData` | `data: any` | `Engine.Tileset` | Statique. |
