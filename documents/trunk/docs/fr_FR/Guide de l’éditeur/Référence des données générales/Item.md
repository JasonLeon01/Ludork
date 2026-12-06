# Item

Définit les objets d’inventaire, leur utilisabilité, leur prix en boutique, la présentation de leur icône et les graphes de capacité de ramassage et d’utilisation.

**Source :** `Data/General/Item.json` · **Événements de membre :** `onDrop`, `onUse`

## Schéma

| Champ | Type | Valeur par défaut | Description |
|---|---|---|---|
| `name` | `string` | `""` | Nom affiché de cet objet. |
| `desc` | `string` | `""` | Description affichée de cet objet. |
| `usable` | `bool` | `false` | Indique si l’objet peut être activé depuis l’inventaire pour déclencher `onUse`. |
| `price` | `int` | `0` | Prix d’achat en boutique. La vente rapporte `floor(price / 2)` pièces d’or ; les objets dont le prix de vente est `0` ne sont pas proposés à la vente. |
| `icon` | `file` | `""` | Chemin logique canonique de l’icône (racine du sélecteur : `/Game/Assets/Icons`). |
| `cost` | `bool` | `true` | Indique si l’inventaire affiche le nombre d’objets empilés. |

## Notes d’édition

- **`onUse` :** activé par l’inventaire avec le joueur comme `GameplayEventData.target`. Placez ici les nœuds de retrait d’état, car ils agissent sur le joueur.
- **`onDrop` :** activé une seule fois par les butins d’ennemis, avec l’acteur Item créé comme `GameplayEventData.target`. Le schéma `Item` ne déclare aucun événement `onGet`.