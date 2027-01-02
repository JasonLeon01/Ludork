# GlobalCore Gameplay API

`require("GlobalCore")` expose le système de capacités natif couvrant `AttributeSet`, `AbilitySystemComponent`, les capacités, les résultats, les événements, les effets et les Specs runtime. Les tables de méthodes d’instance ci-dessous omettent le receveur Lua implicite `self` ; les nœuds Blueprint l’exposent comme première entrée `self` typée, dont la valeur par défaut est le propriétaire du graphe lorsqu’elle n’est pas définie (connectez l’instance d’`AttributeSet`, d’`AbilitySystemComponent` ou de `GameplayAbility` voulue lorsqu’elle diffère du propriétaire).

## AttributeSet

Une sous-classe d’`AttributeSet` déclare des `ATTRIBUTE_NAMES` ordonnés et des entrées `{ type, default }` dans `SCHEMA`, `ID` identifiant le membre de données générales. Les champs absents utilisent les valeurs par défaut du schéma, tandis qu’une branche `nil` stockée explicite surcharge une valeur par défaut. Les données générales stockées se chargent via `Source.Configs.GeneralDataTypes.Create`.

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `init` | `values?: table` | — | Initialise chaque attribut déclaré et `ID`. |
| `initialize` | `values: table` | — | Copie et valide les valeurs runtime. |
| `initializeStored` | `values: table` | — | Matérialise les valeurs stockées guidées par le schéma avant de les copier. |
| `getAttributeNames` | — | `string[]` | Renvoie une copie des noms d’attributs ordonnés. |
| `getAttributeSchema` | `name: string` | `AttributeSchema?` | Renvoie le schéma `type` et la valeur `default` de l’attribut. |

Seuls les champs `int` et `float` maintiennent des valeurs de base et courantes et acceptent des modificateurs. Toutes les valeurs numériques doivent être finies : `int` exige un entier Lua, tandis que `float` accepte tout nombre fini. Les autres champs stockent des données typées directes.

## AbilitySystemComponent

`AbilitySystemComponent.new(owner, attributeSet)` crée un composant qui possède les attributs, les capacités accordées, les effets actifs et les étiquettes de gameplay comptées.

