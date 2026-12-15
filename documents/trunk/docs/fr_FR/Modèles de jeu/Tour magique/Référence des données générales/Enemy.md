# Enemy

Définit les statistiques de combat des ennemis, les récompenses de défaite, les butins d’objets, les paramètres des capacités spéciales et les effets d’attaque.

**Source :** `Data/General/Enemy.json` · **Événements de membre :** Aucun (les capacités de gameplay gèrent le comportement à la défaite)

## Schéma

| Champ | Type | Valeur par défaut | Description |
|---|---|---|---|
| `name` | `string` | `"NEW ENEMY"` | Nom affiché de cet ennemi. |
| `desc` | `string` | `"NEW ENEMY DESC"` | Description affichée de cet ennemi. |
| `MAXHP` | `int` | `0` | PV maximum. |
| `ATK` | `int` | `0` | Valeur d’attaque. |
| `DEF` | `int` | `0` | Valeur de défense. |
| `EXP` | `int` | `0` | Expérience accordée à la défaite. |
| `GOLD` | `int` | `0` | Or accordé à la défaite. |
| `drops` | `Dict[string, sf.Vector2i]` | `{}` | Chemins de classes Blueprint d’objets associés à des décalages en cellules de carte depuis l’ennemi vaincu. |
| `special` | `{ dict = "any", key = { enum = "Enums.GeneralData.Special", valueType = "string" } }` | `{}` | Identifiants de membres `Special` associés à leurs paramètres typés. |
| `animationKey` | `{ enum = "Enums.Animation", valueType = "string" }` | `""` | Animation image par image de l’attaque. Laissez la clé vide pour la désactiver. |
| `particleKey` | `{ enum = "Enums.Particle", valueType = "string" }` | `""` | Effet de particules de l’attaque. Laissez la clé vide pour le désactiver. |

## Notes d’édition

- **Paramètres des traits spéciaux (`special`) :**
  - **Traits activés par simple présence** (`Compete`, `Hard`, `Magic`, `First`, `Flank`, `Blockade`) : stockez `""` — la présence de la clé active le trait.
  - **`Vampire` :** nombre fini positif ou nul.
  - **`Reborn` :** chemin de classe Blueprint non vide.
  - **`FixDmg` :** soit un nombre fini positif ou nul, soit une chaîne d’expression non vide. Seule la forme chaîne substitue les paramètres `{m<attribute>}` (joueur) et `{e<attribute>}` (ennemi) avant `Engine.Eval` ; aucune autre valeur spéciale n’est évaluée.
- **Butins d’ennemis (`drops`) :** chaque clé doit être un chemin de classe Blueprint dont l’acteur dérive de `Source.MapActors.Item`. Son décalage `sf.Vector2i` s’ajoute aux coordonnées de carte de l’ennemi vaincu. L’étiquette de l’acteur créé dérive du chemin de Blueprint et de la cellule cible absolue ; si une étiquette identique existe déjà, ce butin est ignoré avec un avertissement au lieu de créer un doublon suffixé.