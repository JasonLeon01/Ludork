# Modèles de projet

Choisissez le type de projet adapté à votre plateforme, puis le contenu initial du jeu. Tous les modèles de jeu prennent en charge les projets Standalone et C++ Source, avec ou sans FFmpeg.

## Référence des modèles

Sous **Type de projet**, sélectionnez **Standalone** ou **C++ Source**. La liste horizontale **Modèle de jeu** permet de choisir séparément le contenu de départ. **Vide** est sélectionné par défaut. Il comprend un écran titre avec nouvelle partie, chargement et paramètres, des fenêtres de sauvegarde et de chargement et une carte vide en plein écran où se tient un Blueprint de joueur immobile. [**Tour magique**](<../Modèles de jeu/Tour magique/Vue d’ensemble.md>) fournit la tour jouable, les déplacements, les combats, l’inventaire, les boutiques et l’interface de carte. [**Tir en barrage**](<../Modèles de jeu/Tir en barrage.md>) ajoute un jeu de tir à défilement vertical jouable sur deux niveaux avec déplacement libre, bonus d’arme temporaires et combats de boss.

Les deux types de projets proposent l’option [Installer le guide de développement avec l’IA et la configuration MCP](<../Guide de l’éditeur/Connecter des outils d’IA avec MCP.md#connecter-un-projet>). Laissez-la désactivée pour omettre les consignes, les exemples de requêtes et les paramètres locaux des clients.

Saisissez un nom de projet pour le nouveau répertoire et, séparément, un **APP_NAME** obligatoire pour le jeu. `APP_NAME` identifie le [répertoire de données utilisateur](<../Guide de l’éditeur/Paramètres du projet et organisation des ressources.md#configuration-du-jeu>) et l’[application empaquetée](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md#empaquetage>) du jeu ; choisissez un nom réservé à ce jeu. Une valeur vide ou invalide maintient **Créer** désactivé, et renommer le répertoire du projet ne change pas `APP_NAME`.

Lors de la création du projet, `APP_NAME` est substitué dans le fichier `Scripts/Entry.lua.in` du modèle, ce qui produit un fichier `Scripts/Entry.lua` ordinaire et modifiable, sans le modèle `.in`. Les modifications ultérieures du nom de l’application se font dans la déclaration statique `local APP_NAME` de `Scripts/Entry.lua`.

Pour développer les modèles dans le dépôt du moteur, modifiez `Game/Scripts/Entry.lua.in`. Le fichier local `Game/Scripts/Entry.lua`, ignoré par Git, utilise le nom d’application `LudorkSample`. La commande `python tools/create_game_templates_local.py` génère dans `.GameTemplatesLocal/` les projets des modèles Vide, Tour magique et Tir en barrage, avec les noms `LudorkSample_EMPTY`, `LudorkSample_MOTA` et `LudorkSample_STG`. Chacun dispose ainsi de son propre répertoire de réglages et de sauvegardes.

Les exemples du dépôt activent par défaut l’option [Exécuter le serveur local](<../Serveur simple/Déploiement et paramètres de l’éditeur.md#configurer-le-client-de-développement>). Chaque exemple conserve sa propre copie des sources et des données locales dans `Server/`, avec `Server/lua/Common` lié au répertoire `Scripts/Common` de cet exemple. Si vous désactivez cette option dans l’éditeur, la mise à jour des exemples conserve votre choix.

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

Pour le serveur facultatif, l’éditeur cherche d’abord `Server/` dans le dépôt, puis `Templates/Server/` dans le paquet ; en leur absence, il utilise le même cache et le même téléchargement GitHub Release qu’un éditeur de version stable.

Les archives C++ Source sont communes aux deux plateformes, tandis que les archives Standalone contiennent les exécutables propres à chaque plateforme. Le [modèle source du serveur](<../Serveur simple/Déploiement et paramètres de l’éditeur.md#obtenir-le-paquet-du-serveur>) utilise `tar.gz` sur les deux plateformes et partage le cache de version décrit ci-dessous.

| Modèle | Windows x64 | macOS ARM64 |
|---|---|---|
| C++ Source | `game-source.tar.gz` | `game-source.tar.gz` |
| C++ Source avec FFmpeg | `game-source-ffmpeg.tar.gz` | `game-source-ffmpeg.tar.gz` |
| Standalone | `game-standalone-windows-x64.tar.gz` | `game-standalone-macos-arm64.tar.gz` |
| Standalone avec FFmpeg | `game-standalone-ffmpeg-windows-x64.tar.gz` | `game-standalone-ffmpeg-macos-arm64.tar.gz` |

Les modèles correspondent à la version complète de l’éditeur, y compris son numéro de correctif. Si la release ou le modèle correspondant n’a pas été publié, **Nouveau projet** signale que le modèle est indisponible.

Les modèles de jeu et de serveur téléchargés sont mis en cache sous `~/Ludork/Templates/v<base-version>/` pour la validation et la réutilisation hors ligne, sous Windows comme sous macOS, indépendamment du répertoire d’installation (consultez [Répertoire de données utilisateur](<../Guide de l’éditeur/Page d’accueil, espace de travail et raccourcis.md#répertoire-de-données-utilisateur>) pour le chemin natif). Les modèles de développement embarqués sont des entrées en lecture seule.

**Nouveau projet** affiche la progression du téléchargement ou de la copie, ainsi que la progression de l’extraction. Sélectionner **Annuler** ou fermer la fenêtre pendant la création annule l’opération et supprime le projet inachevé et les fichiers de téléchargement ; les entrées de cache terminées et valides restent en cache pour une utilisation ultérieure.

**Nouveau projet** crée toujours la version de projet correspondant à la version `major.minor` de l’éditeur (par exemple `v1.0` pour tout éditeur `1.0.x`) et ne propose aucune option de création dans une version plus ancienne. L’ouverture de projets plus anciens pris en charge est gérée par le [contrôle de version du projet](<../Guide de l’éditeur/Paramètres du projet et organisation des ressources.md#mainproj>).

## Option FFmpeg

**Activer la lecture vidéo (FFmpeg)** ajoute la lecture locale des fichiers MOV et MP4 avec vidéo H.264 et audio AAC, ce qui augmente la taille du jeu compilé. Les autres codecs, la lecture en réseau et l’accélération matérielle ne sont pas inclus.

Windows, Linux et macOS utilisent des bibliothèques FFmpeg partagées, tandis qu’iOS, HarmonyOS, Android et WebGL utilisent des bibliothèques statiques. Les exigences de distribution, y compris les éléments de réédition de liens LGPL pour les compilations statiques, sont détaillées dans `Licenses/FFmpeg/README.md`. Sur macOS, sélectionner FFmpeg affiche un avis de compatibilité.

## Cibles des modèles

- **Inclure le serveur :** Réservé aux projets **C++ Source** et décoché par défaut (installez Node.js 24 ou plus récent et npm pour activer la case). Le nom du dossier du projet doit être un nom de répertoire valide de 64 octets UTF-8 au maximum, sans barre oblique, barre oblique inverse ni caractère de contrôle. Lors de la création, l’éditeur copie les sources du serveur de base dans `Server/`, y superpose les modules serveur du modèle choisi, crée un lien vers les [modules Lua partagés](<../Serveur simple/Déploiement et paramètres de l’éditeur.md#modules-lua-partagés>) et active [Exécuter le serveur local](<../Serveur simple/Déploiement et paramètres de l’éditeur.md#configurer-le-client-de-développement>) pour le projet.
- **Options d’empaquetage :** La compilation des scripts, le chiffrement des shaders, le chiffrement des données, le chiffrement des sauvegardes et **Archiver Assets, Data et Scripts (.ldpak)** sont des options d’empaquetage, et non des types de modèles. Consultez [Exécution, débogage et empaquetage](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md>) pour le comportement complet de ces options.
- **Sorties générées exclues :** Les modèles omettent les modules Lua et les déclarations issus des données générales, des animations et des particules, ainsi que les fichiers exportés pour l’UI et la localisation (`Scripts/Internal/UI/`, `Scripts/stub/Internal/UI/`, `Scripts/stub/Internal/UIWindows/`, les fichiers Lua de locale générés et `EditorCache/ProjectExport.json`, tous listés dans `.gitignore`), les caches de matériaux et les fichiers `Data/RuntimeSettings.json`/`.ldc` de distribution. **C++ Source** omet également `build-web` et `dist`. Exécutez **Exporter** pour générer les fichiers Lua du projet. Le jeu [prépare les matériaux à l’initialisation](<../Guide de l’éditeur/Matériaux.md#génération-à-lexécution>).
- **Sources créées incluses :** Les modèles incluent les JSON UI, les graphes de matériaux créés sous `Data/Materials`, les Controllers et déclarations écrits à la main, `Scripts/Source/Locale/Core.lua`, les données générales au format JSON et les deux fichiers Lua du gestionnaire de variables, les déclarations de liaisons natives et le fichier optionnel `Data/MaterialCombinations.json` pour les [combinaisons de matériaux supplémentaires](<../Guide de l’éditeur/Matériaux.md#combinaisons-de-matériaux>) (combinées à l’initialisation avec les combinaisons des cartes).
- **Déclarations pour les outils de langage :** Les modèles incluent `Scripts/stub/**/*.d.lua` pour les outils de langage Lua ; ces déclarations sont retirées des [paquets de jeu](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md#sorties-non-archivées-et-archivées>).

Les textes de licence du runtime se trouvent dans `Licenses` (les variantes FFmpeg incluent aussi `Licenses/FFmpeg`), et les notices des ressources sont placées à côté de celles-ci. L’empaquetage copie les textes de licence disponibles, mais il incombe au distributeur d’en vérifier l’exhaustivité.
