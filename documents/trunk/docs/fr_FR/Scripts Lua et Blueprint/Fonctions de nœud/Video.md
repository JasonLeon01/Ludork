# GlobalFunctions.Video

Le nœud `PlayVideo` attend la fin de la lecture ou que le joueur passe la vidéo avant de poursuivre sa branche d’exécution. Voir [lecture vidéo et entrées](<../Gameplay par défaut/Ressources, audio, vidéo et effets.md#vidéo>).

**Source des métadonnées :** `Scripts/GlobalFunctions/Video_meta.lua`

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `PlayVideo` | `videoFileName: string`, `mute: bool = false`, `skipable: bool = true`, `subtitleFileName: string = ""` | — | Lit un fichier vidéo. Chemin (`videoFileName`) : `/Game/Assets/Videos`. Chemin (`subtitleFileName`) : `Data/Subtitles` (racine `Data`, filtre `*.json`). |

`subtitleFileName` est un chemin `Data/Subtitles/...json` facultatif relatif au projet ; omettez-le ou passez `""` pour une lecture vidéo sans sous-titres. Voir [Sous-titres de vidéo](<../../Guide de l’éditeur/Sous-titres de vidéo.md>) pour le format, le choix de la langue et l’édition.
