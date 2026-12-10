# Vue d’ensemble des fonctions de nœud

Ce chapitre répertorie les bibliothèques de nœuds Blueprint Lua sous `Scripts/GlobalFunctions/`, avec leurs entrées, leurs sorties, leur sémantique d’exécution et leurs métadonnées d’éditeur. Le modèle Tour magique ajoute les bibliothèques `Dialogue`, `Gameplay`, `Mota`, `Movement` et `Player`.

## Modules

| Module | Responsabilité | Page |
|---|---|---|
| `GlobalFunctions.Container` | Structures de boucle et opérations sur les dictionnaires et les listes disponibles sous forme de nœuds Blueprint. | [Container.md](<Container.md>) |
| `GlobalFunctions.Dialogue` | Messages, voix et choix. | [Dialogue.md](<Dialogue.md>) |
| `GlobalFunctions.GameMap` | Nœuds de recherche d’acteurs. | [GameMap.md](<GameMap.md>) |
| `GlobalFunctions.Math` | Nœuds scalaires, vectoriels, de rectangle, d’angle, aléatoires et d’opérateur. | [Math.md](<Math.md>) |
| `GlobalFunctions.Mota` | Nœuds de manuel des monstres, de région et de transport entre étages. | [Mota.md](<Mota.md>) |
| `GlobalFunctions.Movement` | Nœuds qui activent ou désactivent le déplacement, attribuent une route de déplacement et lancent la recherche de chemin automatique. | [Movement.md](<Movement.md>) |
| `GlobalFunctions.Player` | Nœuds qui lisent et modifient l’état, l’inventaire et l’équipement du joueur. | [Player.md](<Player.md>) |
| `GlobalFunctions.Save` | Nœuds de sauvegarde, de chargement et de chemin de sauvegarde. | [Save.md](<Save.md>) |
| `GlobalFunctions.Scene` | Transferts de carte, minuteries, caméras, terrain et enregistrements des acteurs. | [Scene.md](<Scene.md>) |
| `GlobalFunctions.Gameplay` | Nœuds qui lisent un contexte d’événement de gameplay et appliquent des attributs, des états et des événements. | [Gameplay.md](<Gameplay.md>) |
| `GlobalFunctions.String` | Nœuds de conversion, de recherche, de casse et de sous-chaîne pour les valeurs de chaîne. | [String.md](<String.md>) |
| `GlobalFunctions.Audio` | Nœuds modifiant les `SoundFilter` et `MusicFilter` partagés et lisant de l’audio ; la lecture n’applique les filtres que lorsque `applyFilter` vaut `true`. | [Audio.md](<Audio.md>) |
| `GlobalFunctions.Utils` | Nœuds généraux de contrôle de flux, de variables locales et de jeu, d’attributs, d’aide à l’animation, de bus d’événements et de fonctions courantes. | [Utils.md](<Utils.md>) |
| `GlobalFunctions.Video` | Le nœud `PlayVideo` ; ses arguments `mute`, `skipable` et `subtitleFileName` sont facultatifs. | [Video.md](<Video.md>) |
| `GlobalFunctions.Weather` | Les nœuds `SetWeather` et `ClearWeather` ; le sélecteur affiche `NONE`, `RAIN`, `STORM` ou `SNOW` et enregistre sa valeur `Enums.GlobalCore.WeatherType`. | [Weather.md](<Weather.md>) |
| `GlobalFunctions.ScreenEffects` | Nœuds de flash, de teinte et de tremblement d’écran, associés à des nœuds d’arrêt ou d’effacement. | [ScreenEffects.md](<ScreenEffects.md>) |
| `GlobalFunctions.Transition` | Nœuds de gel et d’attente de transition renvoyant un `Engine.AsyncOperation`, partagé par l’exécution Blueprint et `asyncio.await` en Lua. | [Transition.md](<Transition.md>) |

## Rechercher un nœud

Choisissez un module selon son rôle ci-dessus, puis recherchez l’identifiant du nœud. Par exemple, le nœud `+` est `Math.ADD`.

Les tables de fonctions de ces pages utilisent quatre colonnes :

- **`Fonction`** — l’identifiant de métadonnées de la fonction de nœud Blueprint.
- **`Paramètres`** — broches d’entrée ordonnées sous la forme `name: type`, suivies de `= value` lorsque les métadonnées déclarent une valeur par défaut, ou `—` lorsque le nœud ne prend aucun paramètre.
- **`Retour`** — broches de sortie sous la forme `name: type` (ou `type` seul pour les valeurs de retour non nommées), ou `—` lorsque le nœud ne produit aucune sortie de données.
- **`Notes`** — indicateurs d’exécution (`Pure.`, `Latent.`, `Loop.`), branches d’exécution nommées, métadonnées d’éditeur (listes déroulantes, sélecteurs de chemin, sélecteurs, noms affichés) et résumés de comportement. Les nœuds ni purs, ni latents, ni en boucle utilisent une sortie d’exécution par défaut unique, sauf si des branches sont listées. Voir [Déclarations d’exécution](<../Scripts Blueprint/Schéma des métadonnées et décorateurs.md#déclarations-dexécution>) pour les règles d’exécution.

## Relation avec l’API Lua GlobalFunctions

La racine native `GlobalFunctions` expose des API Lua dans `Components`, `Manager`, `NodeGraph` et `UI` ; ses métadonnées vides ne déclarent aucun nœud Blueprint. Voir [API Lua GlobalFunctions](<../Modules globaux et Core/Core Modules/GlobalFunctions.md>).

Les bibliothèques de nœuds présentées ici se chargent séparément, par exemple `require("GlobalFunctions.Math")`, et ne sont pas membres de cette table racine. Leurs règles de chargement et de dépendance sont décrites dans [Runtime Lua et modules](<../Runtime Lua et modules.md#entrée-et-ordre-des-modules>).
