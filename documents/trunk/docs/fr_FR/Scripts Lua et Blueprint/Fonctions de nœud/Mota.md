# GlobalFunctions.Mota

`GlobalFunctions.Mota` fournit des nœuds Blueprint pour ouvrir le manuel des monstres et le téléporteur d’étage, gérer la région active et effectuer des téléportations directes entre étages ou par symétrie centrale.

**Source des métadonnées :** `Scripts/GlobalFunctions/Mota_meta.lua`

## Mota

### Fonctions et événements

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `OpenMonsterBook` | — | — | Ouvre la fenêtre du manuel des monstres sur la `SceneMap` active. |
| `OpenFloorTeleporter` | — | — | Ouvre la fenêtre du téléporteur d’étage sur la `SceneMap` active. |
| `GetCurrentRegion` | — | `region: string` | Pure. Renvoie l’identifiant de la région active. |
| `SetCurrentRegion` | `region: string` | — | Définit l’identifiant de la région active sur la `GameInstance` actuelle. |
| `CenterSymmetricTeleport` | — | `int` | Branches d’exécution : `Success` (`0`), `Failed` (`1`). Tente une téléportation par symétrie centrale sur la carte actuelle. |
| `GoUpstairsSamePos` | — | `int` | Branches d’exécution : `Success` (`0`), `Failed` (`1`). Téléporte d’un étage vers le haut sur la même tuile de la carte. |
| `GoDownstairsSamePos` | — | `int` | Branches d’exécution : `Success` (`0`), `Failed` (`1`). Téléporte d’un étage vers le bas sur la même tuile de la carte. |
