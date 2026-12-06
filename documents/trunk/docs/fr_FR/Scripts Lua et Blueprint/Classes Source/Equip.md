# Source.MapActors.Equip

`Equip` est un acteur de ramassage à visibilité conditionnelle lié à une entrée de données générales Equipment. Il déclare l’identifiant de l’équipement et l’effet sonore de ramassage, et s’ajoute à l’inventaire du joueur lors de la collision.

**Source des métadonnées :** `Scripts/Source/MapActors/Equip_meta.lua`

**Hérite de :** `Source.MapActors.ConditionalActor` (voir [Source.MapActors.ConditionalActor](<ConditionalActor.md>) pour les conditions de visibilité héritées).

L’éditeur affiche un aperçu `EquipAttributeSet` généré pour `ID`. Le champ `attributes` est en lecture seule et n’est pas sérialisé dans le JSON du Blueprint.

## Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `ID` | `string` | `"FILL_IT_BY_YOURSELF"` | Sélecteur d’énumération `Enums.GeneralData.Equip`. |
| `getSE` | `string` | `""` | Chemin sous Sounds ; repli sur `Audio.getSE`. |

## API runtime

Les méthodes d’instance omettent le receveur implicite `self` (`Source.MapActors.Equip`).

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `init` | `texture?`, `rect?`, `tag?` | — | Construit l’`EquipAttributeSet` généré à partir de `ID`. |
| `onCollision` | `other` | — | Événement. Ajoute l’équipement à l’inventaire du joueur via le flux de ramassage partagé. |

`Player:equip` applique `attributes.attrPlus` comme effet infini et exécute explicitement la capacité `onEquip` ou `onUnequip` des données générales.