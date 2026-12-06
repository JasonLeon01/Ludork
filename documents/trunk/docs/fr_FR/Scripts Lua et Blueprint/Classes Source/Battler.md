# Source.Battler

`Battler` est la classe de base de gameplay Lua de `Enemy` et `Player`. Chaque sous-classe concrète construit un ensemble d’attributs généré à partir des données générales et possède un composant de système de capacités pour les attributs, les capacités, les effets et les étiquettes.

**Source des métadonnées :** `Scripts/Source/Battler_meta.lua`

## État runtime

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `attributes` | `GlobalCore.AttributeSet` | — | Ensemble d’attributs généré actif ; les sous-classes concrètes le restreignent à Enemy ou Player. |
| `_abilitySystemComponent` | `GlobalCore.AbilitySystemComponent` | — | Propriétaire privé des attributs, des capacités, des effets et des étiquettes. |

## API runtime

Les méthodes d’instance omettent le receveur implicite `self` (`Source.Battler`).

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `init` | `attributes: GlobalCore.AttributeSet` | — | Exige un ensemble d’attributs et crée son composant de système de capacités. |
| `getAbilitySystemComponent` | — | `GlobalCore.AbilitySystemComponent` | Retourne le composant de système de capacités actif. |
| `getAttr` | `name: string`, `base?: bool = false` | `number` | Retourne la valeur courante numérique, ou la valeur de base quand `base` vaut `true`. |
| `setAttr` | `name: string`, `value: number` | — | Définit la valeur de base numérique via le système de capacités et recalcule la valeur courante. |
| `addAttr` | `name: string`, `delta: number` | — | Ajoute `delta` à la valeur de base numérique ; les valeurs négatives soustraient. |
| `playAttackAnimationAt` | `scene`, `targetPosition` | `GlobalCore.Animation?` | Joue `attributes.ANIMATION_KEY` à la cible et retourne l’animation, ou `nil` quand la clé est vide. Les appelants peuvent lire sa durée visuelle et ses étiquettes temporelles. |

Utilisez `getAttr`, `setAttr` et `addAttr` pour les attributs numériques individuels. `addAttr` lit la valeur de base, de sorte que les modificateurs actifs restent séparés. Ces méthodes appliquent la validation native : les attributs inconnus, les valeurs non finies et les incompatibilités avec le schéma `int` ou `float` généré échouent. Lisez les autres champs directement depuis `attributes`, et utilisez le système de capacités pour les écritures par lots, la persistance, les effets et les écouteurs.