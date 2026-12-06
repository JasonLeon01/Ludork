# Engine : Courbes vectorielles

Cette page documente les types de courbes d’animation à deux, trois et quatre composantes (`Vector2Curve`, `Vector3Curve`, `Vector4Curve`) ainsi que leurs clés et enregistrements de données sérialisables sous `Engine`. Les courbes vectorielles partagent les [constantes d’interpolation](<Courbes scalaires.md#curvekey>) et les [constantes de mode infini](<Courbes scalaires.md#curve>) définies pour les courbes scalaires. Les tableaux de méthodes d’instance omettent le receveur implicite `self`, exposé comme première broche cible dans les Blueprints ; les méthodes statiques ne prennent pas de receveur.

## Vector2CurveKey

Définit une clé à deux composantes sur une `Vector2Curve`.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `time` | `float` | `0` | — |
| `value` | `float[]` | — | — |
| `interpolation` | `string` | `"linear"` | — |
| `arriveTangent` | `float[]` | — | — |
| `leaveTangent` | `float[]` | — | — |

## Vector2CurveData

Enregistrement de données sérialisable représentant une courbe vectorielle à deux composantes.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `type` | `string` | `"vector2Curve"` | — |
| `name` | `string` | — | — |
| `defaultValue` | `float[]` | — | — |
| `preInfinity` | `string` | `"constant"` | — |
| `postInfinity` | `string` | `"constant"` | — |
| `keys` | `Engine.Vector2CurveKey[]` | — | — |

## Vector2Curve

Courbe d’animation vectorielle à deux composantes, évaluable.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `name` | `string` | — | — |
| `defaultValue` | `float[]` | — | — |
| `preInfinity` | `string` | `"constant"` | — |
| `postInfinity` | `string` | `"constant"` | — |
| `keys` | `Engine.Vector2CurveKey[]` | — | — |

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `fromData` | `data: Engine.Vector2CurveData` | `Engine.Vector2Curve` | Statique. Pure. |
| `toData` | — | `Engine.Vector2CurveData` | Pure. |
| `isEmpty` | — | `bool` | Pure. |
| `getDuration` | — | `float` | Pure. |
| `evaluate` | `time: float` | `float[]` | Pure. |

## Vector3CurveKey

Définit une clé à trois composantes sur une `Vector3Curve`.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `time` | `float` | `0` | — |
| `value` | `float[]` | — | — |
| `interpolation` | `string` | `"linear"` | — |
| `arriveTangent` | `float[]` | — | — |
| `leaveTangent` | `float[]` | — | — |

## Vector3CurveData

Enregistrement de données sérialisable représentant une courbe vectorielle à trois composantes.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `type` | `string` | `"vector3Curve"` | — |
| `name` | `string` | — | — |
| `defaultValue` | `float[]` | — | — |
| `preInfinity` | `string` | `"constant"` | — |
| `postInfinity` | `string` | `"constant"` | — |
| `keys` | `Engine.Vector3CurveKey[]` | — | — |

## Vector3Curve

Courbe d’animation vectorielle à trois composantes, évaluable.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `name` | `string` | — | — |
| `defaultValue` | `float[]` | — | — |
| `preInfinity` | `string` | `"constant"` | — |
| `postInfinity` | `string` | `"constant"` | — |
| `keys` | `Engine.Vector3CurveKey[]` | — | — |

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `fromData` | `data: Engine.Vector3CurveData` | `Engine.Vector3Curve` | Statique. Pure. |
| `toData` | — | `Engine.Vector3CurveData` | Pure. |
| `isEmpty` | — | `bool` | Pure. |
| `getDuration` | — | `float` | Pure. |
| `evaluate` | `time: float` | `float[]` | Pure. |

## Vector4CurveKey

Définit une clé à quatre composantes sur une `Vector4Curve`.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `time` | `float` | `0` | — |
| `value` | `float[]` | — | — |
| `interpolation` | `string` | `"linear"` | — |
| `arriveTangent` | `float[]` | — | — |
| `leaveTangent` | `float[]` | — | — |

## Vector4CurveData

Enregistrement de données sérialisable représentant une courbe vectorielle à quatre composantes.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `type` | `string` | `"vector4Curve"` | — |
| `name` | `string` | — | — |
| `defaultValue` | `float[]` | — | — |
| `preInfinity` | `string` | `"constant"` | — |
| `postInfinity` | `string` | `"constant"` | — |
| `keys` | `Engine.Vector4CurveKey[]` | — | — |

## Vector4Curve

Courbe d’animation vectorielle à quatre composantes, évaluable (couramment utilisée pour les dégradés de couleur RGBA).

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `name` | `string` | — | — |
| `defaultValue` | `float[]` | — | — |
| `preInfinity` | `string` | `"constant"` | — |
| `postInfinity` | `string` | `"constant"` | — |
| `keys` | `Engine.Vector4CurveKey[]` | — | — |

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `fromData` | `data: Engine.Vector4CurveData` | `Engine.Vector4Curve` | Statique. Pure. |
| `toData` | — | `Engine.Vector4CurveData` | Pure. |
| `isEmpty` | — | `bool` | Pure. |
| `getDuration` | — | `float` | Pure. |
| `evaluate` | `time: float` | `float[]` | Pure. |