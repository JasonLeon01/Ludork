# GlobalCore : Animation et lumière

Cette page documente la lecture d’animations image par image de `GlobalCore` avec repères sonores synchronisés (`Animation`, `AnimationPlayingSound`) et l’éclairage dynamique des cartes (`Light`). Les tables de méthodes d’instance omettent le receveur implicite `self`, exposé comme première broche cible Blueprint ; les méthodes statiques ne prennent pas de receveur.

## AnimationPlayingSound

Suit une instance de son en cours de lecture pour une `Animation` ainsi que l’image à laquelle elle doit s’arrêter.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `sound` | `sf.Sound` | — | — |
| `endFrame` | `int` | `-1` | — |

## Animation

**Hérite de :** `Engine.AnimSprite`

Étend `Engine.AnimSprite` avec la lecture de repères sonores synchronisés sur les images.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `soundEntries` | `Engine.AnimationSoundEntry[]` | — | — |
| `soundIndex` | `int` | `0` | — |
| `playingSounds` | `GlobalCore.AnimationPlayingSound[]` | — | — |

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `setData` | `animationData: Engine.AnimationData` | — | — |
| `update` | `deltaTime: float` | — | — |
| `playSoundsUpToFrame` | `frameIndex: int` | — | — |
| `stopSoundsAtFrame` | `frameIndex: int` | — | — |

## Light

Représente une lumière ponctuelle utilisée par le rendu des cartes ordinaires et des mondes Lua.

- **Budget partagé :** `GlobalCore.Light.MAX_SHADER_LIGHTS` est un `int` statique en lecture seule (`64`) qui donne la limite de lumières compilée, partagée entre le rendu des cartes ordinaires et le rendu des mondes Lua. Les lumières de carte et les lumières d’acteurs partagent ce budget.
- **Élimination déterministe :** toute lumière visible est candidate. Lorsque plus de `MAX_SHADER_LIGHTS` lumières sont visibles à la fois, le moteur de rendu conserve celles dont les centres sont les plus proches du centre de la vue, en départageant les égalités par position, afin que la sélection ne dépende jamais de l’ordre d’itération des acteurs.

Pour les définitions des constantes et les règles de recompilation, voir [Compilation et organisation des modules](<../../../../Développement C++ natif/Compilation et organisation des modules.md#constantes-partagées-de-format-et-de-rendu>).

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `MAX_SHADER_LIGHTS` | `int` | `64` | Statique, en lecture seule. |
| `position` | `sf.Vector2f` | `[0, 0]` | — |
| `colour` | `sf.Color` | `[255, 255, 255, 255]` | — |
| `radius` | `float` | `256` | — |
| `intensity` | `float` | `1` | — |

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `asDict` | — | `any` | — |
| `fromDict` | `data: any` | `GlobalCore.Light` | Statique. |