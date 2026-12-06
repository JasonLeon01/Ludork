# GlobalFunctions.Audio

`GlobalFunctions.Audio` fournit des nœuds Blueprint pour la lecture de sons et de musiques, les effets audio par canal et la configuration des filtres. `SoundFilter` et `MusicFilter` contiennent les filtres partagés modifiés par `EditSoundFilter` et `EditMusicFilter` ; la lecture ne les applique que lorsque `applyFilter` vaut `true`.

**Source des métadonnées :** `Scripts/GlobalFunctions/Audio_meta.lua`

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `EditSoundFilter` | `attr: string`, `value: any` | — | Définit un champ du `SoundFilter` partagé. Liste déroulante `attr` : attributs de filtre sonore (listés ci-dessous). |
| `EditMusicFilter` | `attr: string`, `value: any` | — | Définit un champ du `MusicFilter` partagé. Liste déroulante `attr` : attributs de filtre musical (listés ci-dessous). |
| `SetEffect` | `audioType: string`, `effect: string` | — | Applique un préréglage d’effet à un canal audio. Liste déroulante `audioType` : `Sound`, `Voice`, `Music`. Liste déroulante `effect` : `nil`, `Echo`, `Distortion`, `Underwater`, `BehindWall`. |
| `PlaySound` | `soundFileName: string`, `applyFilter: bool = false` | — | Joue un effet sonore en appliquant `SoundFilter` lorsque `applyFilter` vaut `true`. Chemin (`soundFileName`) : `/Game/Assets/Sounds`. |
| `PlayMusic` | `musicFileName: string`, `applyFilter: bool = false` | — | Joue une musique de fond sur la scène active en appliquant `MusicFilter` lorsque `applyFilter` vaut `true`. Chemin (`musicFileName`) : `/Game/Assets/Musics`. |
| `SetBgmFilter` | `attr: string`, `value: any` | — | Met à jour une propriété de filtre du BGM de la `SceneMap` active. Liste déroulante `attr` : attributs de filtre musical (listés ci-dessous). |
| `SetBgsFilter` | `attr: string`, `value: any` | — | Met à jour une propriété de filtre du BGS de la `SceneMap` active. Liste déroulante `attr` : attributs de filtre sonore (listés ci-dessous). |

Clés de la liste déroulante `attr` des filtres :

- **Filtres de son et BGS** (`EditSoundFilter`, `SetBgsFilter`) : `loop`, `offset`, `pitch`, `pan`, `volume`, `spatial`, `position`, `direction`, `cone`, `velocity`, `dopplerFactor`, `directionalAttenuationFactor`, `relativeToListener`, `minDistance`, `maxDistance`, `minGain`, `maxGain`, `attenuation`.
- **Filtres de musique et BGM** (`EditMusicFilter`, `SetBgmFilter`) : toutes les clés de filtre sonore ci-dessus, plus `loopPoint`.
