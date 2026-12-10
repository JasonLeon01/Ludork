# Global.BaseActor

Chargez `require("Global.BaseActor")` pour dériver un acteur de carte Lua disposant d’un déplacement continu sans obstacle en coordonnées de carte.

**Source des métadonnées :** `Scripts/Global/BaseActor_meta.lua`

**Hérite de :** [`Engine.Actor`](<../Core Modules/Engine/Types de gameplay.md#actor>)

`actor:moveTo(destination)` accepte une position absolue `sf.Vector2f` en unités de carte (par exemple, `2.5` se situe au milieu de la case `2`). Lors des mises à jour fixes, l’acteur se déplace en ligne droite vers `destination` à sa vitesse positive `speed` en pixels logiques par seconde (valeur par défaut `64`), se cale exactement sur `destination` à l’arrivée et met à jour son occupation sur la carte. Indiquer une nouvelle destination remplace la précédente ; indiquer la position actuelle de l’acteur efface toute destination active et renvoie `true`. L’appel renvoie `false` si le déplacement est désactivé ou si l’acteur a été détruit.

`getVelocity()` renvoie la vitesse courante en pixels par seconde (`sf.Vector2f`), ou `nil` en l’absence de direction de déplacement active. `isMoving()` renvoie `true` tant qu’une destination est active ou si l’acteur s’est déplacé lors de la dernière mise à jour fixe. `stop()` interrompt le déplacement à la position décimale actuelle. Le déplacement est activé par défaut : lisez cet état avec `getMoveEnabled()`, ou appelez `setMoveEnabled(false)` pour arrêter puis désactiver le déplacement. Retirer l’acteur de sa carte, changer de carte ou le marquer comme détruit efface sa destination.

## Fonctions Blueprint

Les méthodes d’instance omettent le receveur implicite `self` (`Global.BaseActor`), exposé par les nœuds Blueprint comme première broche cible.

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `moveTo` | `destination: sf.Vector2f` | `bool` | Branches d’exécution : `success` (`true`), `fail` (`false`). |
| `getVelocity` | — | `velocity: sf.Vector2f` | Pure. Renvoie `nil` à l’arrêt. |
| `isMoving` | — | `isMoving: bool` | Pure. |
| `getMoveEnabled` | — | `moveEnabled: bool` | Pure. |
| `setMoveEnabled` | `enabled: bool` | — | Exécution (`default`). Passer `false` arrête aussi le déplacement en cours. |
| `stop` | — | — | Exécution (`default`). |
