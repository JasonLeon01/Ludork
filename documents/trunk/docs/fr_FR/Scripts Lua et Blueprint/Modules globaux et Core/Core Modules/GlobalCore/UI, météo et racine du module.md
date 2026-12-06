# GlobalCore : UI, météo et racine du module

Cette page documente le `UIManager` de scène, les types de météo et `WeatherController`, ainsi que la racine du module `GlobalCore`. Les tables de méthodes d’instance omettent le receveur implicite `self`, exposé comme première broche cible Blueprint ; les méthodes statiques ne prennent pas de receveur.

## UIManager

Gère les racines UI actives et la navigation du focus pour une scène.

### Ordre d’empilement et de mise à jour

`UIManager` effectue le rendu et les mises à jour tardives par ordre croissant de `Canvas.zOrder`, et exécute la logique et les mises à jour fixes en ordre inverse, afin que les UI au premier plan consomment les entrées en premier. À z-order égal, l’UI chargée le plus récemment passe devant.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getFocusManager` | — | `GlobalCore.FocusManager` | Pure. |
| `setFocusNavigationEnabled` | `enabled: bool` | — | — |
| `registerFocusGroup` | `group: GlobalCore.FocusGroup` | — | — |
| `loadUI` | `ui: Engine.ControlBase` | — | Exécution (`default`). |
| `getUIs` | — | `uis: Engine.ControlBase[]` | Pure. |
| `removeUI` | `ui: Engine.ControlBase` | — | Exécution (`default`). |

## WeatherType

`GlobalCore.WeatherType` définit les modes de surcouche météo exportés à l’identique par le module de données pures `Enums.GlobalCore.WeatherType` :

| Constante | Valeur |
|---|---|
| `NONE` | `0` |
| `RAIN` | `1` |
| `STORM` | `2` |
| `SNOW` | `3` |

Les signatures Lua utilisent `GlobalCore.WeatherType`. Les entrées et sorties Blueprint déclarent `{ enum = "Enums.GlobalCore.WeatherType" }`, en affichant les noms de clés tout en stockant les entiers sous-jacents.

## WeatherController

Contrôleur statique des surcouches météo au premier plan de l’écran.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `setWeather` | `weatherType: GlobalCore.WeatherType`, `power: float`, `maxCount: int` | — | Statique. |
| `clearWeather` | — | — | Statique. |
| `update` | `deltaTime: float` | — | Statique. |
| `drawShaderOverlay` | `camera: GlobalCore.Camera` | — | Statique. |
| `getWeatherType` | — | `GlobalCore.WeatherType` | Statique. Pure. |

## GlobalCore

`GlobalCore.playVideo(path, mute?, skipable?, subtitlePath?)` est une fonction de module réservée à Lua (`metadata = false`) qui lit une vidéo locale et rend la main une fois la lecture terminée ou sautée par le joueur. Par défaut, l’audio est activé (`mute = false`), le saut est autorisé (`skipable = true`), et omettre `subtitlePath` (ou passer `""`) lit la vidéo sans sous-titres. Voir [Vidéo](<../../../Gameplay par défaut/Ressources, audio, vidéo et effets.md#vidéo>) pour la sémantique de la lecture, des entrées de saut et des sous-titres, et [Video.PlayVideo](<../../../Fonctions de nœud/Video.md>) pour le nœud Blueprint et les contraintes de chemin.

### Propriétés

Aucune propriété modifiable n’est déclarée. `WeatherType` est une table d’énumération Lua plutôt qu’une propriété Blueprint.