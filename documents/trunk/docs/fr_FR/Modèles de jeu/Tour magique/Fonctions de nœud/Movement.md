# GlobalFunctions.Movement

`GlobalFunctions.Movement` fournit des nœuds Blueprint qui activent ou désactivent le déplacement d’un acteur, attribuent des routes de déplacement explicites et lancent la recherche de chemin automatique.

**Source des métadonnées :** `Scripts/GlobalFunctions/Movement_meta.lua`

Les fonctions de route et de recherche de chemin renvoient un `Engine.AsyncOperation`. Elles émettent `Enums.MovementLatentOutput.STARTED` (`0`) et se terminent avec `FINISHED` (`1`), ce qui correspond aux branches Blueprint `Started` / `Finished`. Le remplacement et l’annulation de route suivent [MotaActor.setRoute](<../Classes Source/MotaActor.md#itinéraires-et-durée-de-vie-des-opérations>).

`destination` utilise les unités de carte (`sf.Vector2f`), chaque coordonnée étant arrondie vers le bas jusqu’à sa case cible. Si la cible est absente ou n’est pas un `MotaActor`, si le déplacement du `Player` est interdit ou si la scène bloque les entrées, les fonctions latentes renvoient une opération qui émet immédiatement `Started` et se termine avec `Finished`.

## Movement

### Fonctions et événements

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `SetMoveEnabledByTag` | `tag: string`, `enabled: bool = true` | — | Active ou désactive le déplacement du `MotaActor` correspondant à `tag` (sans effet s’il est absent ou n’est pas un `MotaActor`). |
| `SetMoveRoute` | `actor: Source.MapActors.MotaActor`, `route: sf.Vector2i[] = {}` | `Engine.AsyncOperation` | Latent. Branches : `Started` (`0`), `Finished` (`1`). Éditeur de route de déplacement sur `route` (`MoveRouteVars`). |
| `SetAutoPathToDestination` | `actor: Source.MapActors.MotaActor`, `destination: sf.Vector2f = sf.Vector2f(0, 0)` | `Engine.AsyncOperation` | Latent. Branches : `Started` (`0`), `Finished` (`1`). Déplace `actor` vers `destination` par recherche de chemin. |
| `SetAutoPathToDestinationByTag` | `tag: string`, `destination: sf.Vector2f = sf.Vector2f(0, 0)` | `Engine.AsyncOperation` | Latent. Branches : `Started` (`0`), `Finished` (`1`). Déplace l’acteur correspondant à `tag` vers `destination` par recherche de chemin. |