### Attributs

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getOwner` | — | `any` | Renvoie l’objet de gameplay propriétaire. |
| `getAttributeSet` | — | `GlobalCore.AttributeSet` | Renvoie l’ensemble d’attributs actif. |
| `getNumericAttribute` | `name: string` | `number` | Renvoie la valeur courante après application des modificateurs actifs. |
| `getNumericAttributeBase` | `name: string` | `number` | Renvoie la valeur de base non modifiée. |
| `setNumericAttributeBase` | `name: string`, `value: number` | — | Met à jour une valeur de base et recalcule chaque valeur courante numérique. |
| `setNumericAttributeBases` | `values: table<string, number>` | — | Met à jour plusieurs valeurs de base, puis recalcule tous les attributs numériques. |
| `getNumericAttributeBases` | — | `table<string, number>` | Renvoie une copie adaptée à la persistance. |
| `addAttributeChangeListener` | `name: string`, `callback: function`, `params?: any[]` | — | Appelle `callback(oldValue, newValue, change, ...)` après un changement pertinent de valeur courante ou de base. |
| `setNumericAttributeConstraint` | `name: string`, `callback?: function` | — | Installe ou retire (`nil`) une contrainte finale sur la valeur courante et recalcule immédiatement. |
| `getRevision` | — | `integer` | Renvoie la révision du composant, incrémentée lors des mutations d’attributs, de capacités ou d’effets. Les écouteurs d’attributs observent la révision après application. |

Les setters de valeur de base valident l’état candidat complet des valeurs de base et courantes avant de l’appliquer. Les attributs inconnus, les valeurs non finies ou les incompatibilités avec le schéma échouent sans mutation partielle. L’affectation directe d’un champ numérique est traitée comme une écriture de valeur de base.

Les arguments `oldValue` et `newValue` des écouteurs sont toujours des valeurs courantes, suivies d’un contexte `AttributeChange` et des `params` liés éventuels :

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `source` | `"Base" \| "Effect" \| "Constraint"` | — | Opération qui a déclenché la résolution : `GameplayAttributeChangeSource.BASE` (`"Base"`), `EFFECT` (`"Effect"`) ou `CONSTRAINT` (`"Constraint"`). |
| `force` | `boolean` | — | `true` lorsqu’une écriture de valeur de base notifie même si la valeur courante visible n’a pas changé. |
| `oldBase` | `number \| Class.MissingValue \| nil` | — | Valeur de base précédente pour une source `"Base"` ; sinon `nil`. |
| `newBase` | `number \| nil` | — | Nouvelle valeur de base pour une source `"Base"` ; sinon `nil`. |

Les constantes de source sont des champs statiques en lecture seule sur `GlobalCore.GameplayAttributeChangeSource` ; `change.source` est toujours une chaîne.

- **Notifications :** les écritures par lots ne notifient que l’état final. Les écritures de valeur de base notifient même lorsque la valeur courante est inchangée, tandis que les notifications d’effet et de contrainte ne se déclenchent que lorsque la valeur courante change.
- **Contraintes :** une contrainte reçoit `(value, abilitySystem, resolvedValues)` après l’agrégation des modificateurs, doit renvoyer exactement un nombre fini valide selon le schéma et ne doit jamais écrire la valeur de base. Passer `nil` la retire. La résolution s’exécute dans l’ordre des `ATTRIBUTE_NAMES`, HP en dernier ; `resolvedValues` contient les champs déjà résolus dans la passe en cours.

### Capacités et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `giveAbility` | `ability: GlobalCore.GameplayAbility`, `sourceKey?: any` | `GlobalCore.GameplayAbilitySpec` | Accorde une capacité et enregistre sa source. |
| `removeAbilitiesBySource` | `sourceKey: any` | — | Retire toutes les capacités accordées par cette source exacte. |
| `tryActivateAbility` | `abilityID: string`, `eventData?: GlobalCore.GameplayEventData` | `GlobalCore.GameplayAbilityResult` | Active la capacité éligible de plus haute priorité avec cet ID. |
| `getGameplayEventAbilities` | `eventTag: string` | `GlobalCore.GameplayAbilitySpec[]` | Renvoie les Specs accordées abonnées dans l’ordre d’exécution des événements, sans appeler les gardes ni les capacités. |
| `handleGameplayEvent` | `eventData: GlobalCore.GameplayEventData` | `GlobalCore.GameplayAbilityResult[]` | Exécute toutes les capacités dont l’étiquette de déclenchement correspond à l’événement. |

Les capacités s’exécutent par ordre de `priority` décroissant, puis par ordre d’attribution, avec une correspondance hiérarchique des étiquettes. L’activation directe renvoie `AbilityNotFound` pour un ID absent ou `AbilityNotActivated` lorsque toutes les capacités correspondantes échouent à leur garde.

`getGameplayEventAbilities` utilise la même correspondance d’étiquettes et le même ordre que `handleGameplayEvent`, et couvre les capacités accordées directement ou par des effets. Elle exige une étiquette d’événement non vide et renvoie un tableau vide lorsqu’aucune ne correspond. Modifier le tableau renvoyé n’accorde ni ne retire de capacités, et l’appeler n’invoque ni `canActivate` ni `activate` et ne change pas la révision du composant.

### Effets et étiquettes

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `applyGameplayEffectSpec` | `spec: GlobalCore.GameplayEffectSpec` | `integer?` | Applique un effet `Instant` (renvoie `nil`) ou renvoie un handle d’effet `Infinite`. |
| `validateGameplayEffectSpec` | `spec: GlobalCore.GameplayEffectSpec` | `bool` | Valide et prévisualise la Spec sans changer l’état du système de capacités. |
| `removeActiveGameplayEffect` | `handle: integer`, `stacks?: integer` | `bool` | Retire le nombre de cumuls demandé ou l’effet actif entier. |
| `getActiveEffectStacks` | `effectID: string` | `integer` | Somme les cumuls des effets actifs portant cet ID. |
| `getActiveGameplayEffects` | — | `GlobalCore.ActiveGameplayEffect[]` | Renvoie les effets actifs dans l’ordre d’application. |
| `hasMatchingGameplayTag` | `tag: string` | `bool` | Teste la présence d’une étiquette possédée exacte ou enfant. |

L’application des effets et la résolution des modificateurs suivent ces règles :

- **Instant et Infinite :** les modificateurs `Instant` mettent à jour la valeur de base dans l’ordre, appliquent immédiatement le `minimum` de chaque modificateur et ne renvoient aucun handle. Les modificateurs `Infinite` recalculent la valeur courante jusqu’à leur retrait, et retirer un effet `Infinite` retire aussi ses étiquettes et capacités accordées.
- **Agrégation et cumul :** les magnitudes `Add` s’additionnent et les magnitudes `Multiply` se multiplient ; la dernière `Override` l’emporte, et le `minimum` correspondant le plus élevé borne la valeur courante. Les cumuls `Aggregate` font croître `Add` linéairement et `Multiply` exponentiellement. `None` déduplique par paire d’ID non vide et de source.
- **Contraintes de validation :** les magnitudes, les minima, les valeurs de base et courantes doivent être finis et valides selon le schéma. Les effets `Instant` ne peuvent pas accorder d’étiquettes ni de capacités. `None` exige un seul cumul, et les effets `Infinite` `Aggregate` exigent un ID non vide.

> **Important :** l’application, le cumul et le retrait des effets prévisualisent l’état résultant complet avant de l’appliquer, et `validateGameplayEffectSpec` exécute cette prévisualisation sans muter l’état. Les fonctions de magnitude et les contraintes s’exécutent pendant la prévisualisation et doivent éviter les effets de bord externes. Les erreurs d’écouteurs levées après l’application ne provoquent pas de retour en arrière.

## GameplayAbility

`GameplayAbility` définit la politique d’activation, les étiquettes et les hooks d’exécution d’une capacité.

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `id` | `string` | `""` | Les capacités accordées exigent un ID non vide. |
| `priority` | `integer` | `0` | Les priorités les plus élevées s’exécutent en premier. |
| `abilityTags` | `string[]` | `{}` | — |
| `requiredTags` | `string[]` | `{}` | — |
| `blockedTags` | `string[]` | `{}` | — |
| `triggerTags` | `string[]` | `{}` | — |

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `canActivate` | `abilitySystem: GlobalCore.AbilitySystemComponent`, `eventData: GlobalCore.GameplayEventData` | `GlobalCore.GameplayAbilityResult` | Vérifie les étiquettes possédées requises et bloquantes. |
| `calculate` | `abilitySystem: GlobalCore.AbilitySystemComponent`, `eventData: GlobalCore.GameplayEventData` | `GlobalCore.GameplayAbilityResult` | Calcule un résultat sans l’appliquer par défaut. |
| `activate` | `abilitySystem: GlobalCore.AbilitySystemComponent`, `eventData: GlobalCore.GameplayEventData` | `GlobalCore.GameplayAbilityResult` | Délègue à `calculate` ; redéfinissez dans les sous-classes pour appliquer le travail. |

Toutes les redéfinitions de méthodes doivent renvoyer un `GameplayAbilityResult`.

## GameplayAbilityResult

`GameplayAbilityResult` porte un `ok` booléen, un `code` chaîne ou entier (`""` par défaut) et des `data` arbitraires.

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `Success` | `code?: string \| integer`, `data?: any` | `GlobalCore.GameplayAbilityResult` | Statique. Crée un résultat de succès ; `code` vaut `"Success"` par défaut. |
| `Failure` | `code: string \| integer`, `data?: any` | `GlobalCore.GameplayAbilityResult` | Statique. Crée un résultat d’échec ; exige un `code` chaîne non vide ou entier non nul. |

Les codes de résultat intégrés sont des champs statiques en lecture seule sur `GlobalCore.GameplayAbilityResult`. Les capacités personnalisées peuvent renvoyer leurs propres codes chaîne ou entier.

| Constante | Valeur chaîne | Signification |
|---|---|---|
| `CODE_SUCCESS` | `"Success"` | Résultat de succès par défaut. |
| `CODE_ABILITY_NOT_FOUND` | `"AbilityNotFound"` | Aucune capacité accordée n’a l’ID demandé. |
| `CODE_ABILITY_NOT_ACTIVATED` | `"AbilityNotActivated"` | Aucune capacité correspondante n’a passé sa garde d’activation. |
| `CODE_MISSING_REQUIRED_TAG` | `"MissingRequiredTag"` | Une étiquette requise est absente. |
| `CODE_BLOCKED_BY_TAG` | `"BlockedByTag"` | Une étiquette bloquante est présente. |

## GameplayEventData

`GameplayEventData.new(instigator?, target?, eventTag?, payload?)` porte le contexte d’une activation ou d’une distribution d’événement.

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `instigator` | `any` | `nil` | — |
| `target` | `any` | `nil` | — |
| `eventTag` | `string` | `""` | Doit être non vide pour `handleGameplayEvent` ; facultative pour l’activation directe. |
| `payload` | `table<string, any>` | `{}` | Les gestionnaires peuvent muter `payload`. |

## GameplayEffect et GameplayEffectSpec

`GameplayEffect` définit les modificateurs d’attributs et les attributions, et `GameplayEffectSpec` lie un effet à des données d’événement, des cumuls et une identité de source.

**Champs de `GameplayEffect` :**

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `id` | `string` | `""` | Doit être non vide pour les effets `Infinite` `Aggregate`. |
| `durationPolicy` | `string` | `GameplayEffect.DURATION_INSTANT` | `GameplayEffect.DURATION_INSTANT` (`"Instant"`) ou `DURATION_INFINITE` (`"Infinite"`). |
| `stackingPolicy` | `string` | `GameplayEffect.STACKING_NONE` | `GameplayEffect.STACKING_NONE` (`"None"`) ou `STACKING_AGGREGATE` (`"Aggregate"`). |
| `modifiers` | `GlobalCore.GameplayModifier[]` | `{}` | — |
| `grantedTags` | `string[]` | `{}` | Effets `Infinite` uniquement. |
| `grantedAbilities` | `GlobalCore.GameplayAbility[]` | `{}` | Effets `Infinite` uniquement. |
| `data` | `table<string, any>` | `{}` | Opaque pour le système de capacités. |

**Champs de `GameplayModifier` :**

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `attribute` | `string` | — | Nom de l’attribut numérique cible. |
| `operation` | `string` | — | `GameplayModifier.OPERATION_ADD` (`"Add"`), `OPERATION_MULTIPLY` (`"Multiply"`) ou `OPERATION_OVERRIDE` (`"Override"`). |
| `magnitude` | `number \| function` | — | Requise à la validation : un nombre fini, ou `fun(spec, stacks)` renvoyant exactement un nombre fini. |
| `minimum` | `number?` | `nil` | Borne inférieure finie facultative. |

Les constantes de politique et d’opération sont des propriétés statiques en lecture seule sur leurs classes `GlobalCore` propriétaires et contiennent les valeurs chaîne indiquées ci-dessus.

`GameplayEffectSpec.new(effect, eventData?, stacks?, sourceKey?)` exige un nombre de cumuls `stacks` entier positif. L’ID d’effet combiné à un `sourceKey` égal au sens de Lua identifie un effet `Infinite` pour la déduplication ou le cumul ; la correspondance des définitions est un invariant de l’appelant, et `Aggregate` conserve la première Spec active.

## Specs runtime

- `GameplayAbilitySpec` stocke `ability`, `sourceKey` et `grantOrder`.
- `ActiveGameplayEffect` stocke `handle`, `spec`, `stacks`, `applicationOrder` et `grantedAbilitySpecs` ; le retrait du dernier cumul ou la destruction du composant de système de capacités propriétaire vide `grantedAbilitySpecs`.

## Portée

- **Pris en charge :** les effets `Instant` et `Infinite`, les modificateurs `Add`, `Multiply` et `Override`, le cumul `Aggregate`, les étiquettes hiérarchiques et les capacités synchrones.
- **Non pris en charge :** les minuteries, les effets périodiques, la prédiction, la réplication, les tâches asynchrones et la persistance intégrée.