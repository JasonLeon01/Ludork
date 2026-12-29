# Modèles de projet

Choisissez le type de projet adapté à votre plateforme, puis le contenu initial du jeu. Tous les modèles de jeu prennent en charge les projets Standalone et C++ Source, avec ou sans FFmpeg.

## Référence des modèles

Sous **Type de projet**, sélectionnez **Standalone** ou **C++ Source**. La liste horizontale **Modèle de jeu** permet de choisir séparément le contenu de départ. **Vide** est sélectionné par défaut. Il comprend un écran titre avec nouvelle partie, chargement et paramètres, des fenêtres de sauvegarde et de chargement et une carte vide en plein écran où se tient un Blueprint de joueur immobile. [**Tour magique**](<../Modèles de jeu/Tour magique/Vue d’ensemble.md>) fournit la tour jouable, les déplacements, les combats, l’inventaire, les boutiques et l’interface de carte. [**Tir en barrage**](<../Modèles de jeu/Tir en barrage.md>) ajoute un jeu de tir à défilement vertical jouable sur deux niveaux avec déplacement libre, bonus d’arme temporaires et combats de boss.

Les deux types de projets proposent l’option [Installer le guide de développement avec l’IA et la configuration MCP](<../Guide de l’éditeur/Connecter des outils d’IA avec MCP.md#connecter-un-projet>). Laissez-la désactivée pour omettre les consignes, les exemples de requêtes et les paramètres locaux des clients.

Saisissez un nom de projet pour le nouveau répertoire et, séparément, un **APP_NAME** obligatoire pour le jeu. `APP_NAME` identifie le [répertoire de données utilisateur](<../Guide de l’éditeur/Paramètres du projet et organisation des ressources.md#configuration-du-jeu>) et l’[application empaquetée](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md#empaquetage>) du jeu ; choisissez un nom réservé à ce jeu. Une valeur vide ou invalide maintient **Créer** désactivé, et renommer le répertoire du projet ne change pas `APP_NAME`.

Sur toutes les plateformes, **Nouveau projet** refuse les noms de périphériques réservés par Windows pour le répertoire du projet comme pour `APP_NAME`. L’éditeur prend la partie précédant le premier point, supprime les espaces de fin et ignore la casse des lettres ASCII. Les noms réservés sont `CON`, `PRN`, `AUX`, `NUL`, `COM1` à `COM9` et `LPT1` à `LPT9` : par exemple, `con.txt` et `NUL .json` sont refusés, tandis que `COM0` et `LPT0` sont acceptés.

Lors de la création du projet, `APP_NAME` est substitué dans le fichier `Scripts/Entry.lua.in` du modèle, ce qui produit un fichier `Scripts/Entry.lua` ordinaire et modifiable, sans le modèle `.in`. Les modifications ultérieures du nom de l’application se font dans la déclaration statique `local APP_NAME` de `Scripts/Entry.lua`.

Pour développer les modèles dans le dépôt du moteur, modifiez `Game/Scripts/Entry.lua.in`. Le fichier local `Game/Scripts/Entry.lua`, ignoré par Git, utilise le nom d’application `LudorkSample`. La commande `python tools/create_game_templates_local.py` génère dans `.GameTemplatesLocal/` les projets des modèles Vide, Tour magique et Tir en barrage, avec les noms `LudorkSample_EMPTY`, `LudorkSample_MOTA` et `LudorkSample_STG`. Chacun dispose ainsi de son propre répertoire de réglages et de sauvegardes.

La création ou la mise à jour de ces exemples C++ Source active automatiquement la [lecture vidéo avec FFmpeg](#option-ffmpeg) ; après avoir mis à jour un exemple existant pour y ajouter la prise en charge vidéo, exécutez **Compiler** et **Exporter** dans l’éditeur.

Chaque exemple conserve également sa propre copie des sources et des données locales dans `Server/`, avec `Server/lua/Common` lié à son répertoire `Scripts/Common`. L’option [Exécuter le serveur local](<../Serveur simple/Déploiement et paramètres de l’éditeur.md#configurer-le-client-de-développement>) est activée par défaut, et la mise à jour des exemples conserve votre choix si vous la désactivez dans l’éditeur.

| Modèle | Source native | Compilateur natif requis | Cas d’utilisation |
|---|---|---|---|
| Standalone | Non | Non | Créer du Lua, des Blueprint, des données et des ressources avec le runtime précompilé. |
| C++ Source | Oui | Oui | Modifier les services natifs ou les liaisons, ou compiler pour [Linux depuis Windows](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md#linux>), iOS, HarmonyOS, Android ou WebGL. |

Chaque combinaison de carte et d’option FFmpeg possède son propre modèle. Pour transformer un projet **C++ Source** existant en projet **Standalone** modifiable, utilisez [Empaqueter le projet → Projet autonome](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md#convertir-un-projet-source-en-projet-standalone>) ; cette opération crée un projet distinct qui conserve les sorties d’exportation d’origine, au lieu de repartir d’un modèle neuf.

Avant le premier lancement, exécutez **Compiler** puis **Exporter** pour **C++ Source** ; **Standalone** n’a besoin que d’**Exporter**. Consultez [Exécution, débogage et empaquetage](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md>) pour les compilations et exportations suivantes. Les deux modèles incluent un fichier `.luafmt.toml` à la racine du projet pour qu’EmmyLua conserve la disposition des énumérations sur plusieurs lignes et leur virgule finale. Les modèles **C++ Source** incluent un fichier `.clang-format` à la racine du projet pour le formatage des sources natives. Sous Windows, les deux variantes Source incluent les règles d’installation CMake du lecteur Linux, et la variante FFmpeg inclut en plus le script de compilation FFmpeg pour Linux ; les projets plus anciens qui n’ont pas ces fichiers doivent mettre à jour leurs sources C++ avant d’empaqueter pour Linux.

- **Windows :** La sélection de **C++ Source** affiche **Compilateur** et **Obtenir MinGW**. Choisissez un compilateur disponible avant de créer le projet ; sans compilateur, **Créer** est désactivé. La détection privilégie MSVC, puis le MinGW téléchargé par Ludork, puis tout compilateur présent sur le `PATH`, y compris LLVM Clang ; télécharger un compilateur actualise cette liste sans redémarrer l’éditeur. **Standalone** ne nécessite aucun compilateur. Consultez [Compilateur de projet Windows](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md#compilateur-du-projet-windows>) pour la détection, les téléchargements et les changements ultérieurs.
- **macOS :** **C++ Source** exige une installation complète de Xcode ; les Command Line Tools seuls ne suffisent pas. **Nouveau projet** effectue la vérification une seule fois à l’ouverture de la fenêtre ; si Xcode est absent, sélectionner **C++ Source** affiche **Obtenir Xcode** (qui ouvre Xcode dans le Mac App Store) et désactive **Créer**. Après avoir installé Xcode, fermez puis rouvrez **Nouveau projet** pour relancer la vérification. **Standalone** ne nécessite pas Xcode.

## Obtenir les modèles

L’éditeur recherche la base dans `Templates/` et le contenu du jeu dans `GameTemplates/`, puis consulte le cache de version et la publication GitHub correspondante pour les éléments manquants. **Vide** ne demande que la base. **Tour magique** utilise `GameTemplates/MOTA/` ou `GT_MOTA.tar.gz`, et **Tir en barrage** utilise `GameTemplates/STG/` ou `GT_STG.tar.gz`. Chaque archive de jeu convient aux deux plateformes. Les fichiers de même chemin relatif, dont `Data/Maps/Map_01.json`, sont remplacés intégralement ; lorsque l’extension officielle de localisation est installée, elle fusionne plutôt par clé les classeurs de localisation correspondants.

Si vous cochez **Inclure le serveur**, la base doit contenir le fichier de protocole généré `Server/backend/net-protocol.generated.ts` et `Scripts/Common/.gitkeep` ; à défaut, l’éditeur ignore la base locale invalide ou télécharge à nouveau l’archive en cache. Si `ludork-toolchain pack` ne peut pas démarrer, la création s’arrête et l’archive en cache est conservée.

Les deux archives C++ Source fonctionnent sous Windows et macOS et incluent le dossier `Server/` avec ses sources modifiables. Les archives Standalone contiennent les exécutables propres à chaque plateforme et excluent `Server/`.

Le paquet complet de développement pour Windows (`.tar.gz`) contient les deux modèles C++ Source sous forme de répertoires dans `Templates/`. Utilisez un outil qui préserve les liens symboliques vers les répertoires lors de l’extraction.

| Modèle | Windows x64 | macOS ARM64 |
|---|---|---|
| C++ Source | `game-source.tar.gz` | `game-source.tar.gz` |
| C++ Source avec FFmpeg | `game-source-ffmpeg.tar.gz` | `game-source-ffmpeg.tar.gz` |
| Standalone | `game-standalone-windows-x64.tar.gz` | `game-standalone-macos-arm64.tar.gz` |
| Standalone avec FFmpeg | `game-standalone-ffmpeg-windows-x64.tar.gz` | `game-standalone-ffmpeg-macos-arm64.tar.gz` |

Les modèles correspondent à la version complète de l’éditeur, y compris son numéro de correctif. Si la release ou le modèle correspondant n’a pas été publié, **Nouveau projet** signale que le modèle est indisponible.

Les modèles de projet téléchargés sont mis en cache sous `~/Ludork/Templates/v<base-version>/` pour la validation et la réutilisation hors ligne, sous Windows comme sous macOS, indépendamment du répertoire d’installation (consultez [Répertoire de données utilisateur](<../Guide de l’éditeur/Page d’accueil, espace de travail et raccourcis.md#répertoire-de-données-utilisateur>) pour le chemin natif). Les modèles de développement embarqués sont des entrées en lecture seule.

**Nouveau projet** affiche la progression du téléchargement ou de la copie, ainsi que la progression de l’extraction. Sélectionner **Annuler** ou fermer la fenêtre pendant la création annule l’opération et supprime le projet inachevé et les fichiers de téléchargement ; les entrées de cache terminées et valides restent en cache pour une utilisation ultérieure.

**Nouveau projet** crée toujours la version de projet correspondant à la version `major.minor` de l’éditeur (par exemple `v1.0` pour tout éditeur `1.0.x`) et ne propose aucune option de création dans une version plus ancienne. L’ouverture de projets plus anciens pris en charge est gérée par le [contrôle de version du projet](<../Guide de l’éditeur/Paramètres du projet et organisation des ressources.md#mainproj>).

## Option FFmpeg

**Activer la lecture vidéo (FFmpeg)** ajoute la lecture locale des fichiers MOV et MP4 avec vidéo H.264 et audio AAC, ce qui augmente la taille du jeu compilé. Les autres codecs, la lecture en réseau et l’accélération matérielle ne sont pas inclus.

Windows, Linux et macOS utilisent des bibliothèques FFmpeg partagées, tandis qu’iOS, HarmonyOS, Android et WebGL utilisent des bibliothèques statiques. Les exigences de distribution, y compris les éléments de réédition de liens LGPL pour les compilations statiques, sont détaillées dans `Licenses/FFmpeg/README.md`. Sur macOS, sélectionner FFmpeg affiche un avis de compatibilité.

## Cibles des modèles

- L’option **Inclure le serveur** est réservée aux projets **C++ Source** et décochée par défaut. Installez Node.js 24 ou une version ultérieure et npm pour activer la case. Le nom du dossier du projet doit être valide et tenir sur 64 octets UTF-8 au maximum, sans barre oblique, barre oblique inverse ni caractère de contrôle. Si vous cochez cette case, l’éditeur conserve `Server/` et son lien vers les [modules Lua partagés](<../Serveur simple/Déploiement et paramètres de l’éditeur.md#modules-lua-partagés>), ajoute les modules serveur du modèle de jeu choisi et active [Exécuter le serveur local](<../Serveur simple/Déploiement et paramètres de l’éditeur.md#configurer-le-client-de-développement>). Sinon, l’éditeur ignore le lien et les modules serveur, puis supprime `Server/` du nouveau projet après avoir copié ou extrait le modèle de base.
- **Options d’empaquetage :** La compilation des scripts, le chiffrement des shaders, le chiffrement des données, le chiffrement des sauvegardes et **Archiver Assets, Data et Scripts (.ldpak)** sont des options d’empaquetage, et non des types de modèles. Consultez [Exécution, débogage et empaquetage](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md>) pour le comportement complet de ces options.
- **Sorties générées exclues :** Les modèles omettent les modules Lua et les déclarations issus des données générales, des animations et des particules, ainsi que les fichiers exportés pour l’UI et la localisation (`Scripts/Internal/UI/`, `Scripts/stub/Internal/UI/`, `Scripts/stub/Internal/UIWindows/`, les fichiers Lua de locale générés et `EditorCache/ProjectExport.json`, tous listés dans `.gitignore`) et les fichiers `Data/RuntimeSettings.json`/`.ldc` de distribution. **C++ Source** omet également `build-web` et `dist`. Exécutez **Exporter** pour générer les fichiers Lua du projet.
- **Sources créées incluses :** Les modèles incluent les JSON UI, les graphes de matériaux créés sous `Data/Materials`, les Controllers et déclarations écrits à la main, `Scripts/Source/Locale/Core.lua`, les données générales au format JSON, les deux fichiers Lua du gestionnaire de variables et les déclarations de liaisons natives. Ils conservent les graphes modifiables avec leur `compiledContent` exporté et incluent `Data/DefaultMaterial.json`.
- **Déclarations pour les outils de langage :** Les modèles incluent `Scripts/stub/**/*.d.lua` pour les outils de langage Lua ; ces déclarations sont retirées des [paquets de jeu](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md#sorties-non-archivées-et-archivées>).

Les textes de licence du runtime se trouvent dans `Licenses` (les variantes FFmpeg incluent aussi `Licenses/FFmpeg`), et les notices des ressources sont placées à côté de celles-ci. L’empaquetage copie les textes de licence disponibles, mais il incombe au distributeur d’en vérifier l’exhaustivité.
