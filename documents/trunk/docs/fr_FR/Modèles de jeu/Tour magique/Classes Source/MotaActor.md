# Source.MapActors.MotaActor

Le module facultatif du Gameplay par défaut `require("Source.MapActors.MotaActor")` spécialise [`Global.BaseActor`](<../../../Scripts Lua et Blueprint/Modules globaux et Core/Global APIs/BaseActor.md>) pour les pas sur la grille, les itinéraires scriptés et la recherche de chemin A* à quatre directions.

**Source des métadonnées :** `Scripts/Source/MapActors/MotaActor_meta.lua`

**Hérite de :** [`Global.BaseActor`](<../../../Scripts Lua et Blueprint/Modules globaux et Core/Global APIs/BaseActor.md>)

`getMapPosition()` redéfinit la méthode de `Engine.Actor` pour renvoyer un `sf.Vector2f` dont chaque composante est arrondie vers le bas à la limite de sa case. `getStepOriginCell()` renvoie la case de départ du pas en cours, ou la case actuelle au repos.

`moveTo(destination)` arrondit `destination` vers le bas jusqu’à une case, met en file un itinéraire A* à quatre directions et indique si un chemin a été trouvé (`false` si le déplacement est désactivé, si l’acteur est détruit ou s’il n’appartient à aucune carte). Pour attendre la fin du trajet en Lua, appelez `local operation, found = actor:setRouteTo(destination)`. Si un pas est déjà en cours, l’acteur le termine puis suit le nouvel itinéraire depuis sa case d’arrivée. `GlobalFunctions.Movement.SetAutoPathToDestination` expose ce comportement en Blueprint.

`MapMove(offset)` reçoit un `sf.Vector2i`, borne chaque composante à `-1`, `0` ou `1` et tente un pas d’une case. La méthode renvoie `true` si le pas démarre, et `false` si le déplacement est désactivé, si l’acteur n’a pas de carte, si un pas est déjà en cours, si le décalage borné vaut `(0, 0)` ou si la case cible est hors limites ou infranchissable. Lorsque la case cible est infranchissable, `onCollision` est déclenché sur l’acteur en déplacement puis sur chaque acteur bloquant restant qui demeure visible et non détruit.

Pour les [instances de sprites](<../../../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Types de gameplay.md#instancedspritecomponent>), un pas bloqué teste la case visée et l’arrivée teste les cases occupées à destination. L’acteur en mouvement reçoit d’abord la liste habituelle des acteurs. Pour chaque hôte, l’acteur en mouvement puis l’hôte reçoivent `onInstanceCollision` ou `onInstanceOverlap` avec les résultats de cet hôte, avant l’événement ordinaire de l’hôte. Les instances supprimées par le premier rappel sont retirées des notifications suivantes. Le déplacement instantané par clic suit le même ordre pour les chevauchements.

En Lua, `findPathResult(start, goal, excludedAnchors?, map?)` exécute une recherche A* à quatre directions sur `map` (par défaut la carte de l’acteur). Les positions acceptent `sf.Vector2i` ou `sf.Vector2f`, les coordonnées décimales étant arrondies vers le bas ; le paramètre facultatif `excludedAnchors` liste les cases d’ancrage `sf.Vector2i` que la recherche ne doit pas traverser. La table renvoyée contient trois tableaux `sf.Vector2i[]` : `offsets` (déplacements relatifs), `points` (cases absolues après `start`) et `route` (cases absolues incluant `start`). Une destination inaccessible, une coordonnée hors plage ou une carte non prête laisse les trois tableaux vides ; lorsque `start` et `goal` coïncident sur une carte prête, seule `route` contient leur case. La recherche respecte l’empreinte de l’acteur mobile, les règles de franchissement directionnelles de la carte et les bloqueurs de transit en recherche de chemin.

## Fonctions Blueprint

Les méthodes d’instance omettent le receveur implicite `self` (`Source.MapActors.MotaActor`), exposé par les nœuds Blueprint comme première broche cible. `moveTo`, `getVelocity`, `isMoving`, `getMoveEnabled`, `setMoveEnabled` et `stop` sont héritées de [`Global.BaseActor`](<../../../Scripts Lua et Blueprint/Modules globaux et Core/Global APIs/BaseActor.md>), avec la sémantique de pas sur la grille lorsqu’elles sont redéfinies ci-dessus.

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getMapPosition` | — | `pos: sf.Vector2f` | Pure. Coordonnées arrondies vers le bas aux limites de case. |
| `MapMove` | `offset: sf.Vector2i` | `bool` | Branches d’exécution : `success` (`true`), `fail` (`false`). |
| `getStepOriginCell` | — | `cell: sf.Vector2i` | Pure. |
| `isInRoute` | — | `isInRoute: bool` | Pure. |
| `setRoute` | `route: sf.Vector2i[] = {}` | `Engine.AsyncOperation` | Exécution (`default`). Métadonnées de l’éditeur : `MoveRouteVars = { "route" }`. |
| `getRoute` | — | `route: sf.Vector2i[]` | Pure. Renvoie `nil` une fois l’itinéraire effacé. |

## Itinéraires et durée de vie des opérations

`actor:setRoute(route)` renvoie une `Engine.AsyncOperation` qui émet `0` au démarrage et se termine avec `1` lorsque l’itinéraire et tout pas en cours sont terminés (ou une opération annulée si l’acteur est déjà détruit). Omettre `route` utilise `{}` par défaut ; passer `nil` efface l’itinéraire stocké afin que `getRoute()` renvoie `nil`. Si un pas en file échoue, les pas restants sont effacés sauf si un callback démarre un nouvel itinéraire. Le nœud Blueprint `setRoute` poursuit immédiatement par `default` ; utilisez les [nœuds Movement](<../Fonctions de nœud/Movement.md>) pour les branches `Started` / `Finished`.

- **Déclencheurs d’annulation :** démarrer un nouvel itinéraire, appeler `stop()`, désactiver le déplacement, détruire l’acteur ou changer sa carte annule toute opération d’itinéraire inachevée.
- **Pas interrompus :** `stop()` et `setMoveEnabled(false)` placent l’acteur sur la case la plus proche. Si cette case diffère du départ, l’acteur interrompt son mouvement, met à jour son occupation, déclenche une fois la séquence de chevauchement, puis appelle `_onArrivedAtMapCell()`. Un arrêt sur la case de départ, l’arrêt d’un trajet non commencé ou des appels répétés à `stop()` ne déclenchent aucune notification d’arrivée.
- **Callbacks réentrants :** les arrivées normales et interrompues cessent de distribuer les notifications de l’ancienne cellule si un callback détruit ou masque l’acteur en déplacement, change sa carte ou l’éloigne de la cellule d’arrivée (le déplacement normal jette aussi le temps d’image restant). `stop()` efface l’ancien déplacement avant l’exécution des callbacks d’annulation, de sorte qu’un nouvel itinéraire démarré depuis un callback est préservé.

`getRoute()` renvoie une copie des pas relatifs restants, ou `nil` après l’effacement de l’itinéraire (par exemple via `stop()` ou `setRoute(nil)`). `isInRoute()` indique si un itinéraire est actif et `isMoving()` inclut les pas d’itinéraire en attente. Les sous-classes peuvent redéfinir `_getContinueMoveOffset()` pour le déplacement continu sur maintien d’entrée et `_onArrivedAtMapCell()` pour les hooks d’arrivée par case.
