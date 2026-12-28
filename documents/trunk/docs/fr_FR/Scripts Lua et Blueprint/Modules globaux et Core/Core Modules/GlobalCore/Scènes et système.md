# GlobalCore : Scènes et système

Cette page documente le cycle de vie de `SceneBase` et son API de minuteurs, ainsi que les services runtime statiques de `GlobalCore` : `System`, `Display`, `Graphics`, `ScreenEffects`, `Transition`, `SceneManager` et `RuntimeDiagnostics`. Les tables de méthodes de `SceneBase` omettent le receveur implicite `self`, exposé comme première broche cible Blueprint ; tous les services runtime présentés après `SceneBase` sont des types statiques dont les méthodes ne prennent pas de receveur.

## SceneBase

Classe de base des scènes de gameplay, qui gère les callbacks par image, les gestionnaires UI, les animations et les minuteurs.

- **Modèle de threads :** sur toutes les plateformes natives, le thread de jeu exécute chaque image de scène de façon synchrone, dans l’ordre : `onInput` (lorsque la scène accepte les entrées), `onTick`, les étapes `onFixedTick` échues, les mises à jour UI, le dessin et la présentation de la scène, puis `onLateTick` après le retour de la présentation. WebGL exécute la même séquence sur le thread principal du navigateur.
- **Fermeture de la fenêtre :** fermer la fenêtre pendant le traitement du runtime ou des entrées (y compris depuis un callback d’entrée ou UI) met fin à l’image actuelle avant toute autre mise à jour UI, simulation d’Emitter ou rendu, arrête la logique de la scène et exécute `onQuit` via le cycle de vie normal de sortie de scène.
- **Suspension sur mobile :** Android, iOS et HarmonyOS se suspendent lorsque la fenêtre perd le focus, mettant en pause les mises à jour de scène et UI, le rendu, les callbacks du runtime et les minuteurs de scène tandis que le traitement des événements système continue. La reprise dans le même processus préserve la scène et l’état Lua et réinitialise les horloges d’image et de mise à jour fixe, de sorte que la première image reprise n’a aucun temps de gameplay écoulé. La fermeture suit le cycle de vie normal de sortie.
- **Focus sur WebGL :** les scènes, le rendu et les minuteurs continuent tant que le navigateur planifie la page, même lorsque le canvas n’a pas le focus ou que la page est masquée. La perte de focus libère les entrées maintenues, et `onInput` est ignoré tant que le canvas n’a pas le focus. Le navigateur peut ralentir ou geler les onglets en arrière-plan ; comme les changements de focus ne réinitialisent pas l’horloge, un long intervalle peut faire expirer plusieurs minuteurs simultanément et étaler le rattrapage des mises à jour fixes sur plusieurs images.

### Minuteurs de scène

`scene:addTimer(interval, task, params, blocking)` renvoie une `Engine.AsyncOperation`. À l’échéance, elle exécute `task` avant de se terminer avec `true` et de reprendre la branche Blueprint `TimeUp`.

Si le callback lève une erreur d’exécution Lua, le moteur journalise la trace de pile Lua, annule l’opération et libère son blocage des entrées ; les appelants en attente suivent les [règles d’annulation des opérations](<../Engine/Événements et racine du module.md#asyncoperation>), et les autres minuteurs échus dans la même mise à jour continuent.

`scene:cancelTimers()`, réservée à Lua, annule les minuteurs non terminés et efface leurs blocages des entrées. L’appeler depuis un callback de minuteur annule aussi l’opération actuelle et saute les callbacks restants. La sortie ou la destruction de la scène annule automatiquement les minuteurs.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getUIManager` | — | `GlobalCore.UIManager` | Pure. |
| `addTimer` | `interval: float = nil`, `task: function = nil`, `params: any[] = {}`, `blocking: bool = false` | `Engine.AsyncOperation` | Latent. Branche : `TimeUp` (`true`). |
| `isInputBlocked` | — | `blocked: bool` | Pure. |
| `addAnim` | `anim: GlobalCore.Animation` | — | Exécution (`default`). |
| `getAnims` | — | `anims: GlobalCore.Animation[]` | Pure. |
| `removeAnim` | `anim: GlobalCore.Animation` | — | Exécution (`default`). |
| `clearAnims` | — | — | Exécution (`default`). |
| `addCommonTip` | `text: string` | — | Exécution (`default`). |
| `onEnter` | — | — | — |
| `onQuit` | — | — | — |
| `onCreate` | — | — | — |
| `onInput` | — | — | — |
| `onTick` | `deltaTime: float` | — | — |
| `onLateTick` | `deltaTime: float` | — | — |
| `onFixedTick` | `fixedDelta: float` | — | — |
| `onDestroy` | — | — | — |

Tous les services runtime ci-dessous sont des types statiques de `GlobalCore`. La [configuration du jeu](<../../../Gameplay par défaut/Données d’exécution, configuration et sauvegardes.md#configuration>) utilise les mêmes clés et valeurs par défaut sur toutes les plateformes ; chaque service possède ses valeurs et son comportement d’application et d’enregistrement.

## System

`GlobalCore.System` possède le démarrage de la configuration, la boucle principale, le cycle de vie du runtime et les paramètres de langue. `System.run()` entre dans la boucle depuis Lua et est exclue des métadonnées Blueprint.

Les paramètres de `System`, `Display`, `Graphics` et `AudioManager` partagent un seul fichier de configuration. Les setters mettent à jour immédiatement la valeur active du runtime et mettent un enregistrement en file, tandis que les méthodes `save*` ne mettent à jour que la configuration en mémoire pour le prochain lancement. Après 250 ms sans nouvelle modification, le runtime écrit ensemble les derniers paramètres et remplace atomiquement le fichier INI ou le plist macOS (y compris la synchronisation IndexedDB sur WebGL). L’arrêt normal et la réinitialisation de la configuration purgent les modifications en attente ; une sortie brutale peut perdre les mises à jour non écrites. Les échecs d’écriture journalisent le chemin du fichier et retentent à la modification suivante ou au vidage final (la réinitialisation propage un échec de vidage).

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `init` | `data: ludork::standard::ConfigParser`, `dataFilePath: string` | — | Statique. |
| `getLanguage` | — | `string` | Statique. |
| `setLanguage` | `value: string` | — | Statique. |
| `saveLanguage` | `value: string` | — | Statique. |
| `isDebugMode` | — | `bool` | Statique. Pure. |
| `exit` | — | — | Statique. |

## Display

`GlobalCore.Display` possède la fenêtre, la taille logique, l’échelle d’affichage, la méthode d’entrée et les paramètres de présentation. `Display.initializeDisplay(title, gameSize, iconPath, cursorPath)` prépare l’affichage depuis Lua et est exclue des métadonnées Blueprint.

### Sémantique de l’échelle d’affichage

- **Échelle configurée et échelle effective :** `getConfiguredScale()` renvoie la préférence configurée (y compris `0` pour Plein écran, la valeur par défaut). `getScale()` renvoie l’échelle effective positive utilisée par le rendu et les entrées après application de la Limite de rendu. Les valeurs non finies ou négatives se normalisent à `1`.
- **Méthodes d’application et d’enregistrement :** `setScale` applique et enregistre la valeur ; `applyScale` ne fait que l’appliquer ; `saveScale` ne fait que l’enregistrer.
- **Fenêtres de bureau :** sur bureau, `0` sélectionne le plein écran sans bordure sans changer le mode d’affichage, tandis que les valeurs positives définissent une taille de fenêtre autonome fixe (le redimensionnement par glissement des bords est désactivé), avec des bandes noires centrées préservant le rapport d’aspect si nécessaire.
- **Échelle de backing macOS :** l’échelle de fenêtre configurée se mesure en points clients Cocoa, tandis que l’échelle de rendu effective renvoyée par `getScale()` et `Engine.GetScale()` dérive des pixels dessinables réels (y compris l’échelle de backing Retina), plafonnée par la Limite de rendu. Les changements d’échelle de backing reconstruisent les cibles de rendu et actualisent le texte sans redimensionner la fenêtre logique.
- **Configurabilité (`isDisplayScaleConfigurable()`) :** renvoie `true` pour les fenêtres de bureau autonomes (y compris les HarmonyOS 2-en-1) et les tablettes HarmonyOS en mode fenêtre libre, et `false` pour les hôtes intégrés, les appareils mobiles ordinaires et WebGL.
- **WebGL :** le CSS de la page et le rapport de pixels physiques du navigateur (DPR) contrôlent la taille du canvas ; l’échelle configurée (y compris `0`) ne redimensionne jamais le canvas et ne demande pas le plein écran, tandis que la Limite de rendu plafonne la résolution de rendu interne.
- **HarmonyOS 2-en-1 et tablettes en fenêtre libre :** les HarmonyOS 2-en-1 suivent le protocole de bureau (`0` par défaut). Sur les téléphones et tablettes HarmonyOS, l’hôte ArkTS écoute `freeWindowModeChange` et réapplique l’échelle configurée lorsque le mode fenêtre libre s’active ou revient au premier plan : les valeurs positives demandent une zone client de `round(gameSize * scale)` pixels (en ajoutant les décorations pour la taille externe du Stage), `0` demande la maximisation ou le plein écran, le redimensionnement par glissement reste désactivé, et le rendu ajoute des bandes noires centrées si des limites système s’appliquent.
- **Échelle fenêtrée maximale (`getMaximumWindowedScale(gameSize)`) :** renvoie la plus grande échelle tenant dans les dimensions de fenêtre disponibles — la zone de travail décorée de la fenêtre actuelle (ou l’affichage principal en l’absence de fenêtre) sur bureau et HarmonyOS 2-en-1, ou un maximum fourni par l’hôte sur les hôtes mobiles configurables (actualisé lorsque le mode fenêtre libre de HarmonyOS est activé ou repris). Renvoie `nil` pour les hôtes intégrés, les hôtes mobiles non configurables, des dimensions logiques nulles ou des tailles disponibles inconnues.

### Sémantique de l’anticrénelage

Le niveau d’anticrénelage par multiéchantillonnage (MSAA) demandé vaut `8` par défaut ; toute valeur invalide retombe sur la valeur par défaut de SFML. `setAntiAliasingLevel` enregistre la valeur sans recréer le contexte actuel, et les plateformes natives négocient un niveau pris en charge à la prochaine initialisation de l’affichage.

Le canevas principal WebGL désactive le MSAA, le tampon de profondeur et le tampon de pochoir ; les cibles de rendu hors écran conservent leurs propres réglages.

### Sémantique de la fréquence d’images

`getFrameRate()` renvoie la cible configurée (`60` par défaut). `setFrameRate` applique et enregistre la valeur ; `saveFrameRate` ne fait que l’enregistrer. Le mode Illimité (`0`) supprime le plafond logiciel, bien que la synchronisation verticale puisse encore limiter la présentation.

Lorsque la synchronisation verticale est activée sur une page visible, WebGL cadence les images via `requestAnimationFrame` sur ordinateur comme sur appareil tactile, en visant la cible configurée dans la limite de la fréquence de rafraîchissement du navigateur. À 144 Hz, une cible de 60 images/s espace généralement les images de deux ou trois intervalles de rafraîchissement. Si une image lente couvre plusieurs intervalles planifiés, le jeu reprend au rafraîchissement courant sans présenter d’images supplémentaires de rattrapage. Les navigateurs peuvent ralentir les pages masquées. Lorsque la synchronisation verticale est désactivée, WebGL applique un plafond logiciel pour les cibles positives.

Sur les écrans mobiles natifs, la synchronisation verticale régit seule la cadence de présentation lorsqu’elle est activée avec une cible d’au moins `60`.

Chaque image de scène complète appelle `onTick` une fois, de sorte qu’une image lente retarde aussi le `onTick` suivant. Les mises à jour fixes (`onFixedTick`) consomment le temps de jeu accumulé à raison de `5` étapes au plus par image, avec un pas de `1/framerate` seconde pour une cible positive ou de `1/60` de seconde en mode Illimité.

### Contexte graphique iOS

Le démarrage sur iOS sélectionne Metal ; voir [le rendu MRB](<../../../../Développement C++ natif/Compilation et organisation des modules.md#rendu-mrb>).

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getScale` | — | `float` | Statique. |
| `getConfiguredScale` | — | `float` | Statique. |
| `getMaximumWindowedScale` | `gameSize: sf.Vector2u` | `float \| nil` | Statique. Pure. |
| `setScale` | `value: float` | — | Statique. |
| `applyScale` | `value: float` | — | Statique. |
| `saveScale` | `value: float` | — | Statique. |
| `isDisplayScaleConfigurable` | — | `bool` | Statique. Pure. |
| `getFrameRate` | — | `int` | Statique. |
| `setFrameRate` | `value: int` | — | Statique. |
| `saveFrameRate` | `value: int` | — | Statique. |
| `getAntiAliasingLevel` | — | `int` | Statique. |
| `setAntiAliasingLevel` | `value: int` | — | Statique. |
| `saveAntiAliasingLevel` | `value: int` | — | Statique. |
| `getVerticalSync` | — | `bool` | Statique. |
| `setVerticalSync` | `value: bool` | — | Statique. |
| `saveVerticalSync` | `value: bool` | — | Statique. |
| `getGameSize` | — | `sf.Vector2u` | Statique. Pure. |
| `setInputMethodDisabled` | `disabled: bool` | — | Statique. |

## Graphics

`GlobalCore.Graphics` possède le canevas de rendu, les vues, le dessin, la chaîne ordonnée de shaders plein écran et la soumission des images.

> **Important :** les textures du canevas de Graphics utilisent un alpha prémultiplié. Les shaders plein écran personnalisés doivent produire des couleurs prémultipliées ou opaques.

### Sémantique de l’échelle de rendu maximale

`getMaximumRenderScale()` renvoie le plafond de l’échelle de rendu effective en pixels physiques : `0` signifie illimité, la valeur par défaut est `2`, et les valeurs invalides retombent sur `2`. `setMaximumRenderScale` applique entre les images sans redimensionner la fenêtre et enregistre ; `saveMaximumRenderScale` ne fait qu’enregistrer.

Par exemple, pour un jeu `640×480` à l’échelle configurée `1.5` sur un affichage Retina 2×, la fenêtre fait `960×720` points Cocoa : un plafond illimité rend en `1920×1440` (échelle effective `3`), tandis qu’un plafond de `2` rend en `1280×960` dans la même fenêtre.

### Sémantique de l’échelle de rendu de l’éclairage

`getLightingRenderScale()` renvoie `0.5`, `0.75` ou `1` (`1` par défaut, également utilisé pour les valeurs invalides). `setLightingRenderScale` applique et enregistre, en redimensionnant les cibles de lumière directe, de transmission et de cache de lumières statiques à la prochaine image de carte ; `saveLightingRenderScale` ne fait qu’enregistrer. La grille d’occupation conserve la résolution des cellules.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getMaximumRenderScale` | — | `float` | Statique. |
| `setMaximumRenderScale` | `value: float` | — | Statique. |
| `saveMaximumRenderScale` | `value: float` | — | Statique. |
| `getLightingRenderScale` | — | `float` | Statique. |
| `setLightingRenderScale` | `value: float` | — | Statique. |
| `saveLightingRenderScale` | `value: float` | — | Statique. |
| `setWindowMapView` | `rect: sf.IntRect` | — | Statique. |
| `setWindowDefaultView` | — | — | Statique. |
| `getCanvas` | — | `sf.RenderTexture` | Statique. Pure. |
| `draw` | `drawable: sf.Drawable`, `shader: sf.Shader = nil` | — | Statique. |
| `addGraphicsShader` | `shader: sf.Shader`, `uniforms: any = nil` | — | Statique. |
| `removeGraphicsShader` | `shader: sf.Shader` | — | Statique. |
| `removeAllGraphicsShaders` | — | — | Statique. |
| `removeGraphicsShaderAt` | `index: int` | — | Statique. |

## ScreenEffects

`GlobalCore.ScreenEffects` possède les effets de flash d’écran, de tremblement d’écran et de teinte d’écran, ainsi que leurs requêtes d’état actif et d’achèvement.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `flashScreen` | `color: sf.Color = nil`, `duration: float = 0.5` | — | Statique. |
| `stopFlash` | — | — | Statique. |
| `isFlashing` | — | `bool` | Statique. Pure. |
| `changeScreenTone` | `red: float = 0`, `green: float = 0`, `blue: float = 0`, `gray: float = 0`, `duration: float = 0` | — | Statique. |
| `clearScreenTone` | `duration: float = 0` | — | Statique. |
| `stopScreenTone` | — | — | Statique. |
| `isScreenToneActive` | — | `bool` | Statique. Pure. |
| `startShake` | `power: float = 4`, `speed: float = 10`, `duration: float = 0.5` | — | Statique. |
| `stopShake` | — | — | Statique. |
| `isShaking` | — | `bool` | Statique. Pure. |
| `isScreenToneTransitionComplete` | — | `bool` | Statique. Pure. |

## Transition

`GlobalCore.Transition` possède les demandes de transition et les arrière-plans gelés. `requestTransition` accepte une valeur facultative vide ou un chemin logique complet `/Game/Assets/Transitions/...`, sans ajouter de préfixe. Pour un masque nommé, la lecture et le décodage commencent dès la soumission de la demande ; l’image sortante reste visible jusqu’à ce que le masque soit prêt, et la durée de la transition commence à sa première image composée.

- **Moment d’achèvement :** `setTransition`, `freezeTransitionBackground` et `requestTransition` renvoient une `Engine.AsyncOperation` qui se termine avec `true`. Les demandes de gel se terminent une fois l’image sortante capturée ; les transitions se terminent après la soumission de l’image finale. Pour les branches Blueprint `Frozen` / `Finished`, utilisez les [nœuds Transition](<../../../Fonctions de nœud/Transition.md>).
- **Annulation :** démarrer une nouvelle demande du même type annule toute opération précédente non terminée. `cancelTransitionBackgroundFreeze()` annule un gel en attente et libère un gel explicite, tandis qu’une transition qui attend encore son masque conserve sa image sortante capturée. Appeler `cancelPendingTransition()` annule cette demande non appliquée sans arrêter une transition déjà en cours, qui reprend à sa progression précédente. Les callbacks natifs `onCancelled` voient l’état mis à jour et peuvent soumettre un remplacement ; chaque appel renvoie sa propre opération, même si un callback l’a déjà remplacée. La réinitialisation et l’arrêt annulent les transitions et les gels en instance, et tout remplacement soumis par un callback d’annulation pendant l’arrêt reçoit une opération annulée.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `setTransition` | `transitionResource: sf.Texture = nil`, `transitionTime: float = 1` | `Engine.AsyncOperation` | Statique. |
| `freezeTransitionBackground` | — | `Engine.AsyncOperation` | Statique. |
| `isTransitionBackgroundFrozen` | — | `bool` | Statique. Pure. |
| `isTransitionBackgroundFreezePending` | — | `bool` | Statique. Pure. |
| `cancelTransitionBackgroundFreeze` | — | — | Statique. |
| `requestTransition` | `transitionName: string = nil`, `transitionTime: float = 1` | `Engine.AsyncOperation` | Statique. |
| `cancelPendingTransition` | — | — | Statique. |
| `isTransitionPending` | — | `bool` | Statique. Pure. |
| `isInTransition` | — | `bool` | Statique. Pure. |

## SceneManager

`GlobalCore.SceneManager` possède la scène actuelle, la pile de scènes et les transitions de scène en file, en différant la destruction des scènes sortantes. Demandez la sortie de l’application via `System.exit()`.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getScene` | — | `SceneRuntime` | Statique. Pure. |
| `requireScene` | — | `SceneRuntime` | Statique. Pure. |
| `getSceneList` | — | `SceneRuntime[]` | Statique. Pure. |
| `setScene` | `scene: SceneRuntime` | — | Statique. |
| `pushScene` | `scene: SceneRuntime` | — | Statique. |
| `popScene` | — | — | Statique. |

## RuntimeDiagnostics

Les méthodes statiques de `GlobalCore.RuntimeDiagnostics` sont accessibles en Lua dans toutes les configurations, même si le runtime ne contient aucun code d’échantillonnage. Elles ne génèrent aucun nœud Blueprint (`metadata = false`).

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `isPerformanceProfilerEnabled` | — | `bool` | Renvoie `true` pendant l’échantillonnage et `false` si celui-ci est arrêté ou indisponible. |
| `recordWorldStreamingPerformance` | `queueDepth: int`, `reading: int`, `prepared: int`, `active: int`, `dormant: int`, `cacheBytes: int`, `publishMilliseconds: float`, `visibleTileChunks: int`, `activeActors: int` | — | Enregistre un [instantané du streaming du monde](<../../../../Guide de l’éditeur/Page d’accueil, espace de travail et raccourcis.md#échantillons-de-streaming-du-monde>) pour le tick logique en cours. Sans échantillonnage, l’appel reste sans effet. |

Chaque entrée native `mainFrames` enregistre aussi `textureUpload` et `textureStreaming`. Le premier mesure le temps passé à activer le contexte graphique et à téléverser les textures source et les pages d’AutoTile pendant cette image, en millisecondes. Le second contient les champs suivants.

| Champ | Description |
|---|---|
| `cacheHits`, `mergedRequests` | Totaux de session pour les requêtes servies depuis des textures prêtes et les requêtes jointes au travail en cours. |
| `decodedCount`, `uploadedCount`, `failedCount` | Totaux de session pour les décodages d’images source, les téléversements de textures source et les échecs de préparation de ressources. Le travail partagé compte une fois par chargement et non par abonné ; un travail démarré peut encore incrémenter ces compteurs après une annulation. |
| `cancelledCount` | Abonnements en attente annulés avant que la ressource n’atteigne l’état Ready, y compris pendant la préparation de l’atlas d’un AutoTile. Libérer un descripteur après Ready n’incrémente pas ce compteur. |
| `decodeMilliseconds`, `uploadMilliseconds`, `uploadedBytes` | Temps cumulé passé à lire les images, à les décoder et à assembler les pages d’AutoTile sur le CPU (ms), temps passé à téléverser les sources et les pages (ms), et octets téléversés estimés pour les seules textures source. |
| `pendingRequests`, `decodingRequests`, `readyRequests` | Comptes actuels des requêtes en file pour le travail CPU, en train d’effectuer ce travail, ou en attente du téléversement de la texture source ou d’une page d’AutoTile. |
| `readyBytes`, `peakReadyBytes` | Octets actuels et maximal d’images source décodées et de pages assemblées en attente de téléversement. Ces compteurs excluent la mémoire de travail du décodeur et les allocations GPU. |

Pour la façon dont l’arriéré de décodage et les budgets de téléversement par image gouvernent la disponibilité des ressources, voir [les limites d’ordonnancement de TextureManager](<Gestionnaires de ressources.md#textureloadrequest>).

Pour les services associés : la météo et le panorama vivent dans `WeatherController` et `PanoramaController`, le brouillard par carte vit sur chaque `GameMap` (`getFogSettings()` / `setFogSettings(settings)` — voir [Carte et brouillard](<Carte et brouillard.md>)), et les interrupteurs et volumes audio appartiennent à [AudioManager](<Gestionnaires de ressources.md#audiomanager>).