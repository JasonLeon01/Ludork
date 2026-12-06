# Special

Définit les métadonnées de présentation (nom affiché, modèle de description et icône) des traits spéciaux des ennemis, dont les paramètres d’exécution sont configurés dans `Enemy.special`.

**Source :** `Data/General/Special.json` · **Événements de membre :** Aucun

## Schéma

| Champ | Type | Valeur par défaut | Description |
|---|---|---|---|
| `name` | `string` | `""` | Nom affiché de ce trait spécial. |
| `desc` | `string` | `""` | Description affichée (peut inclure un paramètre `{value}`). |
| `icon` | `file` | `""` | Chemin logique canonique de l’icône (racine du sélecteur : `/Game/Assets/Icons`). |

## Notes d’édition

Les enregistrements `Special` ne servent qu’à la présentation dans l’UI ; les paramètres des traits résident dans `Enemy.special` (les traits activés par simple présence stockent `""`). Lors de l’affichage de `FixDmg`, le manuel des monstres (Enemy Book) localise les jetons de l’expression avant de substituer `{value}` dans `desc`.