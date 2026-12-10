# Source.MapActors.DoorBase

`DoorBase` est un acteur de carte à visibilité conditionnelle pour les portes animées ; il déclare les propriétés de collision, d’intervalle d’ouverture, de son de porte et d’état, ainsi que des méthodes latentes d’ouverture et de fermeture.

**Source des métadonnées :** `Scripts/Source/MapActors/DoorBase_meta.lua`

## DoorBase

**Hérite de :** `Source.MapActors.ConditionalActor` (voir [Source.MapActors.ConditionalActor](<ConditionalActor.md>) pour les conditions de visibilité héritées).

`openDoor()` et `closeDoor()` retournent `Engine.AsyncOperation`. Le démarrage de l’animation émet `Enums.MovementLatentOutput.STARTED` (`0`) ; l’achèvement retourne `FINISHED` (`1`), ce qui correspond aux branches Blueprint `Started` / `Finished`.

Les demandes répétées dans la même direction partagent l’opération en attente ; une demande dans la direction opposée l’annule. Ouvrir une porte déjà ouverte ou fermer une porte déjà fermée se termine immédiatement. L’ouverture normale se termine avant que la porte ne se détruise elle-même ; toute autre destruction annule une opération inachevée.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `collisionEnabled` | `bool` | `true` | — |
| `openInterval` | `float` | `0.05` | Intervalle entre images pour l’animation de la porte. |
| `gateSE` | `string` | `""` | Chemin : `/Game/Assets/Sounds` ; repli de configuration : `Audio.gateSE`. |
| `opening` | `bool` | `false` | — |
| `closing` | `bool` | `false` | — |

### Fonctions et événements

Les méthodes d’instance omettent le receveur implicite `self` (`Source.MapActors.DoorBase`), que les nœuds de Blueprint exposent comme première broche cible.

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `openDoor` | — | `Engine.AsyncOperation` | Latent. Branches : `Started` (`0`), `Finished` (`1`). Ouvre la porte et la détruit après une fin normale. |
| `closeDoor` | — | `Engine.AsyncOperation` | Latent. Branches : `Started` (`0`), `Finished` (`1`). Ferme la porte. |
| `onTick` | `deltaTime: float` | — | Événement. Sortie d’exécution par défaut. |