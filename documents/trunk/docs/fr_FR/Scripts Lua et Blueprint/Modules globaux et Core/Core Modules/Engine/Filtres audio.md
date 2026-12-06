# Engine : Filtres audio

Cette page documente les enregistrements de filtres de lecture audio (`SoundFilter`, `MusicFilter`) et les paramètres de son automatique des acteurs (`AutoSoundParams`) sous `Engine`. Ces types sont des enregistrements de configuration composés uniquement de propriétés, sans méthode d’instance.

## SoundFilter

Configure la hauteur, le panoramique, le volume, la lecture en boucle et l’atténuation spatiale 3D de la lecture des instances `sf.Sound` lues via `AudioManager` ou `GlobalFunctions.Manager`.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `loop` | `bool` | — | — |
| `offset` | `sf.Time` | — | — |
| `pitch` | `float` | — | — |
| `pan` | `float` | — | — |
| `volume` | `float` | — | — |
| `spatial` | `bool` | — | — |
| `position` | `sf.Vector3f` | — | — |
| `direction` | `sf.Vector3f` | — | — |
| `cone` | `sf.SoundSource.Cone` | — | — |
| `velocity` | `sf.Vector3f` | — | — |
| `dopplerFactor` | `float` | — | — |
| `directionalAttenuationFactor` | `float` | — | — |
| `relativeToListener` | `bool` | — | — |
| `minDistance` | `float` | — | — |
| `maxDistance` | `float` | — | — |
| `minGain` | `float` | — | — |
| `maxGain` | `float` | — | — |
| `attenuation` | `float` | — | — |

## MusicFilter

**Hérite de :** `Engine.SoundFilter`

Étend `SoundFilter` avec une plage temporelle de point de boucle pour la lecture en streaming de `sf.Music`.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `loopPoint` | `sf.Music.TimeSpan` | — | — |

## AutoSoundParams

Configure les valeurs par défaut de lecture spatiale de la propriété `autoSoundParams` d’un `Engine.Actor`.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `volume` | `float` | `100` | — |
| `minDistance` | `float` | `64` | — |
| `attenuation` | `float` | `1` | — |
| `loop` | `bool` | `false` | — |
| `maxDistance` | `float` | `0` | — |