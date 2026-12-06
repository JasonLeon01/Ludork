# Equip

Définit les objets équipables, l’emplacement `Class` occupé par chaque objet, ses bonus d’attributs passifs et les graphes de capacité facultatifs d’équipement et de déséquipement.

**Source :** `Data/General/Equip.json` · **Événements de membre :** `onEquip`, `onUnequip`

## Schéma

| Champ | Type | Valeur par défaut | Description |
|---|---|---|---|
| `name` | `string` | `""` | Nom affiché de cet équipement. |
| `desc` | `string` | `""` | Description affichée de cet équipement. |
| `icon` | `file` | `""` | Chemin logique canonique de l’icône (racine du sélecteur : `/Game/Assets/Icons`). |
| `slot` | `string` | `""` | Clé de l’emplacement `Class` occupé par cet équipement. |
| `attrPlus` | `Dict[string, int]` | `{}` | Noms d’attributs associés aux modificateurs entiers appliqués tant que l’objet est équipé. |