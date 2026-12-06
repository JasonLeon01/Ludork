# GlobalFunctions.Gameplay

`GlobalFunctions.Gameplay` fournit des nœuds Blueprint pour lire le contexte d’événement de gameplay des données générales et modifier les attributs, les états, les effets et les événements de gameplay d’un Battler.

**Source des métadonnées :** `Scripts/GlobalFunctions/Gameplay_meta.lua`

## Gameplay

### Fonctions

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `GetContext` | — | `context: GlobalCore.GameplayEventData` | Pure. Renvoie le contexte d’événement de gameplay actuel. |
| `GetSource` | — | `source: any` | Pure. Renvoie l’`instigator` (source) du contexte d’événement. |
| `GetTarget` | — | `target: any` | Pure. Renvoie la cible (`target`) du contexte d’événement. |
| `GetEventTag` | — | `eventTag: string` | Pure. Renvoie l’étiquette d’événement de gameplay active. |
| `GetPayload` | — | `payload: any` | Pure. Renvoie la table `payload` du contexte d’événement. |
| `HasTag` | `target: Source.Battler`, `tag: string` | `value: bool` | Pure. Vérifie si `target` possède l’étiquette de gameplay indiquée. |
| `GetNumericAttribute` | `target: Source.Battler`, `attribute: string` | `value: any` | Pure. Broche numérique dynamique. Lit un attribut numérique de `target`. |
| `SetNumericAttributeBase` | `target: Source.Battler`, `attribute: string`, `value: any` | — | Broche numérique dynamique. Écrit la valeur Base de l’attribut sur `target`. |
| `ApplyAttributeDelta` | `target: Source.Battler`, `attribute: string`, `magnitude: any` | — | Broche numérique dynamique. Applique à `target` un modificateur `Instant` avec l’opération `Add`. |
| `ApplyState` | `target: Source.Battler`, `stateID: string`, `stacks: int = 1` | `handle: int` | Sélecteur d’énumération de chaînes `Enums.GeneralData.State`. Applique ou cumule un état sur `target`. |
| `RemoveState` | `target: Source.Battler`, `stateID: string` | — | Branches d’exécution : `Success`, `Failed`. Sélecteur d’énumération de chaînes `Enums.GeneralData.State`. |
| `ReduceState` | `target: Source.Battler`, `stateID: string`, `stacks: int = 1` | — | Branches d’exécution : `Success`, `Failed`. Sélecteur d’énumération de chaînes `Enums.GeneralData.State`. |
| `RemovePlayerState` | `stateID: string` | — | Sélecteur d’énumération de chaînes `Enums.GeneralData.State`. Retire l’état de la cible du contexte. |
| `ReducePlayerState` | `stateID: string`, `stacks: int = 1` | — | Sélecteur d’énumération de chaînes `Enums.GeneralData.State`. Réduit les cumuls de l’état sur la cible du contexte. |
| `SendEvent` | `target: Source.Battler`, `eventTag: string`, `payload: any = {}` | `results: any` | Envoie un événement de gameplay synchrone à `target`. |
| `ApplyEffect` | `target: Source.Battler`, `effect: any`, `stacks: int = 1`, `sourceKey: any` | `handle: int` | Applique un `GlobalCore.GameplayEffect` à `target`. |

Les accesseurs de contexte et les nœuds de modification liés au contexte exigent un graphe de données générales détenu par un `GameplayEventData`. Les utiliser dans un graphe d’acteur ordinaire est une erreur. `RemovePlayerState` et `ReducePlayerState` agissent sur la cible de ce contexte et utilisent une sortie d’exécution unique lorsqu’aucun état n’existe.

Les broches d’attribut dynamiques sont typées `any`, mais le système de capacités exige un nombre fini du type de schéma sélectionné. `SetNumericAttributeBase` écrit Base ; `ApplyAttributeDelta` applique un modificateur `Instant` avec l’opération `Add`.

`SendEvent` s’exécute de manière synchrone, préserve l’`instigator` et cible le Battler fourni. `ApplyEffect` accepte un `GameplayEffect` ; les effets `Instant` ne renvoient aucun handle persistant et ne peuvent pas accorder d’étiquettes ni de capacités.
