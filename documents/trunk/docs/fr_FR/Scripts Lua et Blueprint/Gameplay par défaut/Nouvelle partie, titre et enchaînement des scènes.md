# Nouvelle partie, titre et enchaînement des scènes

Tous les modèles de jeu passent par `SceneInit` puis par le titre avant d’ouvrir la carte active. Vide démarre sur `Map_01.json` avec un joueur immobile, où `S` ouvre la sauvegarde et `L` le chargement. Pour les commandes supplémentaires, le HUD, les boutiques et les mécanismes d’étage de Tour magique, voir [Tour magique](<../../Modèles de jeu/Tour magique/Vue d’ensemble.md>). Dans [Tir en barrage](<../../Modèles de jeu/Tir en barrage.md#déplacements-et-bonus>), les touches `WASD` commandent les déplacements et `F5` ouvre la sauvegarde.

L’entrée par défaut crée `Source.Scenes.SceneInit` et confie le contrôle à la boucle System native. `SceneInit` prépare les données partagées et les caches avec une barre de chargement, puis passe à l’écran de titre. La fenêtre de commandes du titre s’ajuste à ses options visibles : **Start Game** (nouvelle partie), **Continue** (continuer) et **Config** (configuration) sur les appareils mobiles et [WebGL](<../../Guide de l’éditeur/Exécution, débogage et empaquetage.md#webgl>), plus **Exit Game** (quitter le jeu) sur les plateformes de bureau natives. Ses fenêtres Save/Load et Config se construisent à la première utilisation et sont réutilisées jusqu’à la destruction de la scène de titre.

Les transitions de scène utilisent `GlobalCore.SceneManager`, les gels d’écran et les masques de transition utilisent `GlobalCore.Transition`, et les effets de flash, de secousse et de teinte utilisent `GlobalCore.ScreenEffects`.

## Configurer la nouvelle partie

Démarrer une nouvelle partie crée ou réinitialise l’instance de jeu, charge la carte initiale et les données du joueur, puis entre dans la scène de carte.

- **Joueur et région :** `Data/Configs/System.json` spécifie `startPlayerBlueprint` (relatif à `Data/Blueprints`) et `startRegion`. Les deux ne s’appliquent qu’aux nouvelles parties ; **Continue** restaure la classe du joueur et la région actuelle depuis l’emplacement de sauvegarde.
- **Carte et position initiales :** `startMap` peut cibler une carte ordinaire, un manifeste de monde composite (comme `World_01/_world.json`) ou un enfant de monde placé (comme `World_01/Map_03.json`). `startPos` utilise les coordonnées du monde pour une cible manifeste et les coordonnées locales de l’enfant pour une cible enfant. L’éditeur affiche les trois formes dans une seule arborescence de cartes et stocke le chemin sélectionné.

Voir [Fenêtres, menus, entrées et contrôles](<Fenêtres, menus, entrées et contrôles.md>) pour la création et la réutilisation des fenêtres de carte.

## Entrer dans les cartes et les mondes composites

`GlobalFunctions.Scene.GotoMap` suit les mêmes règles de chemin cible et de coordonnées que `startMap`. Se déplacer vers un autre enfant placé dans le monde actif réutilise sa façade `WorldGameMap` ; les enfants non placés sont des destinations invalides.

### Façade du monde et validation à l’entrée

- **Vue unifiée du monde :** `Scene:getGameMap()` et `Actor:getMap()` exposent une unique façade `GameMap` en coordonnées du monde. Les placements d’enfants fournissent la passabilité, les arêtes Dir4, les matériaux et le terrain ; les cellules non couvertes agissent comme des trous franchissables. Des données d’enfant manquantes ou incohérentes lèvent une erreur.
- **Nom d’affichage du monde :** la façade lit `mapName` depuis le champ obligatoire `worldName` de `_world.json`, afin que les UI comme le HUD du joueur nomment le monde entier plutôt qu’un enfant chargé en streaming. Les cartes enfants conservent leur propre `mapName` pour un chargement autonome.
- **Revalidation :** à l’entrée, le runtime revalide le répertoire de monde plat, le nom de fichier exact `_world.json`, le `worldName` obligatoire, les fichiers JSON d’enfants directs, les placements et l’ordre des calques. Les fichiers ordinaires non JSON sans rapport sont ignorés, et des données invalides font échouer le chargement.

### Streaming, simulation et transitions

- Le [suivi automatique de la caméra](<../Modules globaux et Core/Core Modules/GlobalCore/Caméra et focus.md#camera>) tient compte de toutes les cartes enfants placées, même avant la fin de leur chargement.
- **Cycle de vie des enfants :** les enfants chargés en streaming progressent à travers `Unloaded`, `Reading`, `Prepared`, `Active` et `Dormant`. Le streaming donne la priorité au voisinage de la caméra, annule les lectures obsolètes et prépare les tilesets et les AutoTiles via les [requêtes de ressources asynchrones du constructeur de régions](<../Modules globaux et Core/Global APIs/GameMap.md#données-de-carte-et-constructeurs-de-région>).
- **Simulation et préparation :** seuls les acteurs `Active` simulent (y compris les acteurs `Active` hors de la vue de la caméra, qui simulent sans être rendus). Tant que tous les placements visibles et les chunks de tuiles ne sont pas prêts, la caméra conserve sa dernière image complète et le déplacement avec collision ne peut pas entrer dans la région non préparée. Les [requêtes sur les instances de sprites](<../Modules globaux et Core/Core Modules/GlobalCore/Carte et brouillard.md#requêtes-sur-les-instances-de-sprites>) suivent l’état d’activation de l’hôte sans réveiller les régions en sommeil.
- **Transitions d’entrée :** lorsque les transitions sont activées, l’entrée dans le monde gèle l’image sortante jusqu’à ce que le viewport cible et ses acteurs, lumières et chunks de tuiles requis soient prêts ; les erreurs de données requises se propagent avant la libération du gel. Définir `blockTransition = true` saute le masque de transition tout en conservant la barrière de préparation. Le streaming environnant s’exécute de façon asynchrone.
- **Données de transfert d’étage :** dans [Tour magique](<../../Modèles de jeu/Tour magique/Configuration de gameplay et sauvegardes.md#services-de-données-et-variables-de-tour-magique>), `RegionDict` ne définit que l’ordre des transferts d’étage ; il ne décrit ni l’organisation ni le streaming des mondes composites.

### Assemblage de carte et état persistant

`Source.SceneComponents.MapBuilder` possède l’assemblage des cartes du projet et fournit la fabrique de régions du monde, tandis que les types de données de carte partagés et l’interface `Global.WorldGameMap.RegionBuildState` appartiennent à `Global` (voir [Données de carte et constructeurs de régions](<../Modules globaux et Core/Global APIs/GameMap.md#données-de-carte-et-constructeurs-de-région>)).

`MapBuilder:loadMapData(mapPath, currentMap, conversion?)` résout le nom du fichier, valide les données et renvoie le chemin résolu ainsi que la carte normalisée. Le paramètre facultatif `FileBatchDataConversion` doit provenir d’une lecture complète de ce fichier avec `parseData = true` ; le constructeur le consomme une seule fois au lieu de relire le fichier. Sur les plateformes natives, la Tour magique lance la lecture d’un étage non préparé dès l’acceptation d’une demande d’escalier, en parallèle du dessin de l’image de départ.

`MapBuilder.CreateActorBatch(data)` renvoie une fonction d’étape qui construit les acteurs détachés dans l’ordre des calques et des placements. Passez une échéance absolue mesurée avec `perfCounter()` pour répartir le travail sur plusieurs images : la fonction renvoie `nil` tant qu’il reste des placements à traiter, puis renvoie les acteurs regroupés par calque une fois terminé (sans échéance, tout s’achève en un appel). Les constructeurs s’exécutent pendant le lot, tandis que les événements de création et le rattachement des composants attendent l’inscription sur la carte.

En WebGL, lors d’une téléportation vers une autre carte ordinaire, le moteur prépare le terrain et les acteurs sur plusieurs images avant de les rattacher à la carte. La scène conserve l’image de départ jusqu’à la fin de la préparation. Une annulation de la téléportation libère les objets préparés.

Le chargement des cartes ordinaires appelle `MapBuilder:applyPersistentState(gameMap, inst, mapFile)` (les aperçus de passabilité des étages adjacents de Tour magique réutilisent le même assistant). Il restaure, dans cet ordre, les modifications de terrain, les acteurs ajoutés, les positions enregistrées et les retraits d’acteurs détruits, sans invoquer l’`onCreate` des acteurs ; la scène en cours d’exécution démarre les acteurs survivants après avoir lié sa carte et son joueur. Pour chaque calque de terrain concerné, les tuiles statiques, les AutoTiles et les cellules effacées sauvegardés s’appliquent ensemble avant la mise à jour de la passabilité. Voir [SceneMap de base](<../Classes Source/SceneMap.md>) et [SceneMap de Tour magique](<../../Modèles de jeu/Tour magique/Classes Source/SceneMap.md#scene>) pour la propriété de la scène et des composants.

## Configurer Continue

Lors de la première construction de la fenêtre de commandes du titre, elle vérifie `Engine.getSavePath()` :

- Si le répertoire contient une entrée directe quelconque (même un fichier ou un sous-répertoire sans rapport), **Continue** (`index = 1`) est présélectionné.
- Si le répertoire est absent ou vide, **Start Game** (`index = 0`) est présélectionné.

Cette vérification n’analyse pas les fichiers de sauvegarde et ne filtre pas par format. Les actualisations de locale et le retour depuis Config ou Save/Load préservent la sélection active ; construire une nouvelle fenêtre de titre vérifie le répertoire à nouveau.

**Continue** lit la sauvegarde en clair ou chiffrée choisie lors de la compilation via `GetSavePath(slot)`, restaure l’état du jeu et ouvre la scène sauvegardée. Les sauvegardes manquantes, mal formées ou non prises en charge suivent le chemin explicite « introuvable » ou d’erreur, au lieu de construire un état partiel.

## Préserver les transitions de scène

Changez de scène via les API System et Scene documentées. Le runtime C++ planifie les changements de scène entre les mises à jour, afin que les ticks actifs ne soient jamais démontés en milieu d’image, et les fenêtres sortantes et les ressources temporaires se libèrent proprement via le cycle de vie de la scène.

## Personnaliser le titre

Modifiez la scène Lua du titre, la composition des fenêtres et les ressources JSON pour les adapter à votre projet, en gardant toutes les clés de texte alignées sur le [Processus de localisation du jeu](<../../Développement et installation d’extensions/Extensions officielles/Processus de localisation du jeu.md>).

> **Remarque :** le Gameplay par défaut n’impose ni politique universelle de mise à niveau des sauvegardes ni disposition du titre. Définissez les versions de sauvegarde prises en charge, la présentation et les messages de récupération d’erreur pour votre publication.

## h5mota

Dans les compilations WebGL empaquetées avec h5mota activé, les scènes de carte par défaut signalent automatiquement une nouvelle partie à la première entrée, reprennent le suivi du temps de jeu au chargement d’une sauvegarde et délèguent [GameClear](<../Fonctions de nœud/Scene.md#scene>) à `Source.GameClear.Run()`. Consultez [Intégration de l’API h5mota](<../../Guide de l’éditeur/Intégration de l’API h5mota.md#api-runtime-lua-et-séquences-personnalisées>) pour `Global.H5Mota`, la configuration des difficultés, la persistance du temps de jeu et les séquences de victoire personnalisées.
