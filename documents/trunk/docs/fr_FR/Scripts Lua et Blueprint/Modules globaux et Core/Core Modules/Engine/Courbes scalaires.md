# Engine : Courbes scalaires

Cette page documente le lecteur de sprites d’animation compressée (`AnimSprite`) et les types de courbes d’animation scalaires (`CurveKey`, `CurveData`, `Curve`) sous `Engine`. Les tableaux de méthodes d’instance omettent le receveur implicite `self`, exposé comme première broche cible dans les Blueprints ; les méthodes statiques ne prennent pas de receveur.

## AnimSprite

Lit les séquences d’images compressées `Engine.AnimationData` et expose des requêtes de durée, de marqueurs temporels et de fin de lecture.

La construction et `setData` appliquent la première image d’une séquence lisible avant de rendre la main. Un nouveau sprite sans image initiale affiche une texture transparente 1×1. Passer une séquence vide à `setData` conserve l’image actuelle. `applyFrame(frameIndex)` utilise un indice à partir de zéro, ignore les indices hors limites et met à jour la texture du sprite avant de rendre la main. Les images fournies sous forme d’objets `sf.Image` contournent le cache d’images compressées, et chaque application lit les pixels actuels de cette image.

Les images compressées aux données et à l’encodage identiques partagent les images décodées entre sprites. Un cache à l’échelle de la session conserve jusqu’à 16 Mio de données de pixels RGBA décodées récemment utilisées, en évinçant les images les moins récemment utilisées selon les besoins et en se vidant à la fin de la session du runtime. Les images retenues pour une lecture active (y compris les images de plus de 16 Mio) restent vivantes et partageables même en dehors de ce cache.

Après avoir appliqué une image, `AnimSprite` met en file d’attente le décodage de la prochaine image encodée distincte (par exemple, dans la séquence A, A, B, la première image A déclenche le préchargement de B). Sur les plateformes natives, un thread de travail assure le décodage ; WebGL exécute ces tâches de manière coopérative sur le thread principal du navigateur, de sorte que le décodage d’une grande image peut dépasser le budget d’image. Si une image reste en attente au moment voulu, la lecture termine son décodage à la demande. Les erreurs de décodage Base64 ou d’image sont signalées lors de l’application de l’image concernée.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `setData` | `animationData: Engine.AnimationData` | — | — |
| `getDuration` | — | `float` | Pure. |
| `getVisualDuration` | — | `float` | Pure. |
| `getAllTimeTags` | — | `Engine.AnimationTimeTag[]` | Pure. |
| `isFinished` | — | `bool` | Pure. |
| `getFrameIndex` | — | `int` | Pure. |
| `update` | `deltaTime: float` | — | — |
| `applyFrame` | `frameIndex: int` | — | — |

## CurveKey

Définit une clé sur une courbe scalaire. `Engine.CurveInterpolation` expose les chaînes en lecture seule `CONSTANT = "constant"`, `LINEAR = "linear"` et `CUBIC = "cubic"` pour `interpolation`, partagées par les courbes scalaires et vectorielles.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `time` | `float` | `0` | — |
| `value` | `float` | `0` | — |
| `interpolation` | `string` | `"linear"` | — |
| `arriveTangent` | `float` | `0` | — |
| `leaveTangent` | `float` | `0` | — |

## CurveData

Enregistrement de données sérialisable représentant une courbe scalaire.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `type` | `string` | `"curve"` | — |
| `name` | `string` | — | — |
| `defaultValue` | `float` | `0` | — |
| `preInfinity` | `string` | `"constant"` | — |
| `postInfinity` | `string` | `"constant"` | — |
| `keys` | `Engine.CurveKey[]` | — | — |

## Curve

Courbe d’animation scalaire évaluable. `Engine.CurveInfinityMode` expose des chaînes en lecture seule utilisées par `preInfinity` et `postInfinity` sur les courbes scalaires et vectorielles et leurs enregistrements de données : `CONSTANT` (`"constant"`) maintient la valeur de l’extrémité en dehors de la plage des clés, tandis que `LINEAR` (`"linear"`) prolonge la pente entre les deux premières ou les deux dernières clés. Les modes infinis n’incluent pas d’extrapolation cubique.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `name` | `string` | — | — |
| `defaultValue` | `float` | `0` | — |
| `preInfinity` | `string` | `"constant"` | — |
| `postInfinity` | `string` | `"constant"` | — |
| `keys` | `Engine.CurveKey[]` | — | — |

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `fromData` | `data: Engine.CurveData` | `Engine.Curve` | Statique. Pure. |
| `toData` | — | `Engine.CurveData` | Pure. |
| `isEmpty` | — | `bool` | Pure. |
| `getDuration` | — | `float` | Pure. |
| `evaluate` | `time: float` | `float` | Pure. |