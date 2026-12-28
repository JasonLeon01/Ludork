# GlobalCore : Gestionnaires de ressources

Cette page documente les gestionnaires de ressources natifs statiques de `GlobalCore` (`AudioManager`, `FontManager`, `ShaderManager` et `TextureManager`) ainsi que les descripteurs `SoundLoadRequest` et `TextureLoadRequest`, réservés à Lua. Les méthodes des gestionnaires sont statiques et ne prennent pas de receveur ; appelez les méthodes des descripteurs de requête avec `:`.

Tous les gestionnaires génériques exigent des chemins `/Game/Assets/...` à la casse exacte et lisent de façon transparente aussi bien les fichiers détachés que les archives `.ldpak`, [les ressources du répertoire utilisateur étant prioritaires](<../../../../Guide de l’éditeur/Paramètres du projet et organisation des ressources.md#résolution-des-ressources-au-runtime>). Les chemins absolus natifs, les chemins `Assets/...` et les chemins relatifs à une catégorie sont invalides.

La compression des archives est transparente : les flux positionnables décodent un bloc à la fois, signalent les tailles de fichier d’origine et les positions en octets, et vérifient le CRC32 de chaque bloc chargé ainsi que lors des lectures complètes de fichiers.

## AudioManager

Contrôle la lecture audio, les références spatiales, les filtres, les effets audio personnalisés et les interrupteurs persistants de volume et de mise en sourdine pour la musique, les effets sonores et les voix. Les méthodes `set*` appliquent et enregistrent la valeur, tandis que les méthodes `save*` ne font que la persister.

`AudioManager.requestSound(filePath)` lance le décodage en arrière-plan pour une lecture ultérieure sur le pool partagé de workers par lots (ou renvoie immédiatement un état prêt en cas de correspondance dans le cache). Interrogez `request:isReady()` sur les images successives : elle renvoie `false` pendant le décodage, `true` dès que l’audio PCM est disponible, et lève l’erreur de chargement en cas d’échec. Conservez le descripteur de requête jusqu’au début de la lecture pour garder l’audio décodé résident, y compris pour les fichiers plus grands que la limite du cache. Des requêtes concurrentes pour le même chemin partagent un seul décodage, tandis que les appels directs à `loadSound`, `playSound` et `playVoice` attendent tout décodage nécessaire avant de renvoyer leur résultat.

Les effets sonores et les voix partagent un cache de 8 Mio de PCM décodé. Les sources qui se chevauchent utilisent des tampons distincts que les lectures suivantes peuvent réutiliser une fois libérés, et les copies inactives pèsent sur le même budget de cache que les sons d’origine. Le cache évince les entrées les moins récemment utilisées pour admettre de nouveaux sons et se vide à la fin de la session du runtime ; chaque source de lecture active conserve aussi son audio pendant sa propre durée de vie. La musique est lue en flux séparé.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `loadSound` | `filePath: string` | `sf.SoundBuffer` | Statique. Renvoie une copie modifiable ; la modifier n’affecte que cette copie. |
| `requestSound` | `filePath: string` | `GlobalCore.SoundLoadRequest` | Statique. Lua uniquement (`metadata = false`). Précharge un effet sonore ou une voix. |
| `playSound` | `filePath: string`, `filter: Engine.SoundFilter = nil`, `parent: sf.Transformable = nil` | `sf.Sound` | Statique. |
| `setSoundParent` | `sound: sf.Sound`, `parent: sf.Transformable` | — | Statique. |
| `playVoice` | `filePath: string`, `filter: Engine.SoundFilter = nil`, `refActor: sf.Transformable = nil`, `minDistance: float = 64` | `sf.Sound` | Statique. |
| `setVoiceRefActor` | `voice: sf.Sound`, `refActor: sf.Transformable`, `minDistance: float = 64` | — | Statique. |
| `playMusic` | `musicType: string`, `filePath: string`, `filter: Engine.MusicFilter = nil` | `sf.Music` | Statique. |
| `stopSound` | — | — | Statique. |
| `stopVoice` | — | — | Statique. |
| `stopMusic` | `musicType: string` | — | Statique. |
| `applySoundVolumes` | — | — | Statique. |
| `applyVoiceVolumes` | — | — | Statique. |
| `applyMusicVolumes` | — | — | Statique. |
| `updateAllSoundPositions` | — | — | Statique. |
| `updateAllVoicePositions` | — | — | Statique. |
| `setSoundFilter` | `sound: sf.Sound`, `filter: Engine.SoundFilter` | — | Statique. |
| `setVoiceFilter` | `voice: sf.Sound`, `filter: Engine.SoundFilter` | — | Statique. |
| `setMusicFilter` | `music: sf.Music`, `filter: Engine.MusicFilter` | — | Statique. |
| `setEffect` | `audioType: string`, `effect: function \| nil` | — | Statique. Lua uniquement (`metadata = false`). |
| `getMemory` | — | `int` | Estime la mémoire du gestionnaire en octets, y compris l’audio PCM conservé dans le cache. |
| `getMusicOn` | — | `bool` | Statique. |
| `setMusicOn` | `value: bool` | — | Statique. |
| `saveMusicOn` | `value: bool` | — | Statique. |
| `getSoundOn` | — | `bool` | Statique. |
| `setSoundOn` | `value: bool` | — | Statique. |
| `saveSoundOn` | `value: bool` | — | Statique. |
| `getVoiceOn` | — | `bool` | Statique. |
| `setVoiceOn` | `value: bool` | — | Statique. |
| `saveVoiceOn` | `value: bool` | — | Statique. |
| `getMusicVolume` | — | `float` | Statique. |
| `setMusicVolume` | `value: float` | — | Statique. |
| `saveMusicVolume` | `value: float` | — | Statique. |
| `getSoundVolume` | — | `float` | Statique. |
| `setSoundVolume` | `value: float` | — | Statique. |
| `saveSoundVolume` | `value: float` | — | Statique. |
| `getVoiceVolume` | — | `float` | Statique. |
| `setVoiceVolume` | `value: float` | — | Statique. |
| `saveVoiceVolume` | `value: float` | — | Statique. |

`AudioManager.setEffect(audioType, effect)` accepte `"Sound"`, `"Voice"` ou `"Music"` et enregistre un callback pour les lectures futures de cette catégorie (`nil` l’efface ; les sources déjà en lecture ne sont pas affectées) :

- **Contrat du callback :** la signature est `fun(source: sf.SoundSource, control: GlobalCore.AudioEffectControl, sampleRate: integer)` avec `source` et `control` non `nil`. Il s’exécute une fois par nouvelle source avant le début de la lecture, au taux d’échantillonnage actuel du périphérique de lecture, et doit installer exactement un processeur non vide (une installation manquante ou en double échoue de façon synchrone).
- **Processeur Lua isolé :** appelez `control:attachLuaProcessor(source, moduleName, resolverName, effectName, sampleRate)` avec trois chaînes obligatoires fournies par le projet (la couche native ne définit aucun module ni résolveur par défaut). Chaque attachement crée un état Lua isolé, charge `require(moduleName)`, appelle `resolverName(effectName)` et invoque la fonction d’attachement renvoyée avec `(nil, control, sampleRate)` pour produire un `sf.SoundSource.EffectProcessor`.
- **Tampons du mixeur et GC :** le mixeur réutilise les tables d’échantillons d’entrée et de sortie. Dès que le tas de l’état isolé dépasse son seuil de collecte, le mixeur exécute au plus une étape incrémentale de ramasse-miettes par bloc traité avec succès, après avoir copié la sortie ; réutilisez les tampons de travail entre les blocs et gardez les finaliseurs `__gc` courts, car ils peuvent s’exécuter sur le thread du mixeur pendant cette étape.
- **Contrôle et erreurs :** le contrôle isolé expose `isCancelled()`, `beginTail()` et `finishTail()` et ne peut pas attacher un autre processeur. Les erreurs de chargement de module, de résolveur et de création de processeur se propagent de façon synchrone, sans repli sur un audio non traité ; les erreurs ultérieures du callback audio se propagent lors des mises à jour du Manager.
- **Chemins de recherche et isolation :** l’état isolé hérite du chemin de recherche de modules capturé à l’initialisation d’`AudioManager` ; configurez donc les chemins de recherche supplémentaires avant de charger `GlobalCore`. Les closures et les objets de l’état principal ne se transfèrent pas vers l’état audio. Voir [l’audio du gameplay par défaut](<../../../Gameplay par défaut/Ressources, audio, vidéo et effets.md#audio>) pour les préréglages fournis, la durée de vie des lectures et les règles d’annulation.

## FontManager

Charge et interroge les ressources `sf.Font` mises en cache. Pour chaque police de `Assets.ldpak`, `FontManager` et les configurations de texte qui indiquent explicitement son chemin partagent en mémoire une seule copie des données d’origine. Le moteur libère ces données à la disparition de la dernière référence. Les polices hors archive, y compris celles du répertoire de données utilisateur qui remplacent les polices du jeu, sont chargées en flux.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `load` | `filePath: string` | `sf.Font` | Statique. |
| `getFont` | `fontName: string` | `sf.Font` | Statique. |
| `getFontFilename` | `fontName: string` | `string` | Statique. |
| `getFontList` | — | `string[]` | Statique. |
| `getFontFilenameList` | — | `string[]` | Statique. |
| `hasFont` | `fontName: string` | `bool` | Statique. |
| `getMemory` | — | `int` | Statique. Estime la mémoire utilisée en octets. Chaque tampon partagé d’une police archivée compte une seule fois. Le calcul exclut la mémoire vidéo des textures de glyphes. |

## ShaderManager

Charge les programmes de shader préparés à l’avance. Terminez [la préparation des shaders](<../Engine/Cartes et matériaux.md#préparation-des-shaders-en-mrb>) avant d’appeler ces méthodes, et enregistrez toute combinaison d’étapes non par défaut dans cette requête ; les méthodes de chargement ne traduisent ni ne compilent les programmes manquants pendant le rendu.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `load` | `shaderPath: string`, `shaderType: sf.Shader.Type = nil` | `sf.Shader` | Statique. |
| `loadFull` | `vertPath: string`, `fragPath: string` | `sf.Shader` | Statique. |
| `loadFullShaderWithGeo` | `vertPath: string`, `geoPath: string`, `fragPath: string` | `sf.Shader` | Statique. |
| `getMemory` | — | `int` | Statique. |

## TextureManager

Charge les textures de façon synchrone (`load`) ou asynchrone (`request`, `requestAutoTile`). Une requête asynchrone renvoie immédiatement un `TextureLoadRequest`. Les tâches d’arrière-plan lisent la ressource, décompressent les données archivées et décodent l’image. Pour les AutoTiles, elles assemblent aussi les pages d’atlas de chaque image d’animation à partir des pixels décodés. La boucle d’images System téléverse l’image source et chaque page d’atlas vers le GPU.

> **Important :** demander une texture ne la rend pas immédiatement dessinable. Interrogez le descripteur lors des mises à jour suivantes plutôt que d’attendre dans une boucle qui bloque l’image.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `load` | `filePath: string`, `sRGB: bool = false`, `area: sf.IntRect = nil`, `smooth: bool = false` | `sf.Texture` | Statique. |
| `request` | `filePath: string`, `sRGB: bool = false`, `area: sf.IntRect = nil`, `smooth: bool = false`, `priority: int = 0` | `GlobalCore.TextureLoadRequest` | Statique. Lua uniquement (`metadata = false`). |
| `requestAutoTile` | `filePath: string`, `priority: int = 0` | `GlobalCore.TextureLoadRequest` | Statique. Lua uniquement (`metadata = false`). Prépare une source d’AutoTile RPG Maker XP et toutes les pages d’atlas de ses images d’animation. |
| `getPath` | `texture: sf.Texture` | `string \| nil` | Statique. Lua uniquement (`metadata = false`). |
| `getMemory` | — | `int` | Statique. |

Règles de cache et de recherche :

- **`getPath(texture)` :** trouve l’instance exacte de la texture dans le cache actuel et renvoie son chemin de ressource d’origine, sans lire de fichiers ni conserver la texture. Les textures créées hors du gestionnaire ou évincées par un vidage du cache renvoient `nil`. Le chemin n’encode pas les options de chargement `area`, `sRGB` ou `smooth`.
- **Partage du cache :** `load` et `request` partagent le même cache et le travail en cours, indexés par chemin exact, `sRGB`, `area` et `smooth` (la priorité n’intervient pas). `requestAutoTile` utilise une entrée de cache distincte pour ce chemin (`sRGB = false`, `smooth = false`, image complète), de sorte que les requêtes d’AutoTile répétées partagent le décodage, le téléversement et la préparation de l’atlas sans entrer en collision avec les chargements de textures ordinaires. Des requêtes répétées pour la même entrée renvoient des descripteurs d’abonnement indépendants.
- **Sémantique de l’état Ready et des nouvelles tentatives :** les correspondances de cache démarrent immédiatement à l’état Ready. Un `load` synchrone peut terminer une requête en attente correspondante sans attendre une autre image, ce qui permet une utilisation avant le début de la boucle d’images System. Les résultats en échec ne sont pas mis en cache, de sorte que les requêtes suivantes retentent le chargement.

### TextureLoadRequest

Les deux méthodes de requête renvoient ce descripteur. Il conserve sa texture prête jusqu’à son annulation ou sa libération, sans invalider les autres détenteurs. Le gestionnaire garde des références faibles sur les textures sur les plateformes ordinaires, et des références fortes sur iOS, jusqu’au vidage du cache.

Un descripteur `requestAutoTile` passe à l’état Ready une fois la texture source complète et toutes les pages d’animation téléversées avec succès. Passez la texture renvoyée par `getTexture()` à `TileLayer` pour que les calques et les régions du monde qui partagent cette ressource réutilisent ses pages préparées. Une image plus petite que la disposition source de `3×4` cellules fait échouer la requête.

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getStatus` | — | `string` | Lua uniquement. Renvoie les constantes en lecture seule `TextureLoadRequest.PENDING` (`"pending"`), `READY` (`"ready"`), `FAILED` (`"failed"`) ou `CANCELLED` (`"cancelled"`). N’attend jamais et ne lève pas les erreurs de chargement stockées. |
| `getTexture` | — | `sf.Texture` | Lua uniquement. Renvoie la texture prête, lève l’erreur de chargement stockée à l’état Failed, ou lève une erreur d’état à l’état Pending/Cancelled. N’attend jamais. |
| `resolve` | — | `sf.Texture` | Lua uniquement. Attend la fin du traitement et renvoie la texture. Pour un AutoTile, une tâche d’arrière-plan prépare les pixels et l’appelant les téléverse. Lève l’erreur stockée à l’état Failed ou une erreur d’état à l’état Cancelled. |
| `setPriority` | `priority: int` | — | Lua uniquement. Met à jour la priorité entière de cet abonnement en attente (les valeurs plus grandes passent en premier ; l’ordre des requêtes départage les égalités). Les descripteurs terminés, en échec et annulés restent inchangés. |
| `cancel` | — | — | Lua uniquement. Libère cet abonnement et marque le descripteur comme Cancelled (y compris après Ready ou Failed). Peut être répétée sans danger ; les textures déjà obtenues restent valides. |

Ces méthodes et constantes sont réservées à Lua et ne créent pas de nœuds Blueprint. Un `TextureLoadRequest` n’est pas une `Engine.AsyncOperation` et ne peut pas être passé à `asyncio.await`. Interrogez son état lors des mises à jour normales et appelez `getTexture()` à l’état Ready ou Failed pour que les erreurs de ressources requises se propagent.

Comportement d’ordonnancement, d’annulation et de budget :

- **Abonnements partagés :** la priorité la plus élevée parmi les abonnements en attente gouverne le travail partagé. Annuler ou libérer un descripteur laisse les autres abonnés actifs ; lorsque le dernier abonné part, le travail en file est annulé et les résultats en cours sont rejetés (les décodages ou téléversements déjà en exécution ne sont pas interrompus). L’arrêt du runtime annule les requêtes en instance et rejoint les workers de décodage avant de fermer le contexte graphique.
- Les workers de décodage démarrent à la demande, jusqu’à la [limite de lecture de fichiers du processus](<../../../../Premiers pas/Ludork Lua avancé.md#tâches-coopératives-et-lots-de-fichiers>). Sur les hôtes natifs, un worker prend un [emplacement CPU d’arrière-plan](<../../../../Développement C++ natif/Compilation et organisation des modules.md#composition-du-système-exécution-multi-thread-et-cellsize>) avant de sélectionner la texture éligible de plus haute priorité. À 64 Mio de données de pixels en attente de téléversement, les nouveaux décodages d’arrière-plan se mettent en pause pendant que le travail en cours se termine. Appeler `resolve` sur un AutoTile en file donne la priorité à ce travail et lui permet de s’exécuter dès qu’un worker est libre, y compris au-dessus du seuil d’arriéré. L’arriéré compte chaque image source décodée complète, même lorsque `area` sélectionne une région plus petite, plus chaque page d’AutoTile assemblée encore en attente de téléversement. Chaque téléversement retire ses propres pixels de ce compte. Les décodages en cours et les tampons temporaires peuvent utiliser de la mémoire supplémentaire.
- Chaque image System téléverse au plus deux textures. Une texture source et une page d’atlas individuelle comptent chacune pour un téléversement. L’image peut commencer le second téléversement si moins de 1 ms s’est écoulée et que les téléversements combinés tiennent dans 8 Mio. Le premier téléversement peut dépasser 8 Mio, et chaque téléversement va jusqu’à son terme. Les téléversements se mettent en pause lorsqu’une application mobile est suspendue.