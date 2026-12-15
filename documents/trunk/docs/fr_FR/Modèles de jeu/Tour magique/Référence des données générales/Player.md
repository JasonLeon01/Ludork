# Player

Définit les préréglages de personnages jouables, en référençant un membre `Class` et en fixant les attributs de combat de départ, les statistiques de progression et les effets d’attaque.

**Source :** `Data/General/Player.json` · **Événements de membre :** Aucun

## Schéma

| Champ | Type | Valeur par défaut | Description |
|---|---|---|---|
| `name` | `string` | `""` | Nom affiché de ce préréglage de joueur. |
| `desc` | `string` | `""` | Description affichée de ce préréglage de joueur. |
| `CLASS` | `{ enum = "Enums.GeneralData.Class", valueType = "string" }` | `""` | Identifiant du membre `Class` qui définit les emplacements d’équipement et l’équipement initial. |
| `MAXHP` | `int` | `1000` | PV maximum de départ. |
| `HP` | `int` | `1000` | PV actuels de départ. |
| `ATK` | `int` | `10` | Valeur d’attaque de départ. |
| `DEF` | `int` | `10` | Valeur de défense de départ. |
| `EXP` | `int` | `0` | Expérience de départ. |
| `GOLD` | `int` | `0` | Or de départ. |
| `LEVEL` | `int` | `1` | Niveau de départ. |
| `animationKey` | `{ enum = "Enums.Animation", valueType = "string" }` | `""` | Animation image par image de l’attaque. Laissez la clé vide pour la désactiver. |
| `particleKey` | `{ enum = "Enums.Particle", valueType = "string" }` | `""` | Effet de particules de l’attaque. Laissez la clé vide pour le désactiver. |

## Notes d’édition

Dans le projet Game, le membre `Bravor` définit `MAXHP = 2000` et `HP = 1000`. Au runtime, le membre sélectionné est copié dans `PlayerAttributeSet` ; le Blueprint `Data/Blueprints/Players/BP_Bravor.json` ne stocke que l’`ID` du membre.