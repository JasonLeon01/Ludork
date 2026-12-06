# GlobalFunctions.Movement

`GlobalFunctions.Movement` fournit des nœuds Blueprint qui activent ou désactivent le déplacement d’un acteur, attribuent des routes de déplacement explicites et lancent la recherche de chemin automatique.

**Source des métadonnées :** `Scripts/GlobalFunctions/Movement_meta.lua`

Les fonctions de route et de recherche de chemin renvoient un `Engine.AsyncOperation`. Elles émettent `Enums.MovementLatentOutput.STARTED` (`0`) et se terminent avec `FINISHED` (`1`), ce qui correspond aux branches Blueprint `Started` / `Finished`. Le remplacement et l’annulation de route suivent [Actor.setRoute](<../Modules globaux et Core/Core Modules/Engine/Types de gameplay.md#itinéraires-et-durée-de-vie-des-opérations>).

## Movement

### Fonctions et événements

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `SetMoveEnabledByTag` | `tag: string`, `enabled: bool = true` | — | Active ou désactive le déplacement de l’acteur correspondant à `tag`. |
| `SetMoveRoute` | `actor: Engine.Actor`, `route: sf.Vector2i[] = {}` | `Engine.AsyncOperation` | Latent. Branches : `Started` (`0`), `Finished` (`1`). Éditeur de route de déplacement sur `route` (`MoveRouteVars`). |
| `SetAutoPathToDestination` | `actor: Engine.Actor`, `destination: sf.Vector2i = sf.Vector2i(0, 0)` | `Engine.AsyncOperation` | Latent. Branches : `Started` (`0`), `Finished` (`1`). Déplace `actor` vers `destination` par recherche de chemin. |
| `SetAutoPathToDestinationByTag` | `tag: string`, `destination: sf.Vector2i = sf.Vector2i(0, 0)` | `Engine.AsyncOperation` | Latent. Branches : `Started` (`0`), `Finished` (`1`). Déplace l’acteur correspondant à `tag` vers `destination` par recherche de chemin. |
