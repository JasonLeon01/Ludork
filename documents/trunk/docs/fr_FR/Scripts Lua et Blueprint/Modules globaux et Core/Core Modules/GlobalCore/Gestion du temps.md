# GlobalCore : Gestion du temps

Cette page documente les entrées de minuteur de scène (`TimerEntry`) et le service statique d’horloge globale et d’échelle du temps (`TimeManager`). Les tables de méthodes d’instance omettent le receveur implicite `self`, exposé comme première broche cible Blueprint ; les méthodes statiques ne prennent pas de receveur.

## TimerEntry

Représente un minuteur de scène planifié. `isReady()` indique que le minuteur est échu ou a été annulé, et non que son callback est terminé ; `cancel()` annule l’opération associée et empêche son callback d’échéance. Pour attendre l’achèvement, utilisez l’`Engine.AsyncOperation` renvoyée par [SceneBase.addTimer](<Scènes et système.md#minuteurs-de-scène>).

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `time` | `float` | — | — |
| `params` | `any[]` | — | — |
| `blocking` | `bool` | — | — |

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `task` | — | — | Callback invoqué à l’échéance. |
| `isReady` | — | `bool` | — |
| `isCancelled` | — | `bool` | Pure. |
| `cancel` | — | — | — |

## TimeManager

Service statique de mise à l’échelle du temps. `getDeltaTime()` renvoie le delta de l’image avec la vitesse de lecture actuelle appliquée.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getCurrentTime` | — | `sf.Time` | Statique. |
| `getDeltaTime` | — | `sf.Time` | Statique. |
| `getSpeed` | — | `float` | Statique. |
| `setSpeed` | `speed: float` | — | Statique. |