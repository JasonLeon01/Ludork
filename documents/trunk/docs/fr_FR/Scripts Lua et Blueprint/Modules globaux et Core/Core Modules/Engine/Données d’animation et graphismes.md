# Engine : Données d’animation et graphismes

Cette page documente les fonctions utilitaires graphiques d’`Engine`, la compression incrémentale d’animation (`AnimationCompressionRequest`), les enregistrements de données d’animation (de `AnimationKeyFrame` à `AnimationData`) et les primitives de rendu (`RectBase`, `TileLayerGraphics`). Les tables de méthodes d’instance omettent le receveur implicite `self`, exposé comme première broche de cible Blueprint ; les fonctions libres n’ont pas de receveur.

## Fonctions graphiques du module

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `BuildPixelGridVertices` | `origin: sf.Vector2f`, `size: sf.Vector2u` | `sf.VertexArray` | Lua uniquement (aucun nœud Blueprint). Construit six sommets de triangle par pixel en utilisant la coordonnée de texture du centre de ce pixel. Une entrée de taille nulle renvoie un tableau de triangles vide ; un dépassement du nombre de sommets lève une erreur. |
| `compressAnimation` | `source: Engine.AnimationSourceData \| nil`, `imageFormat: string = "png"` | `Engine.AnimationData` | Rend l’animation à partir des chemins de ressources complets de `source.assets`, en encodant les images en parallèle sur les plateformes natives. Une `source` `nil` ou vide ne produit aucune image ; sinon, la séquence renvoyée inclut toutes les images jusqu’à la fin du dernier segment visuel ou audio. |
| `getAnimationCacheFingerprint` | `sourcePath: string`, `frameAssets: string[]` | `string` | Lua uniquement (aucun nœud Blueprint). Renvoie une empreinte hexadécimale SHA-256 calculée sur les octets résolus de la définition, le format de cache PNG par défaut et les chemins et contenus effectifs des images fournies. Passez le chemin du fichier de définition et les chemins d’image complets `/Game/Assets/...` ; l’ordre des chemins et les doublons ne changent pas le résultat. Les erreurs de lecture des entrées se propagent à l’appelant. |

## AnimationCompressionRequest

`Engine.AnimationCompressionRequest` compresse un `Engine.AnimationSourceData` de manière incrémentale au fil des images, afin que les écrans de chargement restent réactifs. Il accepte les mêmes entrées et valeurs par défaut qu’`Engine.compressAnimation` et est réservé à Lua (`metadata = false`, aucun nœud Blueprint).

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `new` | `source: Engine.AnimationSourceData \| nil`, `imageFormat: string = "png"` | `Engine.AnimationCompressionRequest` | Statique. Lua uniquement. Démarre une requête de compression avec les mêmes sémantiques de source et de format que `compressAnimation`. |
| `step` | `milliseconds: number` | `bool` | Lua uniquement. À appeler sur le thread de jeu avec un budget de temps positif et fini. Fait avancer la mesure des images, la capture GPU et l’encodage : les plateformes natives encodent en arrière-plan, tandis que WebGL encode les images de façon synchrone tant qu’il reste du budget (une seule capture GPU ou l’encodage d’une image sur WebGL peut dépasser le budget). Renvoie `false` tant qu’il reste du travail en attente et `true` une fois prêt. |
| `takeResult` | — | `Engine.AnimationData` | Lua uniquement. Consomme et renvoie une seule fois l’`AnimationData` terminé, en fermant la requête. Lève une erreur si la compression n’est pas terminée ou si la requête est déjà fermée. |
| `cancel` | — | — | Lua uniquement. Annule les tâches d’encodage en attente, jette tout résultat partiel ou terminé et ferme la requête (peut être appelée plusieurs fois sans danger). |

Les échecs de compression se propagent depuis `step` ou `takeResult`, et les appels `step` ultérieurs sur une requête fermée lèvent une erreur.

## AnimationKeyFrame

Définit l’horodatage et les valeurs de transformation d’une image clé au sein d’un `AnimationSegment`.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `time` | `float` | `0` | — |
| `position` | `float[]` | — | — |
| `rotation` | `float` | `0` | — |
| `scale` | `float[]` | — | — |

## AnimationSegment

