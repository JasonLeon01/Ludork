# Class

Définit les préréglages de classes de joueur, avec leurs métadonnées d’affichage, les noms des emplacements d’équipement disponibles et les objets initialement équipés.

**Source :** `Data/General/Class.json` · **Événements de membre :** Aucun

## Schéma

| Champ | Type | Valeur par défaut | Description |
|---|---|---|---|
| `name` | `string` | `""` | Nom affiché de cette classe. |
| `desc` | `string` | `""` | Description affichée de cette classe. |
| `slot` | `Dict[string, string]` | `{}` | Noms des emplacements d’équipement associés à l’ID de l’équipement initialement porté dans chaque emplacement (une chaîne vide laisse l’emplacement vide). |