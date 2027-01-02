# Source.MapActors.Teleporter

`Teleporter` est un acteur de carte à visibilité conditionnelle pour les escaliers et les transferts directs entre cartes. Il déclare les propriétés de direction d’escalier, de décalage d’arrivée, d’effet sonore, de transition et de temporisation, ainsi que des méthodes Blueprint de transfert par escalier et de carte choisie.

**Source des métadonnées :** `Scripts/Source/MapActors/Teleporter_meta.lua`

## Teleporter

**Hérite de :** `Source.MapActors.ConditionalActor` (voir [Source.MapActors.ConditionalActor](<ConditionalActor.md>) pour les conditions de visibilité héritées).

`goUpstairs` et `goDownstairs` enregistrent le `getTeleportPosition()` de l’escalier déclencheur (y compris `Offset`) et son `getMapTag()` brut une fois la demande de transfert acceptée. L’arrivée enregistre l’escalier de destination. Pour les règles de découverte et d’affichage, voir [Fenêtres, menus, entrées et contrôles](<../../../Scripts Lua et Blueprint/Gameplay par défaut/Fenêtres, menus, entrées et contrôles.md>).

`stairDirection` utilise le module d’énumération autonome `Enums.StairDirection` et propose `None` (téléporteur ordinaire, la valeur par défaut), `Up` et `Down`, en stockant la valeur de chaîne correspondante. Configurez chaque Blueprint d’escalier, y compris les variantes personnalisées, avec sa direction. Le code Lua charge `local StairDirection = require("Enums.StairDirection")` et utilise `StairDirection.None`, `StairDirection.Up` ou `StairDirection.Down`.

Monter sélectionne l’escalier `Down` visible et encore présent le plus proche sur la carte suivante, et descendre sélectionne un escalier `Up`. La distance est mesurée entre la position décalée de l’escalier source et la position de carte de chaque candidat à l’aide de la distance euclidienne au carré ; à distances égales, l’ordre des acteurs est conservé et l’arrivée applique l’`Offset` de l’escalier sélectionné.

Sur les plateformes natives, les escaliers entre étages ordinaires à la racine des cartes utilisent un fondu enchaîné de 0,5 seconde : l’image de départ montre le joueur sur l’escalier, et la destination apparaît d’emblée avec le joueur sur la case d’arrivée et les indications de dégâts visibles déjà prêtes.

Sur toutes les plateformes, si un transfert par escalier vers une autre carte ne trouve aucun escalier correspondant après restauration de la destination, la scène replace le joueur sur la carte et la case de départ, rétablit son autorisation de déplacement et conserve le point de départ enregistré sans substituer une autre direction ni un téléporteur ordinaire. Un transfert vers des coordonnées explicites ne nécessite pas d’escalier à destination. Les raccourcis de carte restent bloqués de l’acceptation de la demande jusqu’à la fin ou l’annulation du transfert.

`FindNearestTeleporter(actors, position, stairDirection?)` accepte la même énumération. Omettre l’argument recherche parmi tous les téléporteurs ; passer `None` filtre les téléporteurs ordinaires. `IsAsideOrOverlapping` et les transferts généraux au téléporteur le plus proche recherchent dans toutes les directions.

`goToMap(mapPath, position, record = true)` expose un sélecteur de carte et de tuile dans Blueprint. Il transfère directement à `position` sans chercher de Teleporter de destination. Avec l’enregistrement activé, la source stocke le `getTeleportPosition()` de cet acteur et son étiquette brute ; la destination stocke la tuile choisie avec une étiquette vide. Passer `false` n’ajoute aucune des deux extrémités et préserve les enregistrements existants. Les destinations de cartes enfants sont résolues vers le manifeste de leur monde et les coordonnées du monde.

Chaque extrémité est stockée sous son propre chemin de carte. Les cartes source et destination appartiennent à leurs régions configurées respectives, et la fenêtre des téléporteurs d’étage ne liste que les cartes visitées de la région actuelle. Les transferts par escalier résolvent la région de la carte source ; le chargement de carte résout la région de destination. Une carte hors de toutes les régions configurées efface la région actuelle et n’affiche aucune entrée d’étage.

Les demandes de transfert utilisent [GameplayScene.requestFloorStep et requestMapTransfer](<Gameplay.md#gameplayscene>). Les demandes rejetées ne modifient ni le mouvement ni les enregistrements. Lorsqu’un second clic complète instantanément un itinéraire sur un téléporteur, la transition démarre avec le joueur à ce téléporteur.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `Offset` | `sf.Vector2i` | `sf.Vector2i(0, 0)` | Décalage de tuile d’arrivée appliqué au transfert. |
| `stairDirection` | `Enums.StairDirection` | `"None"` | Sélecteur d’énumération de chaînes (`None`, `Up`, `Down`). |
| `stairSE` | `string` | `""` | Chemin : `/Game/Assets/Sounds` ; repli de configuration : `Audio.stairSE`. |
| `transitionName` | `string` | `""` | Chemin : `/Game/Assets/Transitions`. |
| `transitionTime` | `float` | `0.5` | Durée de la transition en secondes. |

### Fonctions et événements

Les méthodes d’instance omettent le receveur implicite `self` (`Source.MapActors.Teleporter`), que les nœuds de Blueprint exposent comme première broche cible. Laissez la broche cible non définie pour utiliser le propriétaire actuel du Blueprint Teleporter, ou connectez une autre instance de Teleporter.

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `goUpstairs` | — | — | Transfère vers l’étage supérieur et enregistre les deux extrémités à l’acceptation. Sortie d’exécution par défaut. |
| `goDownstairs` | — | — | Transfère vers l’étage inférieur et enregistre les deux extrémités à l’acceptation. Sortie d’exécution par défaut. |
| `goToMap` | `mapPath: string`, `position: sf.Vector2i`, `record: bool = true` | — | Transfère directement à `position` sur `mapPath`. Les métadonnées `Transfer` lient `position` à `mapPath`. Sortie d’exécution par défaut. |