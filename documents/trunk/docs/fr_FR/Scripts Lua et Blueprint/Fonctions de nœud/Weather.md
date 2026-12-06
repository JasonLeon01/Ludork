# GlobalFunctions.Weather

`GlobalFunctions.Weather` fournit des nœuds Blueprint pour activer et effacer les effets météo de la scène.

**Source des métadonnées :** `Scripts/GlobalFunctions/Weather_meta.lua`

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `SetWeather` | `weatherType: Enums.GlobalCore.WeatherType`, `power: int = 40`, `maxCount: int = 80` | — | Active un effet météo. Sélecteur `Enums.GlobalCore.WeatherType`. |
| `ClearWeather` | — | — | Efface l’effet météo actif. |

Le sélecteur affiche `NONE`, `RAIN`, `STORM` et `SNOW` du module généré `Enums.GlobalCore.WeatherType` et enregistre leurs valeurs numériques `0`, `1`, `2` et `3`. Les appelants Lua passent directement la valeur d’énumération :

```lua
local WeatherType = require("Enums.GlobalCore.WeatherType")
local Weather = require("GlobalFunctions.Weather")

Weather.SetWeather(WeatherType.STORM, 30, 50)
```

Le nœud transmet la valeur à `GlobalCore.WeatherController.setWeather` ; les noms et les libellés localisés ne sont pas des arguments du runtime. Le JSON Blueprint enregistre l’exemple ci-dessus sous la forme `[2, 30, 50]`.
