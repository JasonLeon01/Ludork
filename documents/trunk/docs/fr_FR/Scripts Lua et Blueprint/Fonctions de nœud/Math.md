# GlobalFunctions.Math

`GlobalFunctions.Math` fournit des nœuds de Blueprint purs pour les scalaires, les vecteurs, les rectangles, les angles, l’aléatoire et les opérateurs, ainsi que des nœuds d’exécution d’affectation composée. Pour le comportement des mathématiques scalaires, voir [Extensions mathématiques](<../../Premiers pas/Ludork Lua avancé.md#extensions-mathématiques>).

**Source des métadonnées :** `Scripts/GlobalFunctions/Math_meta.lua`

## Math

### Fonctions et événements

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `BuildVector2f` | `x: float = 0`, `y: float = 0` | `value: sf.Vector2f` | Pure. Construit un `sf.Vector2f`. |
| `BuildVector2i` | `x: int = 0`, `y: int = 0` | `value: sf.Vector2i` | Pure. Construit un `sf.Vector2i`. |
| `BuildVector2u` | `x: int = 0`, `y: int = 0` | `value: sf.Vector2u` | Pure. Construit un `sf.Vector2u`. |
| `BuildVector3f` | `x: float = 0`, `y: float = 0`, `z: float = 0` | `value: sf.Vector3f` | Pure. Construit un `sf.Vector3f`. |
| `BuildVector3i` | `x: int = 0`, `y: int = 0`, `z: int = 0` | `value: sf.Vector3i` | Pure. Construit un `sf.Vector3i`. |
| `IsNearZero` | `num: float`, `epsilon: float = 0.1` | `value: bool` | Pure. Vérifie si `num` est à moins de `epsilon` de `0`. |
| `IsVector2NearZero` | `v: sf.Vector2f`, `epsilon: float = 0.1` | `value: bool` | Pure. Vérifie si un vecteur 2D est proche de zéro à `epsilon` près. |
| `IsVector3NearZero` | `v: sf.Vector3f`, `epsilon: float = 0.1` | `value: bool` | Pure. Vérifie si un vecteur 3D est proche de zéro à `epsilon` près. |
| `Vector2fRound` | `v: sf.Vector2f` | `value: sf.Vector2f` | Pure. Arrondit chaque composante de `v`. |
| `Vector2fFloor` | `v: sf.Vector2f` | `value: sf.Vector2f` | Pure. Prend la partie entière inférieure de chaque composante de `v`. |
| `Vector2fCeil` | `v: sf.Vector2f` | `value: sf.Vector2f` | Pure. Prend la partie entière supérieure de chaque composante de `v`. |
| `ToVector2f` | `v: sf.Vector2i` | `value: sf.Vector2f` | Pure. Convertit `sf.Vector2i` en `sf.Vector2f`. |
| `ToVector2i` | `v: sf.Vector2f` | `value: sf.Vector2i` | Pure. Convertit `sf.Vector2f` en `sf.Vector2i`. |
| `ToVector2u` | `v: sf.Vector2f` | `value: sf.Vector2u` | Pure. Convertit `sf.Vector2f` en `sf.Vector2u`. |
| `ToVector3f` | `v: sf.Vector3i` | `value: sf.Vector3f` | Pure. Convertit `sf.Vector3i` en `sf.Vector3f`. |
| `ToVector3i` | `v: sf.Vector3f` | `value: sf.Vector3i` | Pure. Convertit `sf.Vector3f` en `sf.Vector3i`. |
| `ToIntRect` | `x: int = 0`, `y: int = 0`, `width: int = 32`, `height: int = 32` | `value: sf.IntRect` | Pure. Construit un `sf.IntRect`. |
| `ToFloatRect` | `x: float = 0`, `y: float = 0`, `width: float = 32`, `height: float = 32` | `value: sf.FloatRect` | Pure. Construit un `sf.FloatRect`. |
| `Clamp` | `value: float = 0`, `min_val: float = 0`, `max_val: float = 1` | `value: float` | Pure. Borne `value` à `[min_val, max_val]`. |
| `Lerp` | `a: float = 0`, `b: float = 1`, `t: float = 0.5` | `value: float` | Pure. Interpole linéairement entre `a` et `b` selon `t`. |
| `Sign` | `value: float = 0` | `value: int` | Pure. Renvoie le signe de `value`. |
| `InverseLerp` | `a: float = 0`, `b: float = 1`, `value: float = 0` | `value: float` | Pure. Renvoie le paramètre d’interpolation de `value` entre `a` et `b`. |
| `Remap` | `value: float = 0`, `inMin: float = 0`, `inMax: float = 1`, `outMin: float = 0`, `outMax: float = 1` | `value: float` | Pure. Convertit proportionnellement `value` de `[inMin, inMax]` vers `[outMin, outMax]`. |
| `Smoothstep` | `edge0: float = 0`, `edge1: float = 1`, `value: float = 0` | `value: float` | Pure. Effectue une interpolation de Hermite lissée entre `edge0` et `edge1`. |
| `MoveTowards` | `current: float = 0`, `target: float = 1`, `maxDelta: float = 0` | `value: float` | Pure. Déplace `current` vers `target` d’au plus `maxDelta`. |
| `Abs` | `value: float = 0` | `value: float` | Pure. Renvoie la valeur absolue. |
| `ToInt` | `value: float = 0` | `value: int` | Pure. Convertit un flottant en entier. |
| `ToFloat` | `value: float = 0` | `value: float` | Pure. Convertit une valeur en flottant. |
| `Max` | `values: any[] = {}` | `value: any` | Pure. Renvoie l’élément maximal de `values`. |
| `Min` | `values: any[] = {}` | `value: any` | Pure. Renvoie l’élément minimal de `values`. |
| `Sqrt` | `value: float = 0` | `value: float` | Pure. Renvoie la racine carrée de `value`. |
| `Pow` | `base: float = 1`, `exp: float = 2` | `value: float` | Pure. Élève `base` à la puissance `exp`. |
| `Vector2Distance` | `v1: sf.Vector2f`, `v2: sf.Vector2f` | `value: float` | Pure. Renvoie la distance euclidienne entre deux vecteurs 2D. |
| `Vector3Distance` | `v1: sf.Vector3f`, `v2: sf.Vector3f` | `value: float` | Pure. Renvoie la distance euclidienne entre deux vecteurs 3D. |
| `Vector2Dot` | `v1: sf.Vector2f`, `v2: sf.Vector2f` | `value: float` | Pure. Renvoie le produit scalaire de deux vecteurs 2D. |
| `Vector3Dot` | `v1: sf.Vector3f`, `v2: sf.Vector3f` | `value: float` | Pure. Renvoie le produit scalaire de deux vecteurs 3D. |
| `Vector2Cross` | `v1: sf.Vector2f`, `v2: sf.Vector2f` | `value: float` | Pure. Renvoie le produit vectoriel scalaire 2D. |
| `Vector3Cross` | `v1: sf.Vector3f`, `v2: sf.Vector3f` | `value: sf.Vector3f` | Pure. Renvoie le produit vectoriel 3D. |
| `Vector2Length` | `v: sf.Vector2f` | `value: float` | Pure. Renvoie la longueur d’un vecteur 2D. |
| `Vector3Length` | `v: sf.Vector3f` | `value: float` | Pure. Renvoie la longueur d’un vecteur 3D. |
| `Vector2LengthSquared` | `v: sf.Vector2f` | `value: float` | Pure. Renvoie le carré de la longueur d’un vecteur 2D. |
| `Vector3LengthSquared` | `v: sf.Vector3f` | `value: float` | Pure. Renvoie le carré de la longueur d’un vecteur 3D. |
| `Vector2Normalized` | `v: sf.Vector2f` | `value: sf.Vector2f` | Pure. Normalise un vecteur 2D. |
| `Vector3Normalized` | `v: sf.Vector3f` | `value: sf.Vector3f` | Pure. Normalise un vecteur 3D. |
| `GetAngle` | `v: sf.Vector2f` | `value: sf.Angle` | Pure. Renvoie l’angle polaire de `v`. |
| `GetAngleTo` | `v1: sf.Vector2f`, `v2: sf.Vector2f` | `value: sf.Angle` | Pure. Renvoie l’angle orienté de `v1` à `v2`. |
| `AsDegrees` | `angle: sf.Angle` | `value: float` | Pure. Convertit un `sf.Angle` en degrés. |
| `AsRadians` | `angle: sf.Angle` | `value: float` | Pure. Convertit un `sf.Angle` en radians. |
| `Vector2ComponentWiseDiv` | `v: sf.Vector2f`, `div: sf.Vector2f` | `value: sf.Vector2f` | Pure. Divise `v` par `div` composante par composante. |
| `Vector2ComponentWiseMul` | `v: sf.Vector2f`, `mul: sf.Vector2f` | `value: sf.Vector2f` | Pure. Multiplie `v` par `mul` composante par composante. |
| `Vector2Perpendicular` | `v: sf.Vector2f` | `value: sf.Vector2f` | Pure. Renvoie un vecteur perpendiculaire à `v`. |
| `Vector2ProjectedOnto` | `v: sf.Vector2f`, `axis: sf.Vector2f` | `value: sf.Vector2f` | Pure. Projette `v` sur `axis`. |
| `Vector2RotatedBy` | `v: sf.Vector2f`, `phi: sf.Angle` | `value: sf.Vector2f` | Pure. Fait pivoter `v` de `phi`. |
| `DegreesToAngle` | `degrees_: float = 0` | `value: sf.Angle` | Pure. Crée un `sf.Angle` à partir de degrés. |
| `RadiansToAngle` | `radians_: float = 0` | `value: float` | Pure. Crée un angle à partir de radians (les métadonnées déclarent le type de retour `float`). |
| `RandomInt` | `min_val: int = 0`, `max_val: int = 100` | `value: int` | Pure. Renvoie un entier aléatoire dans `[min_val, max_val]`. |
| `RandomFloat` | `min_val: float = 0`, `max_val: float = 1` | `value: float` | Pure. Renvoie un flottant aléatoire dans `[min_val, max_val]`. |
| `GCD` | `a: int = 1`, `b: int = 1` | `value: int` | Pure. Renvoie le plus grand commun diviseur de `a` et `b`. |
| `LCM` | `a: int = 1`, `b: int = 1` | `value: int` | Pure. Renvoie le plus petit commun multiple de `a` et `b`. |
| `ADD` | `a: any = 0`, `b: any = 0` | `value: any` | Pure. Nom affiché : `+`. |
| `SUB` | `a: any = 0`, `b: any = 0` | `value: any` | Pure. Nom affiché : `-`. |
| `MUL` | `a: any = 1`, `b: any = 1` | `value: any` | Pure. Nom affiché : `*`. |
| `DIV` | `a: any = 1`, `b: any = 1` | `value: any` | Pure. Nom affiché : `/`. |
| `MOD` | `a: any = 0`, `b: any = 1` | `value: any` | Pure. Nom affiché : `%`. |
| `POW` | `a: any = 1`, `b: any = 1` | `value: any` | Pure. Nom affiché : `**`. |
| `EQUALS` | `a: any = 0`, `b: any = 0` | `value: bool` | Pure. Nom affiché : `==`. |
| `NOT_EQUALS` | `a: any = 0`, `b: any = 0` | `value: bool` | Pure. Nom affiché : `!=`. |
| `LESS` | `a: any = 0`, `b: any = 0` | `value: bool` | Pure. Nom affiché : `<`. |
| `LESS_EQUALS` | `a: any = 0`, `b: any = 0` | `value: bool` | Pure. Nom affiché : `<=`. |
| `GREATER` | `a: any = 0`, `b: any = 0` | `value: bool` | Pure. Nom affiché : `>`. |
| `GREATER_EQUALS` | `a: any = 0`, `b: any = 0` | `value: bool` | Pure. Nom affiché : `>=`. |
| `AND` | `a: bool = false`, `b: bool = false` | `value: bool` | Pure. ET logique. |
| `OR` | `a: bool = false`, `b: bool = false` | `value: bool` | Pure. OU logique. |
| `NOT` | `a: bool = false` | `value: bool` | Pure. NON logique. |
| `XOR` | `a: bool = false`, `b: bool = false` | `value: bool` | Pure. OU exclusif logique. |
| `NAND` | `a: bool = false`, `b: bool = false` | `value: bool` | Pure. NON-ET logique. |
| `NOR` | `a: bool = false`, `b: bool = false` | `value: bool` | Pure. NON-OU logique. |
| `XNOR` | `a: bool = false`, `b: bool = false` | `value: bool` | Pure. NON-OU exclusif logique. |
| `IADD` | `a: any`, `b: any = 1` | — | Nom affiché : `+=`. Addition en place sur une référence. |
| `ISUB` | `a: any`, `b: any = 1` | — | Nom affiché : `-=`. Soustraction en place sur une référence. |
| `IMUL` | `a: any`, `b: any = 2` | — | Nom affiché : `*=`. Multiplication en place sur une référence. |
| `IDIV` | `a: any`, `b: any = 2` | — | Nom affiché : `/=`. Division en place sur une référence. |
| `IMOD` | `a: any`, `b: any = 2` | — | Nom affiché : `%=`. Modulo en place sur une référence. |
| `IPOW` | `a: any`, `b: any = 2` | — | Nom affiché : `**=`. Élévation à la puissance en place sur une référence. |
