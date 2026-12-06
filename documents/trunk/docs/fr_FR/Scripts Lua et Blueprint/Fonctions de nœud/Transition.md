# GlobalFunctions.Transition

`GlobalFunctions.Transition` fournit des nœuds Blueprint latents pour capturer l’image sortante et jouer une transition d’écran. Les deux fonctions renvoient un `Engine.AsyncOperation` et se terminent avec `true` : le gel attend la capture de l’image sortante (`Frozen`), et la transition attend la soumission de son image finale (`Finished`). Voir [GlobalCore.Transition](<../Modules globaux et Core/Core Modules/GlobalCore/Scènes et système.md#transition>) pour le remplacement et l’annulation.

**Source des métadonnées :** `Scripts/GlobalFunctions/Transition_meta.lua`

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `FreezeTransitionBackground` | — | `Engine.AsyncOperation` | Latent. Branche : `Frozen` (`true`). Capture l’image sortante comme arrière-plan de la transition. |
| `RequestTransition` | `transitionName: string = ""`, `transitionTime: float = 1` | `Engine.AsyncOperation` | Latent. Branche : `Finished` (`true`). Chemin (`transitionName`) : `/Game/Assets/Transitions`. |
