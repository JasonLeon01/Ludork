# GlobalFunctions.Dialogue

Les nœuds `GlobalFunctions.Dialogue` du modèle Tour magique affichent les messages et les choix et diffusent les voix sur la carte active.

**Source des métadonnées :** `Scripts/GlobalFunctions/Dialogue_meta.lua`

## Dialogue

### Fonctions et événements

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `ShowMessageByTag` | `name: string`, `message: string`, `refActorTag: string = ""` | `Engine.AsyncOperation` | Latent. Branche : `FinishedDialogue` (`true`). Affiche un message de dialogue positionné par rapport à l’acteur correspondant à `refActorTag`. |
| `ShowMessage` | `name: string`, `message: string`, `actor: Engine.Actor` | `Engine.AsyncOperation` | Latent. Branche : `FinishedDialogue` (`true`). Affiche un message de dialogue positionné par rapport à `actor`. |
| `ShowVoiceMessageByTag` | `name: string`, `message: string`, `voiceFileName: string`, `refActorTag: string = ""` | `Engine.AsyncOperation` | Latent. Branche : `FinishedDialogue` (`true`). Chemin (`voiceFileName`) : `/Game/Assets/Voices`. |
| `ShowVoiceMessage` | `name: string`, `message: string`, `voiceFileName: string`, `refActor: Engine.Actor`, `minDistance: float = 64` | `Engine.AsyncOperation` | Latent. Branche : `FinishedDialogue` (`true`). Chemin (`voiceFileName`) : `/Game/Assets/Voices`. |
| `ShowSelection` | `name: string = ""`, `options: string[] = {}`, `refActorTag: string = ""`, `allowCancel: bool = true` | `Engine.AsyncOperation` | Latent. Branches : `Selected0` (`0`), `Selected1` (`1`), `Selected2` (`2`), `Selected3` (`3`), `Cancelled` (`-1`). |
| `ShowRefSelection` | `name: string = ""`, `options: string[] = {}`, `refActor: Engine.Actor`, `allowCancel: bool = true` | `Engine.AsyncOperation` | Latent. Branches : `Selected0` (`0`), `Selected1` (`1`), `Selected2` (`2`), `Selected3` (`3`), `Cancelled` (`-1`). |

### Attente et résultats en Lua

En Lua, utilisez `asyncio.await` pour attendre ces nœuds. Un message se termine avec `true` à la fin de l’animation de fermeture. Un choix renvoie un indice à partir de zéro, ou `-1` si le joueur annule, ce qui suit la sortie Blueprint `Cancelled`. Un nouveau message ou choix annule le dialogue précédent. La voix s’arrête lorsque le dialogue se termine ou est annulé. Voir [Tâches asynchrones Lua](<../../../Premiers pas/Ludork Lua avancé.md>) et [SceneMap](<../Classes Source/SceneMap.md#opérations-de-script-et-cycle-de-vie>).
