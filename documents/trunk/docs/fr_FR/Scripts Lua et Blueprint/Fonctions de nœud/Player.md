# GlobalFunctions.Player

`GlobalFunctions.Player` fournit des nœuds Blueprint pour interroger l’acteur Player principal et modifier son inventaire, son équipement et ses attributs.

**Source des métadonnées :** `Scripts/GlobalFunctions/Player_meta.lua`

## Player

### Fonctions et événements

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `GetPlayer` | — | `player: Source.MapActors.Player` | Pure. Renvoie l’acteur Player principal. |
| `GetPlayerFrontPosition` | — | `position: sf.Vector2i` | Pure. Renvoie la tuile de carte directement devant le joueur. |
| `AddItem` | `itemID: string`, `count: int = 1` | — | Sélecteur `Enums.GeneralData.Item`. Ajoute des objets à l’inventaire du joueur. |
| `RemoveItem` | `itemID: string`, `count: int = 1` | `int` | Branches d’exécution : `Success` (`0`), `Failed` (`1`). Sélecteur `Enums.GeneralData.Item`. |
| `HasItem` | `itemID: string` | `value: bool` | Pure. Sélecteur `Enums.GeneralData.Item`. |
| `GetItemCount` | `itemID: string` | `count: int` | Pure. Sélecteur `Enums.GeneralData.Item`. |
| `AddEquip` | `equipID: string`, `count: int = 1` | — | Sélecteur `Enums.GeneralData.Equip`. Ajoute des équipements à l’inventaire du joueur. |
| `RemoveEquip` | `equipID: string`, `count: int = 1` | `int` | Branches d’exécution : `Success` (`0`), `Failed` (`1`). Sélecteur `Enums.GeneralData.Equip`. |
| `HasEquip` | `equipID: string` | `value: bool` | Pure. Sélecteur `Enums.GeneralData.Equip`. |
| `EquipItem` | `equipID: string` | — | Sélecteur `Enums.GeneralData.Equip`. Équipe l’objet indiqué. |
| `UnequipSlot` | `slotID: string` | — | Retire l’équipement de l’emplacement `slotID`. |
| `GetEquipInSlot` | `slotID: string` | `equipID: string` | Pure. Renvoie l’ID de l’équipement porté dans `slotID`. |
| `GetPlayerAttr` | `attrName: string` | `value: any` | Pure. Lit la valeur d’un attribut du joueur. |
| `SetPlayerAttr` | `attrName: string`, `value: any` | — | Définit la valeur d’un attribut du joueur (écrit Base pour les attributs numériques). |
| `GetPlayerAttrRef` | `attrName: string` | `value: any` | Pure. Renvoie une référence modifiable vers un attribut du joueur. |
| `HealPlayer` | `amount: int = 1` | — | Applique au joueur un effet de soin `Instant`. |
| `DamagePlayer` | `amount: int = 1` | — | Applique au joueur un effet de dégâts `Instant`. |
| `AddHP` | `amount: int = 1` | — | Applique au joueur un effet `Instant` sur les PV. |
| `AddGold` | `amount: int = 1` | — | Applique au joueur un effet `Instant` sur l’or. |
| `AddATK` | `amount: int = 1` | — | Applique au joueur un effet `Instant` sur l’ATK. |
| `AddDEF` | `amount: int = 1` | — | Applique au joueur un effet `Instant` sur la DEF. |
| `AddEXP` | `amount: int = 1` | — | Applique au joueur un effet `Instant` sur l’EXP. |
| `MeetPlayer` | `actors: Engine.Actor[]` | `playerInfo: Union[Source.MapActors.Player, nil]` | Pure. Renvoie le joueur principal s’il est présent dans `actors`, sinon `nil`. |

Les helpers d’attribut utilisent en priorité les attributs Player générés. Les setters numériques écrivent les valeurs Base. Les nœuds de soin, de dégâts et d’ajout de statistiques appliquent des effets `Instant`. Les nœuds d’état se trouvent dans [GlobalFunctions.Gameplay](<Gameplay.md>).
