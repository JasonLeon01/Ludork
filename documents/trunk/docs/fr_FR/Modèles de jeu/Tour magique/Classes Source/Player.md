# Source.MapActors.Player

Dans Vide, `Source.MapActors.Player` dérive de `Engine.Actor`. Son Blueprint identifie et place un joueur immobile dont la position est restaurée au chargement. Tour magique fournit l’implémentation Character et Battler décrite ci-dessous, avec déplacements, nom, inventaire, équipement et attributs.

**Source des métadonnées :** `Scripts/Source/MapActors/Player_meta.lua`

**Hérite de :** [`Source.MapActors.MotaActor`](<MotaActor.md>), `Engine.Character`, `Source.Battler`

L’éditeur affiche un aperçu en lecture seule du `PlayerAttributeSet` généré. L’aperçu n’est pas sérialisé dans le JSON du Blueprint.

## Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `ID` | `string` | `"FILL_IT_BY_YOURSELF"` | Sélecteur d’énumération `Enums.GeneralData.Player`. |
| `tickable` | `bool` | `true` | — |
| `collisionEnabled` | `bool` | `true` | — |
| `animatable` | `bool` | `true` | — |
| `speed` | `float` | `96` | — |

`attributes` est le `PlayerAttributeSet` généré. L’inventaire, l’équipement, le mouvement et le système de capacités sont de l’état runtime.

## Fonctions et événements Blueprint

Les méthodes d’instance omettent le receveur implicite `self` (`Source.MapActors.Player`), que les nœuds de Blueprint exposent comme première broche cible.

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getDisplayName` | — | `name: string` | Pure. Retourne le nom personnalisé tel quel ou la valeur par défaut localisée des données générales. |
| `setName` | `name: string` | `success: bool` | Branches d’exécution : `Success`, `Invalid`. Valide et met à jour le nom personnalisé du joueur. |
| `onFixedTick` | `fixedDelta: float` | — | Événement. Sortie d’exécution par défaut. |
| `addItem` | `itemID: string`, `count: int = 1` | — | Sélecteur `Enums.GeneralData.Item`. Ajoute des objets à l’inventaire. |
| `removeItem` | `itemID: string`, `count: int = 1` | `bool` | Branches d’exécution : `Success`, `Failed`. Sélecteur `Enums.GeneralData.Item`. |
| `getItemCount` | `itemID: string` | `count: int` | Pure. Sélecteur `Enums.GeneralData.Item`. |
| `hasItem` | `itemID: string` | `value: bool` | Pure. Sélecteur `Enums.GeneralData.Item`. |
| `addEquip` | `equipID: string`, `count: int = 1` | — | Sélecteur `Enums.GeneralData.Equip`. Ajoute des équipements à l’inventaire. |
| `removeEquip` | `equipID: string`, `count: int = 1` | `bool` | Branches d’exécution : `Success`, `Failed`. Sélecteur `Enums.GeneralData.Equip`. |
| `equip` | `equipID: string` | — | Sélecteur `Enums.GeneralData.Equip`. Équipe l’objet et met à jour son effet infini. |
| `unequip` | `slotID: string` | — | Déséquipe l’emplacement spécifié. Sortie d’exécution par défaut. |
| `getEquipCount` | `equipID: string` | `count: int` | Pure. Sélecteur `Enums.GeneralData.Equip`. |
| `hasEquip` | `equipID: string` | `value: bool` | Pure. Sélecteur `Enums.GeneralData.Equip`. |
| `getEquipInfo` | `slotID: string` | `value: string` | Pure. Retourne l’ID de l’équipement actuellement dans `slotID`. |
| `getForbiddenMoving` | — | `value: bool` | Pure. Indique si le mouvement du joueur est interdit. |
| `setForbiddenMoving` | `value: bool` | — | Active ou désactive la restriction de mouvement du joueur. Sortie d’exécution par défaut. |

## API runtime Lua

- **`Player.MAX_NAME_GRAPHEMES`** (`int`, `32`) — Longueur maximale du nom du joueur en clusters de graphèmes.

Les méthodes d’instance omettent le receveur implicite `self` (`Source.MapActors.Player`) ; les fonctions statiques s’appellent directement sur `Player`.

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `ValidateName` | `name: string` | `string`, `Enums.PlayerNameValidationError?` | Statique. Retourne le candidat rogné et l’erreur de validation (`nil` quand il est valide). |
| `init` | `texture?`, `tag?` | — | Construit l’ensemble d’attributs, le système de capacités et un état d’inventaire et d’équipement vide. |
| `InitPlayer` | `playerPath: string`, `applyInitialEquipment?: bool = true` | `Source.MapActors.Player` | Statique. Construit un Player à partir d’un chemin de classe Blueprint et applique facultativement l’équipement initial de la Class. |
| `FromDict` | `data: table` | `Source.MapActors.Player` | Statique. Restaure les valeurs de base, les capacités d’inventaire, les effets d’équipement et les effets d’état sans appliquer l’équipement initial de la Class ni exécuter les graphes de membre. |
| `asDict` | — | `SaveData` | Sérialise l’état stable, en excluant les handles d’effets runtime. Lors de la sauvegarde du groupe, `SaveCodec` ajoute le [champ facultatif `childActors`](<../../../Scripts Lua et Blueprint/Gameplay par défaut/Données d’exécution, configuration et sauvegardes.md#persistance-des-acteurs-enfants>) à la fiche du joueur. |
| `activateItem` | `itemID: string` | `GlobalCore.GameplayAbilityResult` | Active `GeneralData.Item.<id>.onUse`. |
| `consumeMovementSpecialPath` | — | `sf.Vector2i[]` | Récupère et efface les cellules de carte parcourues à l’arrivée. |
| `setVirtualJoystickMoveOffset` | `offset: sf.Vector2i?` | — | Définit un décalage cardinal d’une cellule pour le mouvement sur la carte maintenu au [joystick virtuel](<../../../Scripts Lua et Blueprint/Gameplay par défaut/Fenêtres, menus, entrées et contrôles.md#joystick-virtuel>), ou l’efface avec `nil`. |
| `getClassPath` | — | `string` | Retourne le chemin de classe Blueprint reconstructible. |
| `setClassPath` | `path: string` | — | Définit le chemin de classe Blueprint reconstructible. |
| `getItems` | — | `table<string, int>` | Retourne un instantané indépendant du nombre d’objets ; utilisez les commandes d’inventaire pour modifier le Player. |
| `getEquips` | — | `table<string, int>` | Retourne un instantané indépendant du nombre d’équipements ; utilisez les commandes d’équipement pour modifier le Player. |
| `restoreFromData` | `data: table` | — | Restaure l’état enregistré dans un Player de la même classe Blueprint sans rejouer les graphes de membre. |
| `MeetPlayer` | `actors: Engine.Actor[]`, `player: Source.MapActors.Player` | `Source.MapActors.Player?` | Statique. Retourne le joueur spécifié uniquement s’il est présent dans le tableau d’acteurs. |

Équiper ou déséquiper au runtime change l’effet infini avant que le graphe correspondant ne s’exécute. À chaque image, `Player` synchronise l’animation et l’orientation d’`Engine.Character` d’après le déplacement de `MotaActor`, et un `MapMove` bloqué oriente tout de même le personnage dans la direction demandée sauf si `directionFix` est actif. La fin d’un mouvement envoie `Event.Movement.Step`.

La valeur courante de HP est contrainte entre `0` et `MAXHP`. La croissance permanente de MAXHP et de LEVEL utilise des deltas de valeur de base. Les changements d’effets et de contraintes ne modifient jamais les valeurs de base de progression.

`setName` rogne les espaces Unicode et accepte entre 1 et `Player.MAX_NAME_GRAPHEMES` clusters de graphèmes. `Enums.PlayerNameValidationError.EMPTY` vaut `"empty"` ; `TOO_LONG` vaut `"tooLong"`. Une entrée invalide laisse le nom inchangé. `getDisplayName` retourne le nom personnalisé tel quel ou la valeur par défaut localisée des données générales.