Représente un segment visuel ou audio minuté sur une `AnimationTimeline`.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `type` | `string` | `"frame"` | — |
| `asset` | `int` | `-1` | — |
| `startFrame` | `Engine.AnimationKeyFrame` | — | — |
| `endFrame` | `Engine.AnimationKeyFrame` | — | — |
| `flipX` | `bool` | `false` | — |
| `originalDuration` | `float` | — | — |

## AnimationTimeline

Contient une liste ordonnée d’entrées `AnimationSegment` formant une piste de chronologie.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `timeSegments` | `Engine.AnimationSegment[]` | — | — |

## AnimationTimeTag

Indique un instant nommé en secondes depuis le début d’une animation image par image ou d’un effet de particules communes.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `tag` | `string` | — | — |
| `time` | `float` | `0` | — |

## AnimationSourceData

Enregistrement d’animation source non compressé, consommé par `Engine.compressAnimation` et `Engine.AnimationCompressionRequest`. Les entrées `assets` non vides et les valeurs `AnimationSoundEntry.asset` qui en résultent utilisent des chemins `/Game/Assets/...` complets, avec une casse exacte.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `type` | `string` | — | — |
| `name` | `string` | — | — |
| `frameRate` | `int` | `0` | — |
| `frameCount` | `int` | `0` | — |
| `visualFrameCount` | `int` | — | — |
| `duration` | `float` | — | — |
| `visualDuration` | `float` | — | — |
| `timeTags` | `Engine.AnimationTimeTag[]` | — | — |
| `timeLines` | `Engine.AnimationTimeline[]` | — | — |
| `assets` | `string[]` | — | — |

## AnimationSoundEntry

Décrit un son lié à une plage d’images, intégré dans l’`AnimationData` compressé.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `asset` | `string` | — | Chemin `/Game/Assets/...` complet. |
| `startFrame` | `int` | `0` | — |
| `endFrame` | `int` | `0` | — |
| `originalDuration` | `float` | — | — |
| `stopAtEndFrame` | `bool` | — | — |

## AnimationData

Enregistrement d’animation compressé pour le runtime, lu par `Engine.AnimSprite` et `GlobalCore.Animation`.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `type` | `string` | `"compressedAnimation"` | — |
| `name` | `string` | — | — |
| `frameRate` | `int` | `30` | — |
| `frameCount` | `int` | `0` | — |
| `visualFrameCount` | `int` | — | — |
| `duration` | `float` | — | — |
| `visualDuration` | `float` | — | — |
| `timeTags` | `Engine.AnimationTimeTag[]` | — | — |
| `frameEncoding` | `string` | `"base64"` | Par défaut, les octets de chaque fichier image sont encodés directement en Base64. Pour les octets bruts renvoyés par `C_CompressAnimation`, utilisez `"binary"`. |
| `frames` | `any[]` | — | Chaque entrée est une chaîne contenant une image dans l’encodage choisi ou un objet `sf.Image`. |
| `sounds` | `Engine.AnimationSoundEntry[]` | — | — |

## RectBase

Aide de rendu de base pour les rectangles à bordure en neuf tranches, dessinés avec une apparence de fenêtre.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `render` | `dst: sf.RenderTexture`, `edge: sf.RenderTexture`, `edgeSprite: sf.Sprite`, `backSprite: sf.Sprite`, `cachedCorners: sf.Texture[]`, `cachedEdges: sf.Texture[]`, `renderStates: sf.RenderStates` | — | — |

## TileLayerGraphics

Interface de base, graphique et d’interrogation des cellules, pour les calques de tuiles de carte, dont hérite `Engine.TileLayer`.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `setTileColor` | `x: int`, `y: int`, `color: sf.Color` | — | — |
| `resetTileColor` | `x: int`, `y: int` | — | — |
| `floodFillTransparent` | `startX: int`, `startY: int`, `color: sf.Color` | `sf.Vector2i[]` | — |
| `get` | `position: sf.Vector2i` | `int` | Pure. |
| `getAutoTileAt` | `position: sf.Vector2i` | `Engine.AutoTile` | Pure. |
| `isPassable` | `position: sf.Vector2i` | `bool` | Pure. |
| `getMaterial` | `position: sf.Vector2i` | `string?` | Pure. |
| `updateAutoTileAnimation` | `deltaTime: float`, `frameInterval: float` | — | — |