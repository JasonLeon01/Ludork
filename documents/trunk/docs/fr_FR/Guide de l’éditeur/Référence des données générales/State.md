# State

Définit les effets de statut persistants, leur cumulabilité et leurs graphes de capacité déclenchés par les pas ou par un hook.

**Source :** `Data/General/State.json` · **Événements de membre :** `onWalk`, `onHookTriggered`

## Schéma

| Champ | Type | Valeur par défaut | Description |
|---|---|---|---|
| `name` | `string` | `""` | Nom affiché de cet état. |
| `desc` | `string` | `""` | Description affichée de cet état. |
| `icon` | `file` | `""` | Chemin logique canonique de l’icône (racine du sélecteur : `/Game/Assets/Icons`). |
| `stackable` | `bool` | `false` | Indique si réappliquer cet état incrémente le nombre de cumuls existant. |

## Notes d’édition

Appliquer un état crée un effet de gameplay infini et accorde ses capacités d’événement :

- **`onWalk` :** écoute `Event.Movement.Step`.
- **`onHookTriggered` :** déclenché explicitement par `Event.State.Trigger.<stateID>` ou via `GlobalFunctions.Gameplay.SendEvent` dans un graphe de gameplay. Appliquer ou cumuler l’état n’émet pas `onHookTriggered`.