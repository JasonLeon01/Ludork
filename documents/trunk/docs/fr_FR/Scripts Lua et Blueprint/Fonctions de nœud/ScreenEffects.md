# GlobalFunctions.ScreenEffects

`GlobalFunctions.ScreenEffects` fournit des nœuds Blueprint pour déclencher et effacer des flashs d’écran, des teintes de couleur et des tremblements d’écran.

**Source des métadonnées :** `Scripts/GlobalFunctions/ScreenEffects_meta.lua`

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `FlashScreen` | `red: int = 255`, `green: int = 255`, `blue: int = 255`, `alpha: int = 255`, `duration: float = 0.5` | — | Produit un flash d’écran de la couleur RGBA indiquée pendant `duration` secondes. |
| `StopFlashScreen` | — | — | Arrête le flash d’écran actif. |
| `ChangeScreenTone` | `red: int = 0`, `green: int = 0`, `blue: int = 0`, `gray: int = 0`, `duration: float = 0` | — | Fait évoluer progressivement la teinte de couleur et les niveaux de gris (`gray`) de l’écran sur `duration` secondes. |
| `ClearScreenTone` | `duration: float = 0` | — | Efface la teinte de couleur de l’écran sur `duration` secondes. |
| `ScreenShake` | `power: float = 4`, `speed: float = 10`, `duration: float = 0.5` | — | Secoue l’écran avec la puissance, la vitesse et la durée indiquées. |
| `StopScreenShake` | — | — | Arrête le tremblement d’écran actif. |
