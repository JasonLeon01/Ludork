# GlobalFunctions.Save

`GlobalFunctions.Save` fournit des nœuds Blueprint pour sauvegarder l’état du jeu, charger depuis un fichier de sauvegarde et résoudre les chemins de fichiers des emplacements de sauvegarde numérotés.

**Source des métadonnées :** `Scripts/GlobalFunctions/Save_meta.lua`

## Save

### Fonctions et événements

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `SaveGame` | `filePath: string = ""` | — | Sauvegarde l’état actuel du jeu dans `filePath`. |
| `LoadGame` | `filePath: string = ""` | `int` | Branches d’exécution : `Loaded` (`0`), `NotFound` (`1`). Charge une partie sauvegardée depuis `filePath`. |
| `GetSavePath` | `slot: int = 1` | `path: string` | Pure. Résout le chemin du fichier de sauvegarde pour `slot`. |
