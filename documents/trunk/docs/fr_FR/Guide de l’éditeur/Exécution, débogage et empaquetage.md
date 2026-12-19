# Exécution, débogage et empaquetage

Compilez, exportez, exécutez, déboguez en direct et empaquetez vos projets Ludork depuis la barre d’outils principale de l’éditeur ou les outils en ligne de commande. Ce guide couvre les compilations pour le bureau, le mobile et WebGL, la gestion des compilateurs Windows, le rechargement à chaud de Lua et la signature pour la publication.

## Compiler, exporter et lancer

La barre d’outils principale ordonne ses actions de travail ainsi : **Compiler → Exporter → Lancer**. Les projets Standalone masquent **Compiler**.

| Action | Rôle | Quand l’exécuter |
|---|---|---|
| **Compiler** | Enregistre le projet et compile l’exécutable Debug, les liaisons natives et le runtime d’aperçu sans lancer le jeu. | Projets C++ Source avant le premier lancement, et après toute modification du C++ natif ou des liaisons. |
| **Exporter** | Enregistre le projet, exécute les hooks d’exportation des extensions et génère les modules Lua, leurs déclarations et les programmes de matériaux à partir des données enregistrées. | Avant le premier lancement et après toute modification des Blueprints, des matériaux, des fonctions communes, des métadonnées de nœuds, des données générales, des animations, des particules, des ressources UI, des classeurs de localisation, des fichiers exportés ou du générateur. |
| **Lancer** / **Arrêter** | Lance le jeu après validation. Devient **Arrêter** pendant la préparation ou l’exécution pour annuler la préparation ou mettre fin au jeu. | Après la première exportation réussie (et la compilation Debug pour C++ Source). |

Une compilation CMake directe n’active pas **Lancer** ; compilez la version Debug via **Compiler** ou `ludork-build native-build`. Une exportation échouée ou annulée ne compte pas comme une exportation réussie, et tout échec d’exportation bloque **Lancer**, l’empaquetage du jeu et la conversion Standalone jusqu’à ce que la première erreur de validation, de hook ou de génération soit résolue.

