# Source.MapActors.Item

`Item` est un acteur de ramassage à visibilité conditionnelle lié à une entrée de données générales Item. Il déclare l’identifiant de l’objet, le nombre au ramassage et l’effet sonore, et ajoute `count` objets à l’inventaire du joueur lors de la collision.

**Source des métadonnées :** `Scripts/Source/MapActors/Item_meta.lua`

**Hérite de :** `Source.MapActors.ConditionalActor` (voir [Source.MapActors.ConditionalActor](<ConditionalActor.md>) pour les conditions de visibilité héritées).

L’éditeur affiche un aperçu `ItemAttributeSet` généré pour `ID`. Le champ `attributes` est en lecture seule et n’est pas sérialisé dans le JSON du Blueprint.

## Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `ID` | `string` | `""` | Sélecteur d’énumération `Enums.GeneralData.Item`. |
| `count` | `int` | `1` | Nombre d’objets accordés au ramassage. |
| `getSE` | `string` | `""` | Chemin sous Sounds ; repli sur `Audio.getSE`. |

## API runtime

Les méthodes d’instance omettent le receveur implicite `self` (`Source.MapActors.Item`).

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `init` | `texture?`, `rect?`, `tag?` | — | Construit l’`ItemAttributeSet` généré à partir de `ID`. |
| `onCollision` | `other` | — | Événement. Ajoute `count` objets à l’inventaire du joueur via le flux de ramassage partagé. |

Le joueur accorde `GeneralData.Item.<ID>.onUse` tant que le nombre d’objets est positif. Les butins d’ennemis activent explicitement `onDrop`.