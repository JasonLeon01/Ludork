# Ressources, audio, vidéo et effets

Cette page couvre les chemins de ressource logiques du Gameplay par défaut, les caches d’animation, l’audio de carte et les effets DSP, les matériaux 2D, le brouillard procédural, les panoramas, les environnements de monde composite et la lecture vidéo FFmpeg.

## Chemins de ressource

Les ressources stockées utilisent des chemins `/Game/Assets/...` à casse exacte, avec des séparateurs `/` et des extensions de fichier. Les gestionnaires de ressources génériques exigent ce chemin complet, tandis que les fonctions utilitaires par catégorie telles que `loadCharacter("actors/Hero.png")` et `playSE("cursor.ogg")` acceptent des chemins relatifs à leur catégorie et ajoutent leur propre préfixe.

Le runtime lit aussi bien les fichiers non archivés que les archives `.ldpak` via les mêmes chemins logiques, y compris la lecture en continu et la recherche de position pour la musique et la vidéo. Les API de système de fichiers Lua standard et les constructeurs de fichiers LuaSF ne résolvent pas les chemins à l’intérieur des archives.

## Caches d’animation

Les sources d’animation se trouvent dans `Data/Animations`. `Engine.getAnimationCacheRoot()` résout et crée `Cache/Animations` sous `Engine.getUserDataPath()` pour les données non archivées comme archivées, en suivant l’[emplacement des données utilisateur de l’application](<../../Guide de l’éditeur/Paramètres du projet et organisation des ressources.md#configuration-du-jeu>) dans tous les modes de lancement.

`SceneInit` lit les définitions d’animation par lots et utilise `Source.Utils.AnimationCache` pour trouver les images référencées par les segments. Il recrée les caches `.anim.json` et `.anim.ldc` manquants ou périmés aux mêmes chemins relatifs que les définitions ; si un cache lisible utilise un autre `frameEncoding`, l’initialisation régénère l’animation à partir de sa source, même si le cache est plus récent. Un indice de ressource d’image invalide ou une image manquante interrompt l’initialisation (y compris lors de la relecture d’une définition pour reconstruire un cache) et laisse le cache concerné inchangé. Les modèles et les paquets de jeu excluent ces caches temporaires.

Un appel direct à `Global.Data.LoadAnimations()` charge les caches préparés et lève une erreur si l’encodage des images n’est pas pris en charge.

Les compilations natives détectent l’obsolescence en comparant l’horodatage du cache à celui de la définition et de ses images d’animation. WebGL utilise `Source.Utils.WebAnimationCache` pour faire correspondre l’[empreinte des entrées](<../Modules globaux et Core/Core Modules/Engine/Données d’animation et graphismes.md#fonctions-graphiques-du-module>) actuelle à `Cache/Animations/AnimationInputs.json` : le paquet fournit les empreintes précalculées des ressources incluses, tandis que WebGL calcule l’empreinte des images de remplacement à partir de leur contenu dans les données utilisateur, de sorte que remplacer une image au même chemin invalide le cache même si son horodatage reste identique. Un fichier de cache manquant, ou un enregistrement d’empreinte manquant, discordant ou illisible, déclenche une reconstruction.

La [compression des animations](<../Modules globaux et Core/Core Modules/Engine/Données d’animation et graphismes.md#animationcompressionrequest>) progresse de manière incrémentale au fil des images. Les versions natives écrivent les caches terminés avec `Engine.saveData` ; WebGL revérifie les entrées avant de remplacer chaque cache de façon atomique et ne valide `AnimationInputs.json` atomiquement qu’une fois le lot réussi, laissant les caches incomplets à reconstruire en cas d’interruption. Le conteneur `.anim.ldc` stocke directement les données binaires de l’animation ; si un fichier de cache ne peut pas être analysé, supprimez-le de `Cache/Animations` pour le régénérer au prochain lancement.

## Audio

La musique, les effets sonores et les voix ont chacun leur propre activation et leur propre volume dans la [configuration du jeu](<../../Guide de l’éditeur/Paramètres du projet et organisation des ressources.md#configuration-du-jeu>). Jouez l’audio de gameplay via les [fonctions utilitaires Manager de GlobalFunctions](<../Modules globaux et Core/Core Modules/GlobalFunctions.md#manager>).

Au démarrage, `AudioManager.requestSound` précharge chaque son référencé dans `Audio.json` par un champ de type `file` dont la base est `Sounds` et le chemin est renseigné. Le modèle Tour magique fournit les sons de boutique, de porte, d’escalier, de ramassage et d’équipement.

### BGM et BGS de carte (`Global.Audio.MapAudio`)

`Global.Audio.MapAudio` gère la lecture et les filtres des BGM/BGS de carte en utilisant `Global.Audio.MapAudioState` pour la réutilisation des sources et les fondus. Les scènes personnalisées construisent une instance avec `MapAudio.new()`, déclenchent les pistes via `playMapAudio(mapData, transitionSeconds?)`, font progresser les fondus dans `onTick(deltaTime)` et arrêtent la lecture avec `stopMapAudio()`.

Les réglages utilisateur d’activation et de volume de la musique s’appliquent immédiatement pendant les fondus, et mettre à jour le volume du filtre d’une piste préserve la progression du fondu. Demander le fichier déjà en lecture réutilise sa source, réapplique le filtre et annule tout fondu actif. Voir [Opérations de script et durée de vie](<../../Modèles de jeu/Tour magique/Classes Source/SceneMap.md#opérations-de-script-et-cycle-de-vie>) pour les retours de pile de scènes.

### Effets audio DSP Lua

`Source.Utils.AudioEffects` définit les préréglages DSP sensibles à la casse utilisés par le Manager de gameplay et les nœuds audio Blueprint :

| Préréglage | Paramètres par défaut |
|---|---|
| `Echo` | délai `0.3` s, décroissance `0.5` |
| `Distortion` | drive `2.0`, seuil `0.7` |
| `Underwater` | profondeur `0.7`, bulles `0.3` |
| `BehindWall` | coupure `900` Hz, transmission `0.35` |

- **Sélection d’un préréglage** : `GlobalFunctions.Audio.SetEffect(audioType, effect)` résout `effect` via `AudioEffects.Get` et stocke la fonction d’attachement indépendamment pour `Sound`, `Voice` ou `Music` (les deux paramètres apparaissent comme des listes déroulantes dans les métadonnées). Sélectionner un effet n’instancie pas de processeur et ne modifie pas les sources en lecture ; chaque source suivante invoque la fonction d’attachement dans un état Lua audio isolé avec un processeur neuf. Passez la chaîne littérale `"nil"` pour effacer les lectures futures ; tout autre nom inconnu lève immédiatement une erreur.
- **Propriété du registre** : `Source.Utils.AudioEffects` est l’unique registre de préréglages — ajouter ou renommer des préréglages exige aussi de mettre à jour la liste déroulante des métadonnées de `SetEffect`. La fonction d’attachement du projet transmet `"Source.Utils.AudioEffects"`, `"Get"` et le nom du préréglage à [`AudioEffectControl.attachLuaProcessor`](<../Modules globaux et Core/Core Modules/GlobalCore/Gestionnaires de ressources.md#audiomanager>) ; remplacer le module de registre exige de mettre à jour cet appel. La sélection d’effet est distincte de `SoundFilter` et `MusicFilter`.
- **Fréquence d’échantillonnage, rechargement à chaud et purge de traîne** : les préréglages non vides capturent la fréquence d’échantillonnage du périphérique de lecture actif à la création de la source (les sources actives conservent leurs coefficients lors d’un reroutage de périphérique ; lancez une nouvelle lecture Manager pour adopter la nouvelle fréquence ou prendre en compte le code audio [rechargé à chaud](<../Runtime Lua et modules.md#rechargement-à-chaud-de-lua>)). Les préréglages ne se chaînent pas et ne se mélangent pas. `Echo` laisse s’écouler sa traîne en tampon après la fin naturelle du flux, tandis qu’un arrêt explicite du Manager, un saut de dialogue ou l’arrêt du jeu supprime la traîne. Les appels directs à `sf.SoundSource:setEffectProcessor` contournent l’isolation du Manager, la gestion de fin de flux et l’annulation.
- **Durée de vie des voix de dialogue** : voir [Tour magique : Boutiques et dialogue](<../../Modèles de jeu/Tour magique/Fenêtres, HUD et boutiques.md#boutiques-et-dialogue>) pour les règles de préchargement et d’annulation des voix dans `GlobalFunctions.Dialogue`.

## Shaders, brouillard et transitions

### Matériaux 2D et shaders

`SceneInit` utilise les programmes exportés pour les acteurs, les tuiles et les AutoTiles afin de préparer le [cache de shaders de la plateforme](<../../Développement C++ natif/Compilation et organisation des modules.md#rendu-mrb>). Voir [Exportation des matériaux](<../../Guide de l’éditeur/Matériaux.md#exportation-des-matériaux>).

- **Partage et évaluation** : les ressources de matériau et les programmes compilés sont partagés tandis que les paramètres par instance restent indépendants. Les effets de personnage sont des graphes `Data/Materials` standard (par exemple, les décalages de teinte utilisent un nœud HueShift et un paramètre). L’alpha, le blocage de lumière et le déplacement de sommets s’évaluent depuis le même graphe, si bien qu’une silhouette dissoute met automatiquement à jour son masque d’ombre. L’émission se compose à l’intérieur de chaque surface sans éclairer les voisines ni contourner l’occlusion au premier plan.
- **Pipelines intégrés et prise en charge par plateforme** : la météo et le brouillard intégrés utilisent des pipelines de shaders multiplateformes dont les erreurs de chargement et de compilation se propagent. Dès qu’un viewport en streaming est prêt, la carte du monde est rendue directement dans la caméra sans passe de préchauffage hors écran supplémentaire, y compris la première image à l’entrée ou au transfert dans le monde. HarmonyOS compile les programmes au premier dessin normal une fois l’état de rendu et les uniforms liés. La disponibilité des shaders dépend du GPU du runtime cible — un aperçu fonctionnel dans l’éditeur ne garantit pas la prise en charge par le matériel cible.
- **Particules** : attachez des émetteurs GPU de [particules communes](<../../Guide de l’éditeur/Particules communes.md>) aux composants d’acteur et à l’UI ; un effet peut combiner sprites, [rubans](<../../Guide de l’éditeur/Particules communes.md#rubans-et-traînées>) et [sons synchronisés](<../../Guide de l’éditeur/Particules communes.md#pistes-sonores>), aux côtés des particules pilotées par code du Gameplay par défaut. La [distorsion](<../../Guide de l’éditeur/Particules communes.md#distorsion>) agit sur la carte rendue avant le dessin des couleurs des effets à lecture unique, des particules pilotées par code et de l’interface.

### Brouillard procédural et panoramas

- **Brouillard GPU** : généré procéduralement à partir des coordonnées monde, du temps absolu et d’une graine déterministe via quatre couches de bruit (aucune texture de brouillard). La densité contrôle la couverture, l’alpha de la couleur met à l’échelle l’opacité des taches sans ajouter de voile uniforme, et des échelles plus petites créent des taches plus fines (y compris pour le brouillard noir). Les données de carte stockent `enabled`, `colour`, `density`, `scale`, `velocity`, `turbulence` et `seed` (voir [FogController](<../Modules globaux et Core/Core Modules/GlobalCore/Carte et brouillard.md#fogcontroller>)). Le brouillard se compose après les matériaux et l’éclairage, avant la météo et les particules au premier plan, répond à la lumière de scène et se réinitialise à chaque session de carte.
- **Panorama de carte** : chaîne canonique facultative `/Game/Assets/...` sur `panorama` (manquante, `nil` ou vide, elle le désactive). La texture se met à l’échelle en mode Cover vers `GameMap.MapViewRect` en préservant le ratio d’aspect et recadre le débordement selon l’origine de la caméra comme fraction de `(mapPixels - viewPixels)` par axe (`0.5` lorsqu’un axe ne peut pas défiler). Les tuiles transparentes et les marges du canvas montrent le panorama teinté uniquement par la lumière ambiante, tandis que les lumières ponctuelles s’appliquent aux tuiles opaques. Une texture de panorama manquante fait échouer le chargement.

### Environnement de monde composite

- **Brouillard et panorama** : un manifeste de monde peut définir un brouillard global (couvrant tout le monde, y compris les trous) et un panorama global (défilant sur les limites totales du monde). Le brouillard d’un enfant se découpe à son placement, échantillonne les mêmes coordonnées monde et le même temps, se compose après le brouillard global dans un ordre de placement stable (se fondant en continu entre voisins correspondants) et disparaît à l’éviction de l’enfant jusqu’au rechargement. Le `panorama` d’un enfant ne s’applique que lorsqu’il est chargé comme carte autonome.
- **Audio et lumière ambiante** : les manifestes de monde ne peuvent pas définir de BGM, BGS, filtres audio ni lumière ambiante — ceux-ci suivent la carte enfant sous le joueur, avec des fondus de `0.5` seconde pour l’audio et les transitions de lumière ambiante ultérieures. Les trous n’ont pas d’audio de carte et utilisent une lumière ambiante blanche tout en gardant le brouillard et le panorama du monde actifs.
- **Éclairage du monde** : les lumières opèrent en coordonnées monde, si bien que les lumières `LightComponent` des acteurs éclairent et projettent des ombres au-delà des frontières des enfants. Les masques lumineux des tuiles se découpent à leurs placements, et les trous ne contribuent ni surfaces ni bloqueurs. Voir [PreviewHost : aperçus de carte et de monde](<../../PreviewHost/Aperçus de carte et de monde.md>) pour les contrôles d’aperçu de l’éditeur.

## Vidéo

La lecture vidéo exige un projet ou un modèle avec FFmpeg activé. Stockez les vidéos sous `Assets/Videos` et référencez-les comme `/Game/Assets/Videos/...` (les fichiers non archivés et les entrées `Assets.ldpak` partagent le même contrat de lecture avec recherche de position). Sur les hôtes natifs, les images vidéo et l’audio AAC sont diffusés sur des threads worker en arrière-plan tandis que la présentation reste sur le thread de jeu ; mettre `mute` à `true` saute le décodage audio et cadence la lecture depuis l’horloge vidéo. Les images vidéo et les sous-titres suivent les échantillons audio consommés, se suspendant ensemble si le tampon audio se vide et reprenant dès que des échantillons reviennent ; si l’audio se termine en premier, l’horloge vidéo continue jusqu’à la fin de l’intervalle de présentation de la dernière image. La perte de focus suspend la lecture sur Android, iOS et HarmonyOS, tandis que sur WebGL la lecture se poursuit selon la [planification du navigateur](<../Modules globaux et Core/Core Modules/GlobalCore/Scènes et système.md#scenebase>) (y compris lorsque la page est masquée ou sans focus) sans reprendre le focus sur le canvas à la fin. Voir [Option FFmpeg](<../../Premiers pas/Modèles de projet.md#option-ffmpeg>) pour les détails de compilation et d’empaquetage.

- **Android** : prend en charge MOV, H.264/AAC, `swscale` et `swresample` ; exclut les flux réseau, JNI, MediaCodec et l’accélération matérielle.
- **WebGL** : utilise le même décodeur logiciel FFmpeg, les mêmes chemins de ressource, la même sourdine, le même saut et les mêmes sous-titres sans s’appuyer sur les codecs HTML du navigateur. L’audio obéit à la [politique de démarrage du navigateur](<../../Guide de l’éditeur/Exécution, débogage et empaquetage.md#webgl>), et le décodage audio/vidéo s’exécute de manière incrémentale sur le thread principal (la fluidité du décodage dépend donc de l’appareil).

L’image précédente reste à l’écran jusqu’à ce que la première image vidéo soit prête ; une fois la lecture lancée, la fenêtre ne se redessine que lorsque l’image vidéo, les sous-titres, le focus ou la disposition de la fenêtre changent. La fenêtre continue de gérer les entrées de fermeture, de focus et de saut sans distribuer les mappages d’actions de gameplay ni les callbacks latents/asynchrones. Lorsque `skipable` vaut `true`, les joueurs peuvent passer la vidéo avec Enter, Space, le bouton A de la manette, un clic gauche de la souris ou un appui sur l’écran. Une fois la lecture revenue, les mappages d’actions reprennent et la prochaine mise à jour d’entrées normale reprend les nœuds latents Blueprint prêts et scrute les opérations asynchrones ; la touche ou le bouton précis utilisé pour passer reste consommé jusqu’à son relâchement, tandis que les autres contrôles répondent immédiatement. Le temps passé à jouer la vidéo est exclu des deltas d’image de scène, des minuteries et des mises à jour fixes.

Jouez les vidéos avec `GlobalFunctions.Video.PlayVideo(videoFileName, mute?, skipable?, subtitleFileName?)`, où le quatrième argument facultatif est un chemin `Data/Subtitles/...json` relatif au projet (omis ou `""`, la lecture se fait sans sous-titres) :

```lua
local Video = require("GlobalFunctions.Video")
Video.PlayVideo("/Game/Assets/Videos/intro.mp4", false, true, "Data/Subtitles/intro.json")
```

Les [fichiers de sous-titres](<../../Guide de l’éditeur/Sous-titres de vidéo.md>) définissent `type: "subtitle"` et un tableau `sections` avec des temps de début/fin (secondes), plus soit un tableau de chaînes partagé, soit un dictionnaire indexé par langue. Les entrées du dictionnaire sélectionnent la langue de jeu active, avec repli sur `en_GB` uniquement si la clé est absente (un tableau vide explicite supprime les sous-titres). Les sous-titres suivent l’horloge vidéo et s’affichent centrés en bas du viewport, en blanc avec un contour noir, dans la police par défaut.