- **Enregistrer** écrit les modifications dans les fichiers source du projet, y compris les deux fichiers Lua du gestionnaire de variables. **Exporter** actualise les modules Lua et intègre le code généré aux fichiers JSON correspondants. Voir [Compilation des Blueprints](<../Scripts Lua et Blueprint/Scripts Blueprint/Flux d’exécution, événements et variables.md#compilation-des-blueprints>).
- Pour effectuer une exportation complète en ligne de commande, enregistrez les fichiers source puis lancez `Ludork --export-project <répertoire-du-projet>`. La commande exécute les hooks configurés et consigne le résultat en cas de succès. La commande de bas niveau `ui-assets generate` produit uniquement les fichiers UI.
- Pour lancer les opérations sur les données enregistrées depuis un client d’IA et consulter les journaux, voir [Exécuter un projet avec MCP](<Connecter des outils d’IA avec MCP.md#exécuter-un-projet>).
- **Matériaux et aperçus :** l’exportation génère le GLSL de chaque matériau ; voir [Exportation des matériaux](<Matériaux.md#exportation-des-matériaux>). La configuration du runtime d’aperçu est traitée dans [PreviewHost : compilation, publication et dépannage](<../PreviewHost/Compilation, publication et dépannage.md>).

### Préparation automatique à l’ouverture du projet

À l’ouverture d’un projet C++ Source, l’éditeur vérifie les liaisons natives générées, les sorties de compilation et d’aperçu, ainsi que les fichiers exportés à partir des données du projet et de l’UI, ainsi que ceux produits par les extensions, avant de valider les données du projet. Des fichiers ou des enregistrements de préparation manquants déclenchent automatiquement une compilation Debug suivie d’une exportation à partir des fichiers déjà présents sur le disque, sans enregistrer les données du projet partiellement chargées.

Si ces fichiers sont présents et que la dernière exportation a réussi, l’éditeur répare un champ `compiledContent` absent ou endommagé en relançant uniquement **Exporter**, dès lors que les entrées et dépendances sur disque correspondent toujours à cette exportation. Si vous avez modifié un graphe ou une dépendance, ouvrez le projet puis lancez **Exporter** manuellement lorsque vous êtes prêt. Si la compilation native est à jour et que la dernière exportation a réussi, une erreur d’analyse d’un matériau ne déclenche pas à elle seule la commande **Compiler**.

Une boîte de dialogue de progression suit l’étape en cours, et les journaux complets sont écrits dans `~/Ludork/Log/<project-key>/Ludork.log` (indexés par le chemin absolu du projet).

Si la compilation d’un Blueprint ou d’un graphe de matériau échoue lors de l’exportation automatique, l’éditeur signale l’erreur et ouvre le projet pour vous permettre de corriger le graphe et de relancer l’exportation. Il ignore les fichiers JSON de matériau illisibles sans les modifier. Une défaillance des outils de compilation ou d’exportation interrompt l’ouverture et affiche le chemin du journal.

De simples modifications des sources ne déclenchent pas de recompilation automatique à l’ouverture. Supprimer `EditorCache` déclenche une nouvelle préparation à la prochaine ouverture pour les projets C++ Source ; les projets Standalone exigent une exportation explicite avant le lancement.

Si les fichiers générés existent mais que des champs de Blueprint ou des surcharges d’acteurs sur la carte échouent à la validation de schéma, l’éditeur propose **Reconstruire et exporter le projet**. Confirmez pour recompiler, exporter, recharger et valider une nouvelle fois ; choisissez **Annuler** pour quitter l’application. Les erreurs qui persistent après cette tentative apparaissent dans la boîte de dialogue standard de données invalides, sans répéter l’invite. Un JSON invalide à lui seul ne déclenche pas cette récupération.

### Lancement incrémental, verrous et modes de fenêtre

Après la première compilation et exportation réussies, **Lancer** propose **Compiler et lancer** ou **Exporter et lancer** lorsque les fichiers concernés ont changé ; annuler ou faire échouer l’une de ces étapes abandonne le lancement. Les modifications de Lua, de JSON UI, de données de jeu et de localisation n’exigent aucune compilation native.

- **Verrous d’édition :** la préparation de la compilation, de l’exportation et du lancement désactive le déclenchement répété des actions, l’édition des documents ouverts, Annuler/Rétablir et les raccourcis d’édition jusqu’à la fin. La sortie normale, l’annulation et les échecs rétablissent l’édition ; fermer le projet annule la préparation en cours.
- **Suivi de la progression :** un indicateur animé apparaît sur la barre d’outils pendant la préparation, la compilation, l’exportation et l’empaquetage (survolez-le pour voir l’étape en cours) sans quitter l’onglet actif ; ouvrez **Console** manuellement pour consulter les journaux. L’enregistrement et les vérifications de références utilisent la [boîte de dialogue de progression de l’édition](<Page d’accueil, espace de travail et raccourcis.md#édition-et-enregistrement>) partagée.
- **Fenêtre indépendante :** ouvre une fenêtre de jeu distincte tout en gardant la carte ou le monde sélectionné visible dans l’éditeur. Les verrous d’édition s’appliquent pendant l’exécution du jeu, sauf si **Débogage en direct** a été activé avant le lancement ; Console, Moniteur de performances et Aide restent disponibles.
- **Mode intégré (Windows uniquement) :** affiche le runtime à l’intérieur de l’éditeur et verrouille la disposition de la fenêtre d’affichage du jeu. Les autres plateformes utilisent toujours une fenêtre indépendante. Si le handle de fenêtre intégrée Windows n’est pas disponible, l’opération échoue avec `EmbeddedHandleUnavailable`.

## Compilateur du projet Windows

Les projets C++ Source Windows enregistrent leur compilateur natif dans [Main.proj](<Paramètres du projet et organisation des ressources.md#mainproj>). Cliquez sur la flèche à côté de **Compiler** et choisissez **Changer le compilateur du projet**. Le même sélecteur apparaît dans **Nouveau projet**, lors de l’empaquetage pour Windows et lors de la conversion de Source en Standalone sous Windows. Les projets Standalone n’exigent ni n’affichent de sélection de compilateur.

### Chaînes d’outils prises en charge et détection

| Chaîne d’outils | Détection et exigences |
|---|---|
| **MSVC** | Exige les outils de compilation C++ de Visual Studio 2022 (y compris les installations Build Tools), pas l’IDE seul. |
| **MinGW** | Détecté depuis les données utilisateur Ludork (avec la source indiquée entre parenthèses) et les variables `PATH` utilisateur et système enregistrées. N’exige aucune version précise de GCC, bibliothèque d’exécution C, modèle de threads ou modèle d’exceptions. |
| **LLVM Clang** | Détecté depuis les variables `PATH` utilisateur et système enregistrées. Utilise `clang-cl.exe` ciblant Windows x64 avec l’ABI MSVC (à installer séparément ; l’éditeur ne propose aucune action de téléchargement). Consultez [Compiler le projet](<../Développement C++ natif/Compilation et organisation des modules.md#compiler-le-projet>) pour les outils requis. |

Survolez une entrée de la liste pour voir le chemin de son exécutable ; chaque compilateur n’apparaît qu’une fois. Un MinGW ou LLVM Clang valide configuré pour le projet reste sélectionnable même s’il est retiré du `PATH`. L’énumération lit les chemins, les versions et les architectures cibles sans initialiser d’environnement de compilation ni compiler de programme de test. La création du projet, les changements de compilateur et les compilations valident la chaîne d’outils et ses dépendances ; MinGW et LLVM Clang doivent pouvoir compiler et exécuter un programme C++20.

**Nouveau projet** et **Changer le compilateur du projet** proposent tous deux **Obtenir MinGW**, même lorsqu’un autre compilateur est installé. Cette action télécharge la version figée [WinLibs UCRT GCC 14.2.0, 64 bits, threads POSIX, SEH](https://github.com/brechtsanders/winlibs_mingw/releases/download/14.2.0posix-19.1.1-12.0.0-ucrt-r2/winlibs-x86_64-posix-seh-gcc-14.2.0-mingw-w64ucrt-12.0.0-r2.7z) dans `~/Ludork/Toolchains/WinLibs-14.2.0-ucrt-r2/mingw64/`, vérifie son SHA-256, l’extrait, la valide et actualise la liste.

Une installation valide affiche **MinGW installé**. L’annulation ou l’échec ne supprime que les fichiers de téléchargement et d’extraction inachevés, en conservant toute installation existante pour pouvoir réessayer. Le téléchargement ne change pas le compilateur d’un projet existant et ne modifie pas le `PATH` système ou utilisateur.

### Changement de compilateur et sorties de compilation

Changer le compilateur d’un projet existant (y compris via **Empaqueter le projet** ou entre deux installations du même compilateur) est indisponible pendant une compilation, une exportation ou un empaquetage, et exige une seconde confirmation affichant les deux choix. L’annulation n’arrête aucun processus, ne supprime aucun fichier et n’enregistre rien. La sélection initiale dans un nouveau projet et la resélection du compilateur actif ne demandent pas de confirmation de nettoyage.

1. Après confirmation, l’éditeur arrête le jeu du projet et tous les hôtes d’aperçu, attend la libération des processus et des handles de fichiers, et interdit tout redémarrage pendant le nettoyage.
2. Il invalide les enregistrements de compilation native et d’aperçu, et supprime le cache CMake du bureau Windows, les objets natifs intermédiaires, les sorties de compilation des dépendances, le lanceur et les binaires Debug/Release. Les sources, les ressources, les sauvegardes, les paquets de distribution existants et les répertoires de compilation des autres plateformes restent intacts.
3. Le nouveau compilateur n’est écrit dans `Main.proj` qu’après un nettoyage réussi. Un changement normal exige une nouvelle exécution de **Compiler** ; un changement confirmé via **Empaqueter le projet** poursuit la compilation et l’empaquetage avec le nouveau compilateur. L’aperçu reprend dès que les nouvelles sorties de compilation sont valides.

> **Avertissement :** si un fichier verrouillé ou une erreur interrompt le nettoyage, l’éditeur signale le chemin sans mettre fin à des applications sans rapport avec le projet ; fermez l’application qui détient le fichier et réessayez. En cas d’échec du nettoyage ou de l’enregistrement, `Main.proj` conserve le compilateur précédent, mais les sorties de compilation supprimées ne sont pas restaurées et doivent être recompilées. Fermer la boîte de dialogue après le début du nettoyage ne permet pas de contourner ces vérifications ni de poursuivre l’empaquetage.

Tous les compilateurs partagent les mêmes chemins de sortie : `build` (CMake), `bin/Debug` et `bin/Release` (exécutable et bibliothèques du runtime), et `build/launcher/<configuration>/Main.exe` (lanceur du paquet).

L’identité du compilateur fait partie de l’état de compilation : lorsque le compilateur configuré ne correspond pas à un cache existant, l’éditeur déclenche la même confirmation et le même nettoyage, tandis que les compilations en ligne de commande échouent au lieu de changer silencieusement de compilateur ou de supprimer des fichiers. Consultez [Compiler le projet](<../Développement C++ natif/Compilation et organisation des modules.md#compiler-le-projet>).

## Connexions au serveur

Dans un projet C++ Source créé avec **Inclure le serveur**, cliquez sur la flèche à côté de **Compiler** pour activer ou désactiver [Exécuter le serveur local](<../Serveur simple/Déploiement et paramètres de l’éditeur.md#configurer-le-client-de-développement>) (coché par défaut ; recompilez la version Debug après toute modification). Pour un paquet de jeu ou une conversion Standalone, [Activer le serveur Ludork](<../Serveur simple/Déploiement et paramètres de l’éditeur.md#configurer-un-client-empaqueté>) configure séparément la connexion du client Release.

## Débogage en direct

Activez **Édition → Outils de développement et paramètres → Débogage en direct** avant de cliquer sur **Lancer** pour modifier la carte en cours d’exécution directement depuis l’éditeur. Cette préférence est désactivée par défaut, ne peut pas être modifiée pendant la préparation ou l’exécution et exige **Fenêtre indépendante** (le passage en mode intégré la décoche et la désactive). La préparation, la compilation et l’exportation conservent les verrous d’édition standard.

Pendant l’exécution, l’éditeur suit la carte ordinaire actuelle du joueur ou l’enfant actif du monde composite ; le changement manuel de carte est désactivé. Les trous du monde, les cartes en cours de chargement, les scènes sans joueur actif et les sessions déconnectées sont en lecture seule.

**Explorateur de fichiers** permet uniquement de parcourir et de localiser les ressources (la création, le renommage, le déplacement, la suppression et l’édition des fichiers du projet sont désactivés). Consultez [Aperçus de carte et de monde](<../PreviewHost/Aperçus de carte et de monde.md#options-de-la-fenêtre-daffichage>) pour les règles d’affichage de la fenêtre d’affichage en direct.

| Zone | Autorisé en débogage en direct | Verrouillé / lecture seule |
|---|---|---|
| **Tuiles** | Peindre, effacer, échantillonner et remplir sur les calques modifiables (même pinceau que pour l’[édition des cartes du projet](<Tilesets, AutoTiles et cartes.md#calques-et-peinture>)). | Structure des calques, visibilité, affectation des tilesets, propriétés de la carte, placements dans le monde et calques masqués. |
| **Acteurs** | Sélectionner et supprimer des acteurs en direct (y compris le joueur, les acteurs créés à l’exécution et les acteurs enfants) ; déplacer les acteurs de premier niveau (annule les itinéraires de déplacement actifs). | Ajout, collage ou duplication d’acteurs ; déplacement direct des acteurs enfants (y compris via les coordonnées de **Infos acteur**). |
| **Infos acteur** | Inspecter les valeurs et modifier les variables ordinaires, y compris `Optional[T]` lorsque `T` est pris en charge (`nil` accepté ; une valeur non nil doit correspondre au type déclaré). | **Composants**, classe parente, identité Blueprint et étiquettes de carte. |

- **Synchronisation en direct :** les positions, créations, destructions et valeurs inspectées des acteurs suivent le jeu en cours d’exécution. La suppression exécute la destruction normale de l’acteur et ses callbacks de cycle de vie. Les acteurs masqués suivent les [règles d’aperçu de carte](<../PreviewHost/Aperçus de carte et de monde.md#aides-pour-les-acteurs-et-les-calques>).
- **Acteurs enfants :** **Organiseur du monde** imbrique les enfants sous leurs parents actuels. Cliquer sur un enfant dans la carte ou le faire glisser sélectionne et déplace son propriétaire de premier niveau et ses descendants. Sélectionnez un enfant dans **Organiseur du monde** pour inspecter ou modifier ses variables ordinaires, ou pour le supprimer via son cycle de vie normal.
- **Portée de la session :** les modifications en direct n’ont pas d’Annuler/Rétablir et ne modifient jamais les documents du projet ni ne les marquent comme non enregistrés. Les changements appartiennent à l’instance de carte ou d’acteur en direct (y compris les instances de monde dormantes) et ne sont pas rejoués sur les instances reconstruites, qui utilisent les définitions du projet et la persistance standard du gameplay.

> **Remarque :** les sauvegardes du jeu fonctionnent normalement pendant le débogage en direct et peuvent conserver l’état de gameplay modifié par les modifications en direct. Le débogage en direct protège les données sources du projet, pas les emplacements de sauvegarde.

L’arrêt, la sortie normale ou l’échec du lancement restaure la vue de la carte du projet et la sélection antérieure au lancement, et supprime les instantanés temporaires. Le jeu dans une **Fenêtre indépendante** continue de s’exécuter lorsque l’éditeur a le focus.

## Recharger Lua pendant l’exécution

Pour recharger à chaud les fonctions Lua sans redémarrer le jeu :

1. Enregistrez les fichiers sources Lua modifiés dans votre éditeur externe.
2. Saisissez `$r` dans **Console** et appuyez sur `Enter` ou cliquez sur **Envoyer**.

Le rechargement à chaud met à jour les fonctions existantes en préservant la scène, les objets et l’état du runtime. Le jeu doit être lancé depuis l’éditeur avec des sources Lua non archivées. La Console indique le résultat ; des modifications de structure de données ou de modules peuvent exiger un redémarrage. Consultez [Rechargement à chaud de Lua](<../Scripts Lua et Blueprint/Runtime Lua et modules.md#rechargement-à-chaud-de-lua>).

## Empaquetage

Choisissez **Fichier → Empaqueter le projet** et sélectionnez une cible dans la liste de gauche.

| Système hôte | Cibles disponibles |
|---|---|
| **Windows** | Windows, [Linux](#linux) (C++ Source avec WSL2), Android (C++ Source avec Android Studio), WebGL (navigateur ; C++ Source), Projet autonome (C++ Source), Serveur (C++ Source avec **Inclure le serveur**) |
| **macOS** | macOS, iOS (C++ Source), HarmonyOS (C++ Source avec DevEco Studio), Android (C++ Source avec Android Studio), WebGL (navigateur ; C++ Source), Projet autonome (C++ Source), Serveur (C++ Source avec **Inclure le serveur**) |

**WebGL (navigateur)** apparaît juste au-dessus de [la conversion en projet Standalone](#convertir-un-projet-source-en-projet-standalone). Les paquets de jeu proposent les paramètres de version de publication et de compilation Lua, les projets C++ Source ajoutent une intégration facultative au serveur, et les cibles de jeu natives prennent en charge le chiffrement et l’archivage `.ldpak`.

Sélectionnez [Serveur](<../Serveur simple/Déploiement et paramètres de l’éditeur.md#obtenir-le-paquet-du-serveur>) pour produire une archive de déploiement à partir des sources du serveur enregistrées sur disque. Choisissez deux ports libres et distincts sur l’hôte de déploiement pour **Port du jeu** et **Port d’administration**. Cette cible ignore l’enregistrement du client, l’exportation et les hooks avant empaquetage. Elle utilise Node.js 24 ou plus récent et npm sans nécessiter de compilateur ni de signature côté client, et sa version de publication ne s’applique qu’à cette archive sans modifier les préférences d’empaquetage du jeu.

Dans le volet droit, la section supérieure liste dans l’ordre les options applicables à la cible sélectionnée : **Version de publication**, **Chiffrer les données du jeu**, l’archivage `.ldpak`, **Activer le serveur Ludork**, **Activer le joystick virtuel** et l’export vers l’appareil ([WebGL](#webgl) affiche **Compiler les scripts avec luac** juste sous la version, et les cibles exigeant un compilateur Windows affichent son sélecteur à côté des paramètres de publication). Lorsqu’elle est prise en charge, la signature de la plateforme se trouve dans une section distincte en dessous et se déploie lorsqu’elle est cochée. Changer de cible conserve les saisies effectuées pendant la session en cours, tandis que **Confirmer** n’applique que les paramètres de la cible sélectionnée et ouvre la fenêtre du journal de compilation (un indicateur animé s’affiche jusqu’à la fin ou l’échec, puis **Fermer** devient disponible).

**Activer le joystick virtuel** est disponible lors de l’empaquetage d’un jeu C++ Source pour Android, iOS, HarmonyOS ou WebGL ; cette option active le [joystick à l’écran](<../Scripts Lua et Blueprint/Gameplay par défaut/Fenêtres, menus, entrées et contrôles.md#joystick-virtuel>) dans les lecteurs mobiles (téléphones et tablettes sur HarmonyOS) ainsi que dans les navigateurs de bureau et mobiles. La case se réinitialise à l’état décoché à chaque ouverture de **Empaqueter le projet**. En ligne de commande, passez `--enable-virtual-joystick` à `android-pack`, `ios-pack`, `harmony-pack` ou `web-pack` pour cette compilation.

Sur iOS, HarmonyOS et Android, cocher l’option d’export vers l’appareil vérifie immédiatement la présence d’un appareil compatible connecté ; si aucun appareil n’est prêt, l’éditeur décoche et désactive cette case sans afficher d’alerte jusqu’à la réouverture de **Empaqueter le projet**.

### Prérequis, identité et hooks

- **Vérification Xcode sur macOS :** sur macOS, les projets C++ Source exigent une [installation complète de Xcode](<../Premiers pas/Modèles de projet.md#référence-des-modèles>) pour macOS, iOS et la conversion Standalone. La fenêtre Empaqueter le projet vérifie une seule fois à l’ouverture ; en son absence, ces cibles affichent **Obtenir Xcode** à la place de **Confirmer** (ce qui ouvre Xcode sur le Mac App Store sans enregistrer ni empaqueter). Fermez puis rouvrez la fenêtre Empaqueter le projet après l’installation pour relancer la vérification ; changer de cible ou redonner le focus à la fenêtre ne la répète pas. Les projets Standalone existants, Android et HarmonyOS ignorent cette vérification.
- **Validation de `APP_NAME` :** les paquets de jeu exigent un script d’entrée valide et un modèle compatible. `Scripts/Entry.lua` (initialisé par [Nouveau projet](<../Premiers pas/Modèles de projet.md#référence-des-modèles>)) doit contenir un unique `local APP_NAME` de premier niveau, sous forme de littéral de chaîne statique non vide et sans réaffectation, qui se décode selon les règles Lua en UTF-8 valide et constitue un seul nom de répertoire (ni `.` ni `..`, et sans `/`, `\`, `:` ni caractères de contrôle).
  - Les erreurs de syntaxe (chaînes mal formées, commentaires longs ou littéraux numériques) indiquent le fichier, la ligne et la colonne. La fenêtre Empaqueter le projet vérifie à l’ouverture et à la prise de focus ; une valeur manquante, invalide ou calculée désactive **Confirmer** (survolez pour connaître la raison).
- **Nom affiché et identité :** les noms affichés sur Linux, macOS et mobile utilisent la valeur brute de `title.value` dans `Data/Configs/System.json` (non vide, sans caractères de contrôle ; les clés de localisation ne sont pas résolues). `APP_NAME` fournit les identifiants stables d’application et de bundle ainsi que le préfixe de nom de fichier assaini `<game-name>`. Changer le titre ou la version préserve l’identité de l’installation ; changer `APP_NAME` peut exiger une nouvelle configuration de signature ou d’approvisionnement.
- **Exportation et hooks :** l’empaquetage du jeu et la conversion Standalone exécutent chacun une exportation complète (y compris les hooks d’exportation et la génération des modules du projet). L’empaquetage du jeu exécute ensuite les hooks avant empaquetage (la conversion Standalone les ignore ; l’extension officielle Locale Tools n’utilise son hook avant empaquetage que pour exclure `Data/Locale`). L’exécution et l’empaquetage en ligne de commande consomment les fichiers déjà exportés sans exécuter d’exportation.
- **Copie de préparation :** après l’exportation, la conversion en bytecode, le chiffrement et l’archivage s’appliquent uniquement à la copie de préparation. Les règles du registre d’aperçu figurent dans [Règles d’empaquetage PreviewHost](<../PreviewHost/Compilation, publication et dépannage.md#modèles-modifiables-et-paquets-finaux>).
- **Remplacement des ressources mobiles :** Android, HarmonyOS et iOS ne remplacent les ressources de compilation préparées qu’après la réussite de la conversion et de la validation. Un échec ou une annulation avant cette étape conserve les ressources précédentes ; un échec pendant le remplacement qui ne peut pas les restaurer signale le répertoire de récupération conservé ; une annulation ou un échec de nettoyage après coup conserve les nouvelles ressources (aucun retour en arrière) et signale tout répertoire de récupération ou de préparation restant.

> **Astuce :** si l’empaquetage signale un accès refusé sur un chemin de sortie, fermez toute copie en cours d’exécution du jeu empaqueté ainsi que les fenêtres de l’explorateur de fichiers qui affichent le dossier de sortie, puis réessayez. Les serveurs de langage et les scanners antivirus peuvent aussi maintenir des fichiers générés ouverts.

### Chiffrement, identifiants et symboles de débogage

Pour les paquets de jeu natifs, **Chiffrer les données du jeu** contrôle la compilation des scripts ainsi que le chiffrement des shaders, du JSON et des sauvegardes ; la case affiche un état indéterminé lorsque seule une partie des sous-options est cochée (WebGL n’expose que **Compiler les scripts avec luac** ; consultez [WebGL](#webgl)).

- **Chiffrement des sauvegardes :** **Chiffrer le contenu des sauvegardes** définit la valeur par défaut du runtime C++ Source natif ; les projets Standalone configurent `SAVE_AS_LDC` dans `Scripts/Entry.lua`. Consultez [Sauvegardes](<../Scripts Lua et Blueprint/Gameplay par défaut/Données d’exécution, configuration et sauvegardes.md#format-de-sauvegarde-chiffrement-et-contrat-dui>).
- **Chiffrement des données :** convertit le JSON de la copie de préparation en fichiers binaires `.ldc` compressés et obfusqués, tout en gardant le JSON source modifiable. Reconstruisez les paquets qui contiennent l’ancien format LDC à JSON compressé.
- **Chiffrement des shaders :** couvre les fichiers autonomes de `Assets/Shaders`. Le GLSL intégré aux matériaux suit le chiffrement des données ; activer uniquement le chiffrement des shaders laisse les matériaux en fichiers JSON contenant du GLSL en clair.
- **Paramètres du runtime :** avant le chiffrement des données et l’archivage, l’empaqueteur écrit `encryptShaders` et `encryptData` dans `Data/RuntimeSettings.json` afin que le jeu prépare les caches de shaders de manière cohérente. En l’absence du fichier, les deux options valent `false`, et des paramètres invalides arrêtent la préparation. Les projets modifiables et les modèles omettent ce fichier.

> **Important :** conservez les clés de signature, les certificats, les magasins de clés et les profils d’approvisionnement hors du projet et du dépôt. Les chemins doivent être absolus, lisibles et exempts de caractères NUL, CR et LF ; les alias et mots de passe ne peuvent contenir ni NUL ni saut de ligne.
>
> Les profils enregistrés ne stockent que les chemins et les alias dans `~/Ludork/<platform>-signing.json` (consultez [Répertoire des données utilisateur](<Page d’accueil, espace de travail et raccourcis.md#répertoire-de-données-utilisateur>)) ; les mots de passe résident dans le stockage d’identifiants du système d’exploitation, sont masqués dans les journaux et ne sont jamais écrits dans les fichiers du projet ni dans les fichiers de compilation générés.

**Symboles de débogage :** les paquets Windows omettent les fichiers PDB, les paquets Linux retirent les symboles du lecteur et des bibliothèques natives installées pendant la préparation, et les paquets Android et HarmonyOS retirent les symboles des bibliothèques natives. Conservez les sorties de compilation natives correspondantes pour le débogage post-mortem.

#### Empaquetage du code Blueprint

Pour toutes les ressources couvertes par la [Compilation des Blueprints](<../Scripts Lua et Blueprint/Scripts Blueprint/Flux d’exécution, événements et variables.md#compilation-des-blueprints>), **Compiler les scripts avec luac** (`--compile-lua`) agit uniquement sur la copie de préparation : l’empaqueteur réunit les lignes de chaque tableau de `compiledContent` (`lua` et `meta`) avec LF (`\n`), compile chaque bloc en bytecode et remplace chaque tableau par une seule chaîne Base64 décodée directement par le jeu. Si la compilation est désactivée, les deux champs conservent leurs tableaux de lignes de code source.

Le code Blueprint intégré est également compilé lorsqu’un hook Before Pack appelle `CompileLuaDirectory("Scripts")` ou qu’une commande CLI liste `Scripts` dans `LUDORK_PACK_COMPILE_LUA_DIRECTORIES` (un chemin relatif au projet par ligne) ; sélectionner uniquement un sous-répertoire comme `Scripts/Source` ne compile que ce répertoire. Le chiffrement des données (`--encrypt-data`) détermine le format de fichier de manière indépendante :

| Compiler Lua | Chiffrer les données | Fichier | `lua` et `meta` |
|---|---|---|---|
| Non | Non | `.json` | Tableau de lignes de code Lua |
| Oui | Non | `.json` | Une chaîne Base64 par champ |
| Non | Oui | `.ldc` | Tableau de lignes de code Lua |
| Oui | Oui | `.ldc` | Une chaîne Base64 par champ |

Tous les paquets de jeu retirent les graphes modifiables de la copie de préparation avant le chiffrement des données et l’archivage. Ils retirent `graph` des Blueprints, `graph` et `editor` des matériaux, et `nodeGraph` et `startNodes` des fonctions communes et des graphes de membres des données générales. Les champs existants, dont `type`, et les résultats `compiledContent` restent à leur emplacement d’origine, y compris `members.<ID>._graph.compiledContent`. Les projets modifiables et les modèles conservent les graphes.

- **Cibles et formats :** WebGL prend en charge les deux combinaisons JSON, les conversions Standalone modifiables conservent le JSON et le code source Lua, et l’archivage natif `.ldpak` s’exécute après ces transformations.
- **Aucun lien symbolique :** les liens symboliques et jonctions de répertoires sont interdits pour `Data`, ses répertoires `Blueprints`, `CommonFunctions`, `Materials` et `General`, ainsi que tous les sous-répertoires et fichiers qu’ils contiennent (y compris les fichiers JSON). Il en va de même pour `Data/DefaultMaterial.json`.
- **Validation avant compilation :** les empaqueteurs Windows, macOS, WebGL, Linux, Android, iOS et HarmonyOS valident les Blueprints et les matériaux exportés avant de compiler. Exécutez `ludork-pack content validate-exports <projet>` pour vérifier directement les chemins et le format des champs générés. Sur les plateformes mobiles, un échec de cette validation interrompt l’empaquetage avec le code de sortie `23`. Les options `--check` de WebGL, de Linux et des plateformes mobiles ainsi que `--prepare` de Linux vérifient ou préparent uniquement les prérequis, sans exécuter la validation d’exportation.

### Fichiers empaquetés et exclus

Chaque cible empaquette `Assets`, `Data` et `Scripts`. Windows, Linux, macOS, Android et HarmonyOS copient aussi `Licenses` ainsi que `LICENSE.md`, `THIRD_PARTY_NOTICES.md` et `THIRD_PARTY_NOTICES_zh_CN.md` à la racine (iOS ajoute les mêmes fichiers du projet). Les paquets Windows et macOS incluent également `ThirdPartySource`, tout comme les paquets Linux et WebGL avec FFmpeg activé.

Les entrées suivantes sont toujours exclues, et l’empaquetage échoue si l’une d’elles (ou un fichier `.d.lua`) subsiste après la préparation :

- `.DS_Store`, `.git`, `.vs`, `.idea`, `.vscode`, `.emmyrc.json`, `.luafmt.toml`, `.gitignore` et les caches d’animation de l’éditeur (`*.anim.json`) à n’importe quelle profondeur
- `EditorCache`, `Cache`, `Intermediate`, `Log` et `Scripts/stub` à la racine du projet
- Les fichiers d’[ordre de la liste des cartes](<Tilesets, AutoTiles et cartes.md#liste-des-cartes-et-mondes-composites>) `Data/Maps/_info.json` et `Data/Maps/<world>/_info.json`
- Les outils de compilation et les composants d’aperçu
- Les fichiers exclus par les hooks avant empaquetage

L’empaquetage retire aussi les données de conception `editor` de l’UI. Les clés de ressources UI restent sans extension et les références aux Controllers conservent leurs chemins de modules Lua logiques dans JSON, `.ldc` et `.ldpak`. Les répertoires nommés `EditorCache` ou `Cache` à l’intérieur de `Assets`, `Data` ou `Scripts`, ainsi que les fichiers `_info.json` ailleurs dans `Data`, sont empaquetés comme du contenu de projet ordinaire.

### Linux

L’empaquetage Linux s’exécute sous Windows x64 pour les projets **C++ Source**, via une distribution WSL2 x86_64 installée avec l’interopérabilité Windows activée (les projets Standalone ne peuvent pas compiler de runtimes Linux). **Empaqueter le projet** vérifie WSL2 une seule fois à l’ouverture — en essayant d’abord la distribution par défaut, puis les autres distributions éligibles (hors Docker Desktop) — et liste **Linux** lorsque l’une d’elles peut démarrer et appeler des commandes Windows. Sélectionner **Linux** indique quelle distribution compilera le paquet ; la sélection d’un compilateur Windows n’est pas requise. Après avoir installé ou changé votre distribution WSL2, fermez puis rouvrez **Empaqueter le projet** pour relancer la vérification.

- **Préparation de l’environnement :** la confirmation prépare la distribution sélectionnée avant la compilation. Sur Debian et Ubuntu (`ID` de `/etc/os-release` valant `debian` ou `ubuntu`), l’outil d’empaquetage installe les dépendances de compilation manquantes avec `apt-get` en tant que `root` ; sur les autres distributions, installez les paquets équivalents indiqués dans le journal. La première préparation télécharge et vérifie les outils AppImage, ainsi que CMake `3.31.10` si la distribution n’a pas CMake `3.28` ou plus récent, et met en cache les outils et l’état de compilation de chaque projet dans la distribution pour les compilations suivantes. Les projets existants exigent les entrées de compilation Linux (consultez [Compilations du lecteur Linux](<../Développement C++ natif/Compilation et organisation des modules.md#compilations-du-lecteur-linux>)) et une icône dans `Assets/System/icon.png` ou `Assets/System/icon.icns`. Une seule compilation Linux peut s’exécuter à la fois par projet.
- **Sortie et fonctionnalités :** produit un unique `dist/<game-name>-<full-version>-linux-x86_64.AppImage` (un répertoire de sortie personnalisé remplace `dist` ; les sorties situées dans le projet doivent se trouver sous `dist`, et les chemins comportant des liens sont refusés). L’empaquetage vérifie l’AppImage avant de remplacer atomiquement la destination, en conservant tout fichier précédent en cas d’échec ou d’annulation. Son entrée de bureau utilise le nom affiché du jeu et `Assets/System/icon.png` (en convertissant `icon.icns` si le PNG est absent). Prend en charge les métadonnées release/dev, les hooks avant empaquetage, la compilation Lua, le chiffrement des shaders/données/sauvegardes, `.ldpak`, la lecture vidéo FFmpeg et l’intégration facultative au serveur Ludork, sans option de signature, et inclut les notices du runtime AppImage et des bibliothèques système Linux en plus des licences du projet.
- **Exécution et compatibilité :** copiez l’AppImage sur un bureau Linux x86_64, rendez-la exécutable avec `chmod +x` et lancez-la. Le lecteur effectue le rendu avec le pilote OpenGL du bureau. Le journal de compilation consigne la distribution et la version de glibc utilisées ; comme le lecteur et les bibliothèques incluses dépendent de la glibc et de l’ABI système de cette distribution, compilez sur la plus ancienne distribution que vous comptez prendre en charge.
- **Ligne de commande :** sous Windows, exécutez `ludork-pack linux-pack <project> [dist]` après avoir lancé l’exportation de l’éditeur. Utilisez `--probe` seul pour afficher la distribution sélectionnée, `--prepare <project>` pour installer les dépendances et mettre en cache les outils sans compiler, ou `--check <project>` pour inspecter les prérequis sans rien installer ni compiler. Ajoutez `--distribution "<name>"` pour sélectionner une distribution WSL2 enregistrée précise.

### WebGL

L’empaquetage WebGL exige un projet C++ Source, le SDK Emscripten **7.0.0**, CMake et Ninja. Indiquez le SDK via `EMSDK`, son compilateur sur le `PATH`, ou `--emsdk <directory>` en ligne de commande. L’outil d’empaquetage signale les prérequis manquants sans installer d’outils ni remplacer de dépendances. Les projets existants exigent une version de SFML-ME compatible JSPI ainsi que les sources LuaSF et LuaGlue correspondantes (consultez [Dépendances de sources tierces](<../Développement C++ natif/Compilation et organisation des modules.md#dépendances-sources-tierces>) pour le remplacement local de SFML et la régénération des liaisons). Les projets Standalone ne peuvent pas produire de runtimes Web.

- **Sortie :** `dist/<game-name>-<full-version>-webgl` (un répertoire de sortie personnalisé remplace `dist`), contenant `index.html`, `Main.js`, `Main.wasm`, `Main.data` et les éléments de licence disponibles. La compilation et la validation se terminent avant la publication, en conservant le paquet précédent en cas d’échec ou d’annulation.
- **Ressources :** Emscripten incorpore directement dans `Main.data` les arborescences `Assets`, `Data` et `Scripts` du runtime issues de la copie de préparation, en gardant les données JSON et les sources de shaders non chiffrées. Pendant l’initialisation de `Main.wasm`, le chargeur lit `Main.data` en flux dans un tampon unique hors du tas Wasm et vérifie sa longueur décodée en octets avant le montage ; il propose **Redémarrer** si le chargement échoue. Comme le navigateur télécharge et monte la totalité du paquet avant le démarrage de Lua, la première lecture d’une vidéo empaquetée ou le premier accès à une ressource volumineuse lit directement les octets locaux. Sélectionnez **Compiler les scripts avec luac** (`--compile-lua` en ligne de commande) pour précompiler les scripts Lua. L’archivage `.ldpak` et le chiffrement des shaders, des données et des sauvegardes sont indisponibles sur WebGL.
- **Fonctionnalités du paquet :** prend en charge les métadonnées de version release/dev, les hooks avant empaquetage et l’intégration facultative au serveur Ludork, sans paramètre de signature. Les projets avec FFmpeg activé prennent en charge la [lecture vidéo locale](<../Scripts Lua et Blueprint/Gameplay par défaut/Ressources, audio, vidéo et effets.md#vidéo>).
- **Contraintes d’hébergement et du runtime :**
  - Servez le répertoire complet en HTTP ou HTTPS avec les noms de fichiers générés intacts (ouvrir `index.html` via `file://` ne peut pas démarrer le jeu). Les serveurs statiques et les CDN peuvent négocier gzip ou Brotli sur les mêmes URL via l’en-tête `Accept-Encoding` de la requête, en renvoyant `Content-Encoding: gzip` ou `Content-Encoding: br` selon le cas, tout en servant `Main.wasm` avec `Content-Type: application/wasm` pour les réponses compressées comme non compressées. Les en-têtes d’isolation inter-origines (COOP et COEP) sont facultatifs.
  - Privilégiez HTTPS pour un déploiement public. Sous iOS 27, WebKit peut désactiver la compilation à la volée de JavaScript et de WebAssembly sur les pages HTTP non chiffrées, ce qui ralentit le jeu et le chargement des cartes. Ouvrez directement l’adresse HTTPS dans un nouvel onglet. HTTP et HTTPS utilisent des espaces IndexedDB distincts. Les joueurs doivent revenir à l’adresse d’origine pour y retrouver leurs sauvegardes.
  - L’unique runtime Web exige WebAssembly JavaScript Promise Integration (JSPI), pris en charge par Chrome et Edge 137+, Firefox 153+ et Safari 27+ sur macOS et iOS ; les navigateurs non compatibles affichent les versions requises avant de télécharger le jeu.
  - Exécute WebGL 2 sur un seul canvas. Dans une fenêtre de navigateur en portrait, l’image paysage pivote de 90° dans le sens horaire ; les appuis, les glissements et les clics de souris correspondent aux positions des contrôles affichés, même lorsque le verrouillage de l’orientation de l’appareil est activé, et le passage entre portrait et paysage préserve la scène en cours. Consultez [Entrées Web](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Entrées et services.md#entrées-web>) pour la prise en charge du clavier, de la manette et de la saisie de texte.
  - Démarre automatiquement après le chargement (`SceneInit` → écran de titre) et continue de s’exécuter lorsque le canvas perd le focus ou que la page est masquée, au rythme planifié par le navigateur. Si le navigateur bloque la lecture audio automatique, le jeu s’exécute en silence jusqu’à ce qu’un premier clic ou appui normal débloque l’audio (consultez [focus et suspension des scènes](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/GlobalCore/Scènes et système.md#scenebase>)).
  - Les navigateurs régissent le plein écran, la limitation en arrière-plan et le stockage. Les deux orientations partagent l’origine de la page hôte et stockent les [emplacements de sauvegarde](<../Scripts Lua et Blueprint/Gameplay par défaut/Données d’exécution, configuration et sauvegardes.md#format-de-sauvegarde-chiffrement-et-contrat-dui>) standard sous forme de fichiers `.json` bruts dans la même base IndexedDB ; la perte du contexte graphique exige de recharger la page.
  - Les geometry shaders, les curseurs d’image personnalisés (les curseurs système sont utilisés), les fenêtres WebView natives intégrées, les connexions à la Console de l’éditeur et le débogage en direct sont indisponibles ; la sortie du runtime va dans la console du navigateur.
- **Ligne de commande :** sous Windows ou macOS, exécutez d’abord l’exportation de l’éditeur, puis `ludork-pack web-pack <project> [dist]`. Passez `--check` pour valider les prérequis sans compiler, et éventuellement `--initial-heap-mib <MiB>` (un entier positif) pour définir la taille initiale du tas Wasm dynamique ; sans cette option, la valeur par défaut du SDK Emscripten s’applique, et le tas peut croître dans les deux cas. Consultez [Données utilisateur du navigateur](<Paramètres du projet et organisation des ressources.md#configuration-du-jeu>) et [Déploiement du serveur](<../Serveur simple/Déploiement et paramètres de l’éditeur.md#configurer-un-client-empaqueté>).

### Convertir un projet Source en projet Standalone

Avec un projet C++ Source ouvert sous Windows ou macOS, sélectionnez **Projet autonome** dans **Empaqueter le projet** pour compiler un runtime Release et les composants d’aperçu correspondants pour la plateforme hôte, et produire un projet modifiable dans `dist/<source-directory-name>-standalone`.

- **Exportation et contenu :** enregistre et exécute une exportation complète (y compris les hooks d’exportation), en ignorant les hooks avant empaquetage. Préserve les répertoires modifiables `Assets`, `Data` et `Scripts`, les modules Lua exportés, les graphes de matériaux, les données de conception UI, les déclarations Lua, le classeur de localisation, les licences, les sources tierces, `.emmyrc.json` et les paramètres Lua/EmmyLua de VS Code.
  - Exclut les sources natives, les répertoires de compilation, Git, les sauvegardes, les journaux et les caches locaux ; `EditorCache` ne contient que les métadonnées d’aperçu publiées.
- **Mises à jour de `Main.proj` :** copie `Main.proj`, définit `Cpp`, `IncludeServer`, `RunLocalServer` et `packaging.dev` à `false`, supprime `compiler` et conserve la version du projet, l’indicateur FFmpeg, la version de publication et les autres clés sans modifier les préférences release/dev du projet source (un changement de compilateur Windows confirmé met à jour le projet source conformément à [Compilateur du projet Windows](#compilateur-du-projet-windows)).
  - Les contrôles de version de publication, dev, de chiffrement, de compilation Lua et `.ldpak` sont masqués. Les exportations existantes permettent un lancement direct, mais `EditorCache/ProjectExport.json` n’est ni copié ni fabriqué, si bien que le premier lancement dans l’éditeur peut exiger une exportation.
- **Serveur Ludork :** **Activer le serveur Ludork** est désactivé par défaut. Lorsqu’il est activé, l’URL et la clé Release sont compilées dans le runtime et ne peuvent pas être modifiées dans le projet Standalone résultant ([configuration du serveur](<../Serveur simple/Déploiement et paramètres de l’éditeur.md#configurer-un-client-empaqueté>)). La conversion exclut le dossier `Server/` du projet.
- **Signature macOS :** utilise les mêmes identité de signature, certificat, mot de passe, environnement et stockage local d’identifiants que l’empaquetage du jeu (ad-hoc si rien n’est configuré). Signe les bibliothèques du runtime, les composants d’aperçu et `Main` à la racine, n’applique les entitlements qu’à `Main` et vérifie l’aperçu signé. La sortie reste un répertoire modifiable (non enveloppé dans un `.app` ni signé en tant que répertoire) ; la notarisation est indisponible et les paramètres de notarisation enregistrés sont ignorés.
- **Ligne de commande :** exécutez `ludork-pack standalone-pack <source-project> [standalone-directory]` sous Windows ou macOS. Fournissez le chemin de sortie complet pour choisir une destination et ajoutez `--check` pour vérifier les prérequis. Pour les autres paramètres, consultez [options de l’outil](https://github.com/JasonLeon01/Ludork/blob/main/tools/README.md).
  - La ligne de commande vérifie les exportations UI existantes (elle exige l’exportation de l’éditeur si elles sont absentes ou obsolètes ; pas d’exportation sans interface). La préparation et la validation se terminent avant le remplacement de la destination, en conservant la sortie précédente en cas d’échec ou d’annulation ; les sorties ne peuvent pas remplacer la source ni ses entrées, et les chemins comportant des liens sont refusés.

### Version de publication et paquets internes

Pour les paquets de jeu, définissez **Version de publication** (`packaging.version`, `"1.0.0"` par défaut) et — pour les projets C++ Source — **Paquet de test interne (dev)** (`packaging.dev`, `false` par défaut) dans les options d’empaquetage. Confirmer des options valides enregistre les deux paramètres dans `Main.proj` ; annuler n’écrit rien. Les projets Standalone enregistrent toujours `packaging.dev=false`, même si un projet plus ancien avait `true`.

La version de base doit comporter trois composantes décimales non négatives (comme `1.0.0` ou `0.1.0`), sur 127 octets au maximum, sans préfixe `v`, zéros initiaux, suffixe de date ni suffixe de prépublication. Les métadonnées de version ne sont pas définies dans `Scripts/Entry.lua`.

Toutes les commandes d’empaquetage de jeu acceptent `--version 1.0.0` et `--release` ; les projets C++ Source acceptent aussi `--dev`. Les indicateurs de ligne de commande remplacent `packaging.dev` pour cette invocation sans le réécrire dans `Main.proj`. Les projets Standalone empaquettent toujours en release, ignorent l’ancienne valeur `packaging.dev=true` et refusent `--dev`.

L’outil d’empaquetage capture un unique horodatage de compilation en UTC+8 au démarrage et le réutilise à toutes les étapes. Les paquets formels utilisent la version de base comme identifiant complet, tandis que les paquets dev ajoutent `YYYYMMDDHH` (par exemple, `1.0.0` à `2026-01-01T07:00:00+08:00` devient `1.0.0.2026010107`). Le mode dev ne modifie ni l’optimisation Release, ni la signature, ni le chiffrement, ni l’identité de l’installation.

| Champ de plateforme | Valeur dans les deux modes | Exemple (`2026-01-01T07:00:00+08:00`) |
|---|---|---|
| `versionName` Android/HarmonyOS ; `CFBundleShortVersionString` Apple | Version de base | `1.0.0` |
| `versionCode` Android/HarmonyOS | Entier `YYMMDDHH` | `26010107` |
| `CFBundleVersion` iOS/macOS | `YYMM.DD.HH` | `2601.1.7` |

- **Limites de date et de recompilation :** les dates de compilation doivent se situer dans `2000–2099`, et les limites des plateformes sont vérifiées avant le remplacement de la sortie. Recompiler dans la même heure produit le même numéro de compilation ; attendez l’heure suivante lorsqu’une boutique exige un numéro de compilation supérieur. Les noms de sortie utilisent `<game-name>-<full-version>` avant les suffixes de plateforme, d’architecture, de variante et de signature ; réempaqueter le même identifiant ne remplace que cet artefact.
- **`Data/BuildInfo.json` :** écrit dans la copie de préparation pour les paquets de jeu dev comme release, avec `version`, `fullVersion`, `dev` et `builtAt` (ISO 8601 avec `+08:00`), sans modifier le `Data` source. Les paquets natifs le traitent selon les options de chiffrement des données et `.ldpak` sélectionnées, tandis que WebGL incorpore le JSON brut directement dans `Main.data`. Les versions de publication de l’application sont indépendantes de la [version de compatibilité du projet](<Paramètres du projet et organisation des ressources.md#mainproj>) de premier niveau et des [versions de schéma des sauvegardes](<../Scripts Lua et Blueprint/Gameplay par défaut/Données d’exécution, configuration et sauvegardes.md#sauvegardes>).

### Sorties non archivées et archivées

Les paquets de jeu natifs utilisent par défaut des répertoires `Assets`, `Data` et `Scripts` du runtime non archivés (l’archivage `.ldpak` est décoché par défaut). L’activer empaquette chaque répertoire complet dans `Assets.ldpak`, `Data.ldpak` et `Scripts.ldpak` à la racine, en préservant les chemins relatifs et les noms de modules Lua. Pour la disposition des ressources WebGL, consultez [WebGL](#webgl).

Le chiffrement et la compilation Lua s’exécutent avant l’archivage ; `.ldpak` lui-même ne chiffre pas le contenu. Les paquets mobiles appliquent le même contrat, et Android et HarmonyOS ne recompressent pas `.ldpak`. L’empaquetage refuse les liens symboliques, les collisions de casse, les chemins illégaux, les conflits de sortie, les archives corrompues, les racines manquantes, les dispositions mixtes non archivées/archivées et les anciennes archives par groupe.

### Windows et macOS

Windows produit `dist/<game-name>-<full-version>/Main.exe` avec ses fichiers de runtime ; macOS produit `dist/<game-name>-<full-version>.app` en utilisant le titre System comme nom affiché. Un répertoire de sortie personnalisé remplace `dist`. Ni le répertoire de sortie ni ses ancêtres ne peuvent être des liens symboliques ou des jonctions de répertoires.

Les paquets de jeu compilés depuis des projets Standalone conservent un lanceur à la racine et placent les binaires du runtime dans `Binaries` (Windows) ou `Contents/Frameworks` (macOS). Les notices FFmpeg et les fichiers d’offre de sources sont inclus le cas échéant (consultez [Option FFmpeg](<../Premiers pas/Modèles de projet.md#option-ffmpeg>)).

#### Signature et notarisation macOS

**Signer l’application** est décoché par défaut sur macOS :

- **Décoché :** signe avec les variables d’environnement (`LUDORK_MACOS_SIGNING_IDENTITY`, `LUDORK_MACOS_SIGNING_CERTIFICATE`, `LUDORK_MACOS_NOTARY_*`), ou applique une signature ad-hoc si elles ne sont pas définies (ni certificat de distributeur ni notarisation).
- **Coché :** accepte un certificat `.p12` et son mot de passe, une identité de signature facultative et une notarisation facultative utilisant soit un identifiant Apple (avec ID d’équipe et mot de passe spécifique à l’application), soit une clé App Store Connect (avec ID de clé et ID d’émetteur). Les valeurs du formulaire remplacent les variables d’environnement pour cette exécution, et sélectionner un certificat déjà enregistré restaure ses paramètres depuis `~/Ludork/macos-signing.json`. La notarisation signe avec une identité réelle, soumet à Apple, attend l’approbation et agrafe le ticket ; les identités ad-hoc sont refusées.

La signature par certificat et la notarisation (dans l’éditeur, en CI et en ligne de commande ; jamais pour la signature ad-hoc) réessaient après les erreurs transitoires de réseau ou de service — y compris les tickets temporairement indisponibles après acceptation — au bout de `5`, `15` et `30` secondes (jusqu’à quatre tentatives par opération, en ne réessayant que la cible en échec avec des options identiques). Les identifiants, certificats et signatures invalides, les soumissions rejetées et les tickets révoqués ou invalides échouent immédiatement.

| Opération | Délai d’expiration | Notes de nouvelle tentative |
|---|---|---|
| Signature, attachement/validation du ticket, requêtes au service de notarisation | 2 minutes par tentative | Jusqu’à 4 tentatives (attente de `5 s`, `15 s`, `30 s`). |
| Validation des identifiants | 5 minutes par tentative | Jusqu’à 4 tentatives. |
| Téléversement de la soumission | 15 minutes par tentative | Dès qu’un ID de soumission existe, les nouvelles tentatives attendent sur cet ID au lieu de téléverser à nouveau. |
| Attente du traitement de notarisation Apple | 15 minutes par attente (4 attentes au maximum) | Les attentes ou étapes de ticket en échec signalent l’ID de soumission pour une consultation manuelle. |

### iOS

Cibler iOS `16.3` ou plus récent sur macOS exige un projet C++ Source, une installation complète de Xcode avec le SDK iPhoneOS et la configuration de premier lancement de Xcode terminée.

- **Signer l’application (décoché par défaut) :** laissez la case décochée pour laisser Xcode signer automatiquement avec l’équipe Apple Development connectée (`LUDORK_IOS_DEVELOPMENT_TEAM` si elle est définie). Cochez-la pour signer manuellement avec un ID d’équipe, un certificat `.p12` et son mot de passe, et un profil d’approvisionnement `.mobileprovision` (le certificat et le profil sont exigés ensemble ; les ID d’équipe ou d’application qui ne correspondent pas sont refusés). Les valeurs du formulaire remplacent les variables d’environnement pour cette exécution, et sélectionner un certificat enregistré restaure son profil depuis `~/Ludork/ios-signing.json`.
- **Sortie et export vers l’appareil :** par défaut, l’empaquetage compile `dist/<game-name>-<full-version>.ipa` sans iPhone connecté. Sélectionnez **Exporter vers l’iPhone** pour installer et lancer sur exactement un appareil iPhoneOS physique (iPhone ou iPad) signalé comme disponible par `xcdevice` (les simulateurs ne sont pas éligibles). Les invites de déverrouillage, d’approbation et de mode développeur apparaissent sur l’appareil ; les profils développeur non approuvés se manifestent actuellement par une erreur de signature.

### HarmonyOS

L’empaquetage HarmonyOS exige un projet C++ Source, macOS sur Apple Silicon et DevEco Studio avec le SDK natif OpenHarmony. Il compile un unique HAP `arm64-v8a` ciblant HarmonyOS `6.0.2` / API `22` pour les téléphones, tablettes et appareils 2-en-1, avec OpenGL ES 3.

- **Signer le HAP (décoché par défaut) :** laissez la case décochée pour produire `dist/<game-name>-<full-version>-harmony-unsigned.hap`. Cochez-la pour fournir un magasin de clés `.p12`, un certificat `.cer`, un profil `.p7b`, un alias de clé et les mots de passe (le mot de passe de la clé prend par défaut celui du magasin de clés) afin de produire `-signed.hap` sans appareil connecté.
  - Les paramètres enregistrés résident dans `~/Ludork/harmony-signing.json` (mots de passe dans le Trousseau macOS) et sont restaurés en sélectionnant le même magasin de clés ; les exécutions en échec conservent la sortie précédente. Consultez [tools/README.md](https://github.com/JasonLeon01/Ludork/blob/main/tools/README.md) pour les options de ligne de commande.
- **Profils et autorisation du presse-papiers :** les profils Debug et Release sont tous deux pris en charge et doivent être valides, signés et correspondre au nom du bundle. Le HAP ne déclare `ohos.permission.READ_PASTEBOARD` que lorsque le profil vérifié l’accorde via `acls.allowed-acls` ou possède le niveau d’accès `system_basic` ou `system_core` ; les compilations non signées et celles qui n’ont pas cette autorisation omettent cette permission.
- **Export vers l’appareil :** sélectionnez **Exporter vers l’appareil HarmonyOS connecté** pour signer, installer et lancer sur un appareil connecté avec le mode développeur activé. HDC accepte les types d’appareil signalés `default`, `phone`, `tablet` et `2in1`, vérifie l’autorisation du profil pour l’appareil et abandonne si le type d’appareil ne peut pas être lu. Les échecs d’installation incluent le diagnostic de l’appareil.

### Android

Pour un projet **C++ Source**, **Empaqueter le projet** affiche **Android** lorsqu’il détecte Android Studio. Sous Windows x64, il cherche `bin\studio64.exe` dans les entrées de registre Android Studio de l’utilisateur courant et de la machine, puis dans `%ProgramFiles%\Android\Android Studio`. Sur macOS Apple Silicon, il cherche dans `/Applications` et `~/Applications`. L’empaquetage utilise le runtime Java fourni avec Studio (JBR 17 ou plus récent).

Installez une SDK Platform stable de l’API `33` à `37.0` (y compris `36.1`), les Build Tools `36.0.0` ou plus récents et le NDK `r26` ou plus récent. L’outil d’empaquetage sélectionne l’installation complète et compatible la plus basse de chaque composant et liste ses choix dans le journal de compilation. La compilation croisée exige aussi CMake `3.28` ou plus récent sur l’hôte, ainsi que Ninja sous Windows ou Make sous macOS. Les projets Windows avec FFmpeg activé ont en outre besoin de Git Bash et de GNU Make. Consultez [Compilations mobiles et Web](<../Développement C++ natif/Compilation et organisation des modules.md#compilations-mobiles-et-web>) pour les détails des compilateurs natifs.

La SDK Platform sélectionnée fournit les API Android disponibles à la compilation. L’APK cible l’API `36` et s’exécute sur Android `7.0` / API `24` ou plus récent, dans l’une ou l’autre orientation paysage. Par défaut, l’empaquetage écrit l’APK sans nécessiter d’appareil connecté.

**Signer l’APK** est décoché par défaut et publie `dist/<game-name>-<full-version>-android-arm64-v8a-unsigned.apk`. Cochez cette case pour publier uniquement `dist/<game-name>-<full-version>-android-arm64-v8a-signed.apk`, avec votre propre magasin de clés ou une clé temporaire :

- **Votre propre magasin de clés (par défaut) :** laissez **Utiliser une clé de signature temporaire** décoché, sélectionnez un magasin de clés JKS ou PKCS12 (`.jks`, `.keystore`, `.p12`, `.pfx` ou `.pkcs12` ; le format est détecté automatiquement) et saisissez son alias et ses mots de passe (le mot de passe de la clé prend par défaut celui du magasin de clés). Vous pouvez enregistrer le chemin et l’alias dans `~/Ludork/android-signing.json` et les restaurer en sélectionnant à nouveau le même magasin de clés.
- **Clé temporaire :** sélectionnez **Utiliser une clé de signature temporaire** pour ignorer les champs du magasin de clés. L’éditeur génère une nouvelle clé pour cette compilation et supprime le magasin de clés temporaire lorsque l’empaquetage se termine, échoue ou est annulé.
- **Export vers l’appareil :** sélectionnez **Exporter vers l’appareil Android connecté** (en ligne de commande, `--export-to-device` avec `--sign`) pour signer, installer et lancer sur un appareil `arm64-v8a` connecté exécutant Android `7.0` / API `24` ou plus récent avec les options pour les développeurs et le débogage USB activés et autorisés. Lorsqu’un appareil est détecté, cette option active et verrouille **Signer l’APK** (en laissant le choix entre votre propre magasin de clés et une clé temporaire) et utilise `platform-tools/adb` depuis le SDK Android sélectionné. Si le jeu est déjà installé sur l’appareil avec une autre clé de signature, l’installation s’arrête sur un diagnostic d’incompatibilité de signature sans désinstaller les données existantes de l’application.

> **Avertissement :** Android exige que les mises à jour d’une application installée soient signées avec le même certificat. Les appareils refusent les mises à jour signées avec une autre clé : un APK compilé avec une clé temporaire ne peut donc pas mettre à jour une version précédemment installée.
