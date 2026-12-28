# Page d’accueil, espace de travail et raccourcis

Parcourez l’espace de travail de l’éditeur Ludork, gérez les préférences globales et les données utilisateur, explorez les fichiers du projet et utilisez les raccourcis clavier, les procédures d’enregistrement et les outils de diagnostic.

## Page d’accueil

La page d’accueil propose **Nouveau projet**, **Ouvrir un projet** et jusqu’à trois projets récemment ouverts. Elle partage cette liste avec le menu **Récents** de l’icône de l’application. Un projet ouvert avec succès passe en tête de liste, et les fichiers devenus indisponibles disparaissent de la liste.

Glissez-déposez un fichier `.proj` existant n’importe où sur la page d’accueil pour l’ouvrir (si plusieurs fichiers sont déposés, le premier `.proj` existant est ouvert et les autres sont ignorés). Les projets dont la version n’est pas prise en charge ne peuvent pas être ouverts ; voir [Main.proj](<Paramètres du projet et organisation des ressources.md#mainproj>).

Sur macOS, faites un clic droit sur Ludork dans le Dock ou cliquez sur son icône dans la barre des menus. Sur Windows, faites un clic droit sur son icône dans la zone de notification. Choisissez **Nouvelle fenêtre** pour ouvrir une autre page d’accueil, ou **Ouvrir un projet…** ou **Récents** pour ouvrir un autre projet à côté du projet actuel. Ouvrir un fichier `.proj` depuis le Finder ou l’Explorateur de fichiers produit le même effet. Si le projet est déjà ouvert, Ludork place sa fenêtre au premier plan. Dans une fenêtre de projet, **Fichier → Ouvrir un projet** change le projet de cette fenêtre après que vous avez traité les modifications non enregistrées.

**Fermer la fenêtre** ferme ce projet et arrête le jeu en cours d’exécution. Par défaut, Ludork reste actif après la fermeture de sa dernière fenêtre. Relancer Ludork, cliquer sur son icône dans le Dock ou effectuer un clic gauche sur son icône dans la zone de notification Windows ramène la dernière fenêtre active, ou ouvre une page d’accueil si toutes les fenêtres sont fermées.

Choisissez **Quitter Ludork** pour quitter l’application. Chaque projet comportant des modifications non enregistrées affiche une invite avant la fermeture d’une fenêtre de projet. Annuler une invite ou un échec d’enregistrement laisse les fenêtres ouvertes. Pour quitter automatiquement à la fermeture de la dernière fenêtre, décochez **Rester actif après la fermeture de la dernière fenêtre** dans le menu de l’icône de l’application. La décocher alors que toutes les fenêtres sont fermées quitte Ludork immédiatement.

## Espace de travail principal

| Zone | Contenu |
|---|---|
| **Panneau de gauche** | **Liste des cartes**, pour les cartes ordinaires et les mondes composites. |
| **Panneau central** | Canevas de carte, avec les onglets de calque au-dessus. Les commandes des modes tuile et acteur se trouvent à côté du canevas (masquées pour les cartes du monde). |
| **Panneau de droite** | Palette de tuiles en mode tuile, ou **Organiseur du monde** et **Infos acteur** en mode acteur. |
| **Bandeau inférieur** | Onglets **Explorateur de fichiers** et **Console**. |
| **Barre d’outils** | **Compiler → Exporter → Lancer** / **Arrêter** (les projets Standalone masquent **Compiler**). Voir [Exécution, débogage et empaquetage](<Exécution, débogage et empaquetage.md>). |

Les fenêtres de ressource affichent un indicateur de chargement pendant leur ouverture ; en cas d’échec du chargement, cliquez sur **Réessayer**. Cliquer sur une notification de fin de tâche vous ramène à la fenêtre de projet ou de résultat qui l’a produite.

## Documentation en ligne

Appuyez sur `F1` pour ouvrir le manuel en ligne dans l’éditeur. Les éditeurs de développement ouvrent `trunk` (`/Ludork/docs/trunk/`) ; les éditeurs de versions publiées ouvrent l’instantané figé majeure.mineure correspondant à leur version (par exemple, `1.0.7` ouvre `/Ludork/docs/v1.0/`).

Le manuel démarre dans la langue active de l’éditeur ; des sélecteurs de langue et de version sont disponibles dans la barre latérale. **À propos** et les avis de tiers se chargent en ligne depuis la même version, tandis que **À propos** affiche la version du paquet installé.

Les pages intégrées masquent la navigation du site web : les liens internes de la documentation restent dans la fenêtre, tandis que la page d’accueil du site, les téléchargements et les liens externes s’ouvrent dans le navigateur du système. Une connexion Internet est nécessaire, et les chargements en échec proposent **Réessayer**. Windows nécessite le runtime Microsoft Edge WebView2 (un lien d’installation est proposé s’il est absent) ; macOS utilise le WKWebView du système.

## Préférences globales de l’éditeur

Les préférences partagées entre tous les projets sont enregistrées dans `~/Ludork/Ludork.plist` sur macOS (plist XML ; voir [Plateforme, configuration et fichiers](<../Premiers pas/Ludork Lua avancé.md#plateforme-configuration-et-fichiers>)) et dans `~/Ludork/Ludork.ini` sur les autres plateformes. macOS ne lit ni ne migre jamais un `Ludork.ini` existant ; si le plist est absent, les valeurs par défaut s’appliquent.

| Zone | Préférences enregistrées |
|---|---|
| **Fenêtre principale** | Position et taille normales, état maximisé, largeurs de la liste des cartes et du panneau Détails, hauteur de la zone inférieure, répartition entre l’organiseur d’acteurs et le panneau Détails, et largeur de la liste des cartes enfants pour les cartes du monde. |
| **Explorateur de fichiers** | Vue initiale en icônes ou en liste, zoom du contenu, déploiement de la liste des sources pour les nouveaux espaces de travail et cible d’ouverture externe préférée. |
| **Fenêtres d’outils** | Position, taille normale et état maximisé, par type de fenêtre. |
| **Contenu des outils** | Largeurs ou proportions des séparations ajustables, déploiement de la chronologie UI et des catégories de contrôles système, et déploiement des sections de configuration des particules. |

- **Valeurs par défaut et récupération :** l’Explorateur de fichiers utilise par défaut la vue en icônes, un zoom de `100%`, une liste des sources repliée et le gestionnaire de fichiers du système. Les onglets enregistrés du projet utilisent chacun leurs propres préférences d’affichage, indépendamment. Les valeurs manquantes ou invalides reviennent aux valeurs par défaut. Un plist illisible ou mal formé est signalé et n’est jamais écrasé par les enregistrements — réparez-le et redémarrez avant d’enregistrer à nouveau les préférences.
- **Portée et écrans :** les répertoires parcourus du projet et la sélection de carte résident dans `Main.proj` ; les préférences globales ne modifient jamais les fichiers du projet et ne restaurent ni le texte de recherche, ni les brouillons de saisie, ni la sélection de calque, ni l’état de la vue du canevas. Les dispositions de fenêtres s’adaptent aux écrans connectés et restaurent, par type de fenêtre, la dernière géométrie non réduite. Pour les préférences d’affichage propres au projet, voir [Options de la fenêtre d’affichage](<../PreviewHost/Aperçus de carte et de monde.md#options-de-la-fenêtre-daffichage>).

## Répertoire de données utilisateur

Les éditeurs Windows et macOS stockent les données persistantes sous `~/Ludork` (`C:\Users\<user>\Ludork` sur Windows, `/Users/<user>/Ludork` sur macOS), qu’il s’agisse d’une version installée, portable ou exécutée depuis le dépôt.

| Données | Chemin sous `~/Ludork` |
|---|---|
| Préférences, projets récents et dispositions de fenêtres | `Ludork.plist` (macOS) ou `Ludork.ini` (autres plateformes) |
| Extensions globales et de projet, enregistrements et données conservées | `Plugins/` et `plugins.json` |
| Modèles de projet téléchargés | `Templates/v<base-version>/` |
| Index des profils de signature | `macos-signing.json`, `ios-signing.json`, `harmony-signing.json`, `android-signing.json` |
| Journaux Console du projet | `Log/<project-key>/Ludork.log` |
| Données du navigateur intégré de Windows | `WebView2/` |

La découverte des extensions lit également le registre et les sources du répertoire de travail : les identifiants du répertoire de travail ont priorité sur les copies utilisateur, tandis que les données conservées des extensions restent dans `~/Ludork` (voir [Stockage global et par projet](<../Développement et installation d’extensions/Installer et gérer les extensions.md#stockage-global-et-par-projet>)).

Les fichiers du projet, les sorties de compilation et `EditorCache` restent dans chaque projet (pour un projet incluant un serveur, sauvegardez également `Main.proj`, les sources `Server/` et les éventuelles données de test locales de `Server/data/`) ; les configurations du runtime de jeu et les sauvegardes conservent leurs propres répertoires, les mots de passe de signature résident dans le stockage d’identifiants du système d’exploitation, et macOS gère son cache WebKit séparément.

> **Avertissement :** sur Windows, les désinstallateurs MSI et EXE cochent **Supprimer les données utilisateur** par défaut, ce qui supprime l’intégralité du répertoire `~/Ludork` de l’utilisateur initiateur dont l’identité a été vérifiée — y compris toutes les extensions, les enregistrements, les préférences, les journaux, les caches de modèles, les données du navigateur et les index de signature.
>
> Quittez Ludork et sauvegardez les fichiers nécessaires avant de désinstaller, ou décochez l’option pour conserver vos données. Les projets situés hors de `~/Ludork` (comme `~/LudorkProjects`) et les données des autres utilisateurs ne sont jamais supprimés. La suppression de l’application macOS laisse `~/Ludork` intact.

| Désinstallateur | Paramètre | Comportement |
|---|---|---|
| **MSI Windows** | `REMOVE_USER_DATA=0` (conserver) / `1` (supprimer, par défaut) | Ne s’exécute que lors d’une désinstallation complète explicite, après validation de la transaction de suppression (jamais pendant une réparation ou une mise à niveau majeure). Les erreurs de suppression sont signalées et peuvent nécessiter un nettoyage manuel. Les comptes de service et les sessions dont l’utilisateur initiateur ne peut pas être vérifié doivent passer `REMOVE_USER_DATA=0`. |
| **EXE Windows** | `/REMOVEUSERDATA=0` (conserver) / `1` (supprimer, par défaut) | Respecté lors d’une désinstallation interactive ou silencieuse, tout en conservant l’entrée de désinstallation Windows. Si un autre administrateur fournit les identifiants UAC, s’il n’existe pas de bureau interactif ou si l’utilisateur initiateur ne peut pas être confirmé, les données utilisateur sont préservées et un nettoyage manuel est demandé, plutôt que de substituer le répertoire de l’administrateur ou de l’utilisateur du bureau. |

Si un nettoyage manuel est nécessaire, connectez-vous en tant qu’utilisateur concerné, sauvegardez tout ce qui est nécessaire et ne supprimez que le répertoire `~/Ludork` de cet utilisateur.

### Déplacer les données existantes de l’éditeur

Hormis l’analyse des extensions du répertoire de travail, les anciens emplacements de stockage ne sont ni lus ni migrés automatiquement (Windows stockait auparavant les données dans le répertoire d’installation, et les exécutions depuis le dépôt pouvaient utiliser le répertoire de travail ou le dépôt ; macOS conservait auparavant les paramètres et les index de signature dans `~/Library/Application Support/Ludork`, tandis que les extensions publiées et les caches de modèles utilisaient déjà `~/Ludork`).

1. Quittez Ludork et sauvegardez les fichiers nécessaires **avant de désinstaller une ancienne version**.
2. Installez la nouvelle version. Pour conserver les extensions existantes, décochez l’option **Installer les extensions officielles** de l’installateur EXE ou passez `INSTALL_OFFICIAL_PLUGINS=0` au MSI (restaurer les extensions avant une installation avec cette option activée les écrase).
3. Restaurez les préférences au [format actuel de la plateforme](#préférences-globales-de-léditeur), les index de signature et les caches de modèles dans `~/Ludork`, en sauvegardant d’abord les fichiers de destination existants. Restaurez `Plugins` et `plugins.json` ensemble depuis la même sauvegarde.

Les entrées du stockage d’identifiants du système et les fichiers du projet n’ont pas besoin d’être déplacés.

## Raccourcis globaux

Le modificateur principal est `Ctrl` sur Windows et `Command` sur macOS.

| Raccourci | Action |
|---|---|
| `Ctrl/Command+N` | Nouveau projet |
| `Ctrl/Command+O` | Ouvrir un projet |
| `Ctrl/Command+S` | Enregistrer |
| `Ctrl/Command+Z` | Annuler |
| `Ctrl/Command+Shift+Z` ou `Ctrl/Command+Y` | Rétablir |
| `Ctrl/Command+W` | Fermer la fenêtre de projet actuelle |
| `Command+Q` (macOS) | Quitter Ludork |
| `Ctrl/Command+0` | Rétablir le zoom de la vue sous le pointeur ou, à défaut, de celle qui a le focus. Le zéro du pavé numérique fonctionne aussi. |
| `Ctrl/Command+1` | Mode tuile |
| `Ctrl/Command+2` | Mode acteur |
| `F1` | Documentation Ludork |
| `F3` | Configuration du jeu |
| `F4` | Configuration système |
| `F5` | Vue d’ensemble de l’animation |
| `F6` | Aperçu des particules communes |
| `F7` | Données des tilesets |
| `F8` | Fonctions communes |
| `F9` | Variables du jeu |
| `F10` | Données générales |

Dans une fenêtre de graphe, `F9` ajoute ou supprime un point d’arrêt si vous avez sélectionné un seul nœud d’exécution accessible. Pendant une pause, le [débogueur de Blueprints](<Exécution, débogage et empaquetage.md#débogueur-de-blueprints>) utilise `F5`, `F10`, `F11` et `Shift+F11`. Après un arrêt sur erreur, seule la touche `F5` permet de reprendre.

- Les cartes du monde, les courbes et les arbres de références se recadrent sur leur contenu. Les autres vues retrouvent leur échelle par défaut, généralement 100 %. Dans l’explorateur de fichiers, seul l’onglet actif change. Le raccourci ne modifie aucune propriété des acteurs ou des ressources et reste inactif pendant la saisie de texte ou de nombres.
- Dans l’éditeur de Blueprint, **`F2`** renomme l’onglet d’événement sélectionné. Quand la liste des composants a le focus, cette touche renomme un composant déclaré dans le Blueprint actuel. La racine et les composants hérités ne peuvent pas y être renommés. La même touche renomme une fonction commune dans sa fenêtre, une étiquette temporelle dans l’éditeur d’animation ou de particules communes, ou un fichier dans l’Explorateur de fichiers sous Windows et Linux. L’Explorateur de fichiers sous macOS ne prend pas en charge `F2`. Le raccourci fonctionne même sans indication à l’écran.
- **Touches des boîtes de dialogue :** les boîtes de dialogue d’information et d’erreur à un seul bouton se ferment avec `Enter`, `Return`, `Space` ou `Escape`. Les boîtes de dialogue de confirmation se valident avec `Enter`, `Return` ou `Space`, et s’annulent avec `Escape`.

## Édition et enregistrement

Les valeurs par défaut affichées dans les champs ne sont écrites que lorsqu’elles sont modifiées. Les champs de fichier effaçables affichent **Effacer** en tête de chaque liste de répertoires et de filtres de fichiers (sélectionnez-le puis cliquez sur **Ouvrir**, appuyez sur `Enter` ou double-cliquez pour effacer ; **Annuler** ou `Escape` conserve la valeur précédente). Les boîtes de dialogue d’enregistrement, les imports de plusieurs fichiers et les sélecteurs de fichier obligatoire ne proposent pas **Effacer**.

### Enregistrement et verrous de progression

- **Enregistrement global :** les modifications des ressources gérées et les renommages ou déplacements de ressources restent en mémoire jusqu’à l’enregistrement (**Ne pas enregistrer** restaure les chemins enregistrés). Chaque bouton Enregistrer et `Ctrl/Command+S` écrit tous les documents modifiés (y compris ceux qui ne sont pas ouverts) ; Compiler, Exporter, Lancer, l’empaquetage du jeu et la conversion Standalone invoquent le même flux d’enregistrement. Un enregistrement réussi n’affiche aucune boîte de dialogue ; les échecs ne signalent que les éléments en échec et leurs erreurs. L’enregistrement normal valide les Blueprints modifiés, tandis que l’enregistrement forcé peut conserver des graphes inachevés. [Configuration du jeu](<Paramètres du projet et organisation des ressources.md#configuration-du-jeu>) est écrite immédiatement à la confirmation.
- **Verrous d’opération :** l’enregistrement, la suppression, les transferts de fichiers, les renommages, Annuler et Rétablir désactivent temporairement l’édition, le changement de projet et la fermeture des fenêtres. Les opérations longues (y compris les vérifications de références avant suppression) affichent une boîte de dialogue de progression animée non annulable indiquant l’étape, le fichier en cours et le nombre d’éléments terminés, et cèdent la place à toute invite de confirmation. Si des fichiers du projet ou des fichiers externes changent pendant la validation, l’éditeur vous demande de réessayer.
- **Marqueurs de modifications non enregistrées :** les documents modifiés affichent `*` dans l’Explorateur de fichiers, les titres de fenêtre et les sélecteurs de ressource. Fermer une fenêtre de ressource conserve les modifications non enregistrées jusqu’à la fermeture du projet. Fermer ou remplacer un projet liste les fichiers non enregistrés avec **Enregistrer**, **Ne pas enregistrer** et **Annuler** ; un échec d’enregistrement conserve les marqueurs de modification et empêche la fermeture.

### Annuler, Rétablir et déplacements en attente

- **Historique par fichier :** Annuler et Rétablir agissent sur le fichier actif (jusqu’à `100` étapes). Les fenêtres qui affichent le même fichier partagent les données et l’historique, y compris après fermeture et réouverture. Une saisie continue de texte ou de nombres dans un même champ est fusionnée en une seule étape (terminée par un changement de contrôle ou de vue, une mise à jour automatique, Enregistrer, Annuler ou Rétablir) ; les boutons, les cases à cocher et les sélections constituent des étapes individuelles.
- **Barrières de références :** Annuler ne peut pas restaurer les références vers des ressources supprimées, ni les chemins de ressources indisponibles ou renommés, ni les identifiants de membres des données générales (les étapes rejetées laissent le document et l’historique inchangés). Les mises à jour automatiques des références insèrent une barrière d’annulation marquée dans chaque fichier cible mis à jour (y compris les fichiers non ouverts) : les modifications ultérieures restent annulables, mais Annuler s’arrête à la barrière et indique sa source. Annuler ou rétablir le renommage source met à jour les cibles d’après leur contenu actuel et place une nouvelle barrière, en préservant les modifications sans rapport. L’enregistrement préserve l’historique et les barrières.
- **Chemins de ressources en attente :** sélectionnez un fichier ou un dossier dans l’Explorateur de fichiers pour annuler ou rétablir son changement de chemin (annuler le déplacement d’un dossier préserve les modifications indépendantes ultérieures de ses enfants). Enregistrez les déplacements en attente avant de copier, supprimer, importer, créer ou écrire des fichiers à leurs chemins source ou destination ; les renommages et déplacements supplémentaires restent autorisés.
- **Conflits de modifications externes :** **Conserver la mémoire** accepte le contenu du disque tout en conservant les chemins en attente, les références mises à jour et Annuler/Rétablir (échoue sans modifications partielles si une source est manquante ou si la destination est occupée). **Utiliser le disque** annule les déplacements en attente concernés et restaure les références reconnues vers les chemins enregistrés tout en préservant les modifications sans rapport, mais ne restaure pas les fichiers manquants et n’efface pas leurs références.

## Explorateur de fichiers et arbre des références

**Explorateur de fichiers** parcourt `Assets` et `Data` à l’aide de la liste des sources et du fil d’Ariane (la remontée s’arrête à la racine sélectionnée).

### Onglets, navigation et disposition

- **Onglets multiples :** cliquez sur **＋** à côté de **Console** ou choisissez **Affichage → Nouvel onglet de l’explorateur de fichiers**. Le premier onglet **Explorateur de fichiers** reste ouvert en permanence ; les onglets supplémentaires sont numérotés et affichent **×**. Les nouveaux onglets héritent du répertoire et des préférences d’affichage de l’Explorateur de fichiers le plus récemment actif, avec une recherche, un historique et une sélection vides ; fermer un onglet supplémentaire actif donne le focus à l’onglet situé à sa gauche.
- **Historique et Localiser :** naviguez dans l’historique de chaque onglet via **Précédent** / **Suivant**, `Alt+Left` / `Alt+Right` ou les boutons latéraux de la souris (ce qui restaure la recherche, les dossiers déployés, la sélection, le défilement et les préférences d’affichage ; naviguer après un retour en arrière efface l’historique avant ; actualiser, changer la sélection ou la recherche, ou changer d’onglet n’ajoute aucune entrée).
  - **Localiser** sur une ressource cible l’Explorateur de fichiers le plus récemment actif, même lorsque Console est active. La réouverture restaure les onglets, les répertoires, les préférences d’affichage et l’onglet actif selon [Main.proj](<Paramètres du projet et organisation des ressources.md#mainproj>) ; la recherche, l’historique, la sélection et le défilement ne valent que pour la session.
- **Vues et zoom :** la vue en liste déploie et replie les dossiers sur place (un double-clic entre dans le dossier ; `Right` déploie ou sélectionne le premier enfant ; `Left` replie ou sélectionne le parent ; le déploiement dure jusqu’à la fin de la session), tandis que la vue en icônes et les résultats de recherche sont à plat. Zoomez entre `50%–200%` avec `Ctrl/Command+wheel` ou le curseur en bas à droite, et appuyez sur `F5` pour actualiser les modifications externes.
- **Recherche :** correspond aux noms de fichiers sans tenir compte de la casse, dans le répertoire courant et ses sous-répertoires (y compris les ressources non enregistrées, à l’exclusion des dossiers qui sont des liens symboliques). Vider le champ, changer de répertoire ou localiser quitte la recherche.
- Dans les vues en icônes et en liste, les fichiers de `Data/Materials` affichent la [première image du matériau](<Matériaux.md#créer-et-affecter>), y compris les modifications non enregistrées.
- **Aperçus des médias :** les fichiers image et vidéo affichent des miniatures lorsqu’ils sont pris en charge (voir [Aperçus des acteurs](<../PreviewHost/Aperçus UI, acteurs, particules et sous-titres.md>) pour le JSON des Blueprints). Appuyez sur `Space` sur un fichier image, audio ou vidéo (ou utilisez le volet droit d’un sélecteur de fichier) pour un aperçu local qui démarre en pause, avec des commandes de lecture, de navigation et de volume (`Escape` ferme). L’aperçu s’appuie sur les codecs du système (Windows nécessite le runtime Edge WebView2), ne requiert ni l’option FFmpeg ni une compilation native, et signale les fichiers non pris en charge ou endommagés.

### Opérations sur les fichiers, suppression et arbre des références

- **Menus contextuels et glisser-déposer :** faites un clic droit sur une entrée pour les actions sur l’élément, ou sur un espace vide pour le menu du répertoire courant. Les onglets de l’Explorateur de fichiers partagent les fichiers copiés et coupés au sein du même projet. Coller ou déposer cible directement un dossier, le dossier contenant d’un fichier, ou le répertoire courant sur un espace vide (y compris les dossiers déployés et les résultats de recherche) ; `Ctrl/Command+V` utilise l’entrée sélectionnée, ou le répertoire courant si aucune ou plusieurs entrées sont sélectionnées.
  - Faites glisser n’importe quelle entrée sélectionnée pour déplacer le groupe (cliquer et relâcher sans glisser ne sélectionne que cette entrée ; les dossiers ne peuvent pas être déplacés dans eux-mêmes ni dans leurs descendants). Faites un clic droit et choisissez **Afficher dans l’Explorateur de fichiers** (Windows) ou **Afficher dans le Finder** (macOS) pour ne révéler que l’entrée cliquée (désactivé pour les entrées non enregistrées ; n’enregistre jamais les modifications en attente).
- **Noms :** lors de la création d’un dossier ou du renommage d’un fichier ou d’un dossier, l’Explorateur de fichiers supprime les espaces en début et en fin de nom et refuse les [noms de périphériques réservés](<../Premiers pas/Modèles de projet.md#référence-des-modèles>) sur toutes les plateformes.
- **Duplication et conflits de déplacement :** dupliquez un dossier sur place avec `Ctrl/Command+C` suivi de `Ctrl/Command+V` (en cas de conflit, `_copy`, `_copy2` sont ajoutés avant les extensions de fichier ; les dossiers copiés apparaissent une fois la copie terminée). Une coupe ou un glissement provoquant des destinations en double ou des collisions de noms rejette l’intégralité du déplacement (les éléments coupés restent dans le presse-papiers, prêts à être collés après résolution des conflits). En cas d’erreur disque pendant un déplacement, l’éditeur tente un retour arrière, signale tout fichier non remis en place et conserve les éléments restants coupés dans le presse-papiers.
- **Arbre des références et création :** l’arbre des références affiche les références sortantes et entrantes. Double-cliquez sur une ressource gérée pour ouvrir son éditeur, même si elle n’a pas encore été enregistrée. Les cartes s’ouvrent dans l’espace de travail et les membres des données générales dans l’éditeur de leur type. Les fichiers d’assets ordinaires s’ouvrent dans l’application associée par le système. Créez, renommez et déplacez les ressources gérées dans l’éditeur pour que les références reconnues se mettent à jour automatiquement (mettez à jour manuellement les chaînes quelconques et le code source). Créer ou copier une ressource gérée la laisse non enregistrée, sans étape d’annulation de la création ; les renommages apparaissent immédiatement et l’enregistrement global valide les chemins et les références ensemble. Les [répertoires de ressources fixes](<Paramètres du projet et organisation des ressources.md#répertoires-de-ressources-fixes>) imposent des restrictions de chemin supplémentaires.
- **Vérifications avant suppression :** supprimez les références reconnues et enregistrez les fichiers référents avant de supprimer. Pour les fichiers et dossiers de `Assets`, l’Explorateur de fichiers vérifie à la fois les données actuelles et les dernières données enregistrées du projet (y compris le contenu des dossiers imbriqués) et bloque toute la sélection si elle est référencée, en listant chaque ressource, fichier référent et champ (supprimez d’abord les fichiers référents plutôt que de les supprimer en même temps).
- **Mise à la corbeille et récupération :** les suppressions confirmées déplacent les fichiers enregistrés vers la Corbeille de Windows ou la Corbeille de macOS (les éléments qui ne peuvent pas être mis à la corbeille sont conservés, tandis que ceux déjà mis à la corbeille restent supprimés). La mise à la corbeille préserve le dernier chemin et le dernier contenu enregistrés sur le disque et abandonne les modifications non enregistrées ; les ressources jamais enregistrées disparaissent sans copie récupérable. Les ressources supprimées quittent les documents et listes gérés, de sorte que l’enregistrement ne les recrée pas ; Annuler dans l’éditeur ne peut pas annuler la suppression d’une ressource (restaurez-la depuis la Corbeille puis rouvrez le projet ; les suppressions d’éléments à l’intérieur d’un document utilisent l’annulation du document).

### Ouverture dans des éditeurs externes

Le menu d’ouverture en haut à droite propose toujours le gestionnaire de fichiers du système (qui ouvre le répertoire actif) et mémorise votre sélection comme cible préférée ; il revient au gestionnaire de fichiers du système lorsque celle-ci est indisponible sur un autre projet ou une autre machine, sans écraser la préférence.

Il liste VS Code et Cursor installés, ainsi que CLion et Visual Studio 2022 (Windows) installés pour les projets C++ Source. VS Code, Cursor et CLion ouvrent la racine du projet quel que soit le chemin actuel de l’Explorateur de fichiers. Lorsque `.idea` ou `.vs` est absent, ouvrir CLion ou Visual Studio affiche une invite (**Initialiser l’environnement IDE**) avant d’exécuter le générateur d’environnement du projet (annuler laisse le projet inchangé) ; Visual Studio ouvre le fichier `Main.sln` généré à la racine.

## Console et moniteur de performances

**Console** collecte les sorties des extensions, de la compilation et du runtime, et n’accepte des entrées que lorsqu’une connexion runtime compatible est active. La saisie est désactivée pendant la connexion du débogueur de Blueprints et pendant les pauses.

Cliquez sur la loupe près du champ de commande ou appuyez sur `Ctrl/Command+F` dans la console pour rechercher du texte dans les 5 000 dernières lignes, même quand le jeu est arrêté. La recherche ignore la casse par défaut et surligne toutes les occurrences sans masquer les autres lignes. Appuyez sur `Entrée` pour passer à l’occurrence suivante, sur `Maj+Entrée` pour revenir à la précédente et sur `Échap` pour fermer la recherche. L’arrivée de nouveaux messages ne fait pas défiler la vue jusqu’en bas.

La sortie de Console est écrite dans `~/Ludork/Log/<project-key>/Ludork.log`, indexée par le chemin absolu du projet, de sorte que des projets homonymes dans des dossiers différents restent séparés. Chaque nouvelle session archive le journal précédent avec son horodatage de modification ; déplacer ou renommer un projet crée un nouveau répertoire de journaux, tandis que les journaux précédents restent sur le disque.

![Sortie de Console après l’exportation d’un projet](../../../images/editor/console-output.webp)

Ouvrez **Édition → Outils de développement et paramètres → Moniteur de performances** pour suivre un jeu local démarré avec [Lancer](<Exécution, débogage et empaquetage.md#compiler-exporter-et-lancer>). Vous pouvez ouvrir le moniteur avant ou pendant la partie ; fermer la fenêtre arrête l’échantillonnage local. Les projets Standalone ne prennent en charge que le suivi local et masquent la barre d’outils des appareils.

### Connecter le moniteur à un jeu mobile

Utilisez un projet C++ Source pour suivre un jeu sur un appareil. Installez un [paquet avec le suivi des performances activé](<Exécution, débogage et empaquetage.md#empaquetage>), lancez le jeu et ouvrez la scène à examiner.

| Appareil | Système de l’éditeur | Conditions de détection |
|---|---|---|
| Android | Windows ou macOS | Installez Android Studio et l’outil ADB du SDK. Autorisez le débogage USB ou démarrez un émulateur Android ARM64 compatible. |
| HarmonyOS | macOS | Installez DevEco Studio avec HDC et branchez un appareil autorisé pour le débogage. Si HDC indique `localhost`, le moniteur affiche le nom du modèle lorsqu’il est disponible. |
| iOS | macOS | Branchez un iPhone ou un iPad en USB et faites confiance au Mac. L’éditeur utilise le service système `usbmuxd`, et Xcode peut fournir le nom et la disponibilité des appareils. Le simulateur iOS est exclu. |

Un émulateur permet de vérifier que le moniteur se connecte et reçoit des mesures, mais les durées d’image dépendent alors de l’ordinateur hôte ; utilisez un appareil physique pour évaluer les performances d’un modèle précis.

Cliquez sur **Rechercher des appareils** pour explorer les appareils connectés. L’éditeur ignore les plateformes dont les outils manquent et signale sous la barre d’outils les appareils indisponibles ou en attente d’autorisation. La liste affiche la plateforme, l’appareil, l’identifiant d’application et la version de chaque jeu actif doté d’un protocole compatible et du même [identifiant de projet](<Paramètres du projet et organisation des ressources.md#mainproj>) (les versions du jeu peuvent différer). La recherche ne lance pas le jeu et ne collecte pas d’images ; un iPhone ou iPad prêt sans jeu correspondant est ignoré sans avertissement de connexion afin de laisser les autres appareils accessibles.

Sélectionnez une cible et cliquez sur **Connecter** dans les 60 secondes pour démarrer les mesures dans la scène en cours sans réinstaller ni redémarrer le jeu. Chaque instance n’accepte qu’un seul moniteur à la fois : si un autre moniteur s’est connecté après votre recherche, **Connecter** indique que le jeu est déjà utilisé. Relancez la recherche si le jeu redémarre, si la connexion est interrompue, si la sélection expire ou une fois l’autre moniteur déconnecté.

Cliquez sur **Déconnecter** pour arrêter l’échantillonnage tout en gardant le graphique visible avec la plateforme, le nom de l’appareil et la version du jeu. Vous pouvez alors rechercher un autre jeu ou choisir **Jeu local** pour reprendre le suivi local (changer de source efface le graphique). Déconnecter le moniteur ou fermer sa fenêtre laisse le jeu tourner.

![Moniteur de performances connecté à un jeu dans l’émulateur Android](../../../images/editor/console-performance.webp)

### Lire les temps par image

Le Moniteur de performances conserve les 30 dernières secondes de mesures. Utilisez la molette sur le graphique ou faites glisser la barre de défilement horizontale pour examiner une fenêtre de cinq secondes ; le graphique et les statistiques restent sur cet intervalle tant qu’il reste en mémoire. Survolez une image pour l’inspecter et cliquez pour la verrouiller ; cliquez de nouveau sur cette image, choisissez **Suivi en direct** ou faites défiler jusqu’au bord droit pour revenir au direct.

Sur ordinateur comme sur mobile, le jeu envoie les mesures par lots de 30 images principales. **Intervalle** mesure le temps écoulé entre le début de l’image sélectionnée et le début de l’image suivante selon l’horloge du jeu — un intervalle de 50 ms donne `1000 ÷ 50 = 20` FPS pour l’image sélectionnée. Cette fréquence correspond à celle du moteur ; l’écran peut afficher les images à une fréquence différente. L’échelle verticale s’adapte au pic de FPS visible, et un trait bleu en pointillés marque la [fréquence cible du jeu](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/GlobalCore/Scènes et système.md#sémantique-de-la-fréquence-dimages>) lorsqu’elle est positive et comprise dans l’échelle. Sur mobile avec la synchronisation verticale activée, la fréquence mesurée peut dépasser cette cible.

**Images** compte les images échantillonnées dans la vue et **Intervalles** compte les paires valides de débuts d’image consécutifs (les 30 premières images donnent 29 intervalles) ; la moyenne de FPS égale le nombre d’intervalles valides divisé par leur durée totale en secondes. Si la connexion reste ouverte lorsque le jeu mobile revient au premier plan, un nouvel historique démarre afin que le temps passé en arrière-plan n’affecte pas les FPS. Les lots manquants laissent des interruptions sur la courbe et le moniteur en indique le nombre. Si les cinq secondes affichées ne contiennent aucun intervalle valide, la grille, l’axe temporel et la barre de défilement restent visibles tandis que des tirets remplacent les valeurs de FPS et de mémoire et que le panneau de détails reste vide ; faites défiler jusqu’à une plage contenant des mesures ou choisissez **Suivi en direct**.

**Actif** mesure le travail effectué dans l’image, y compris l’attente dans **Present/VSync** (ce temps de présentation ne permet pas d’estimer la durée d’exécution du GPU). **Runtime** inclut déjà les mises à jour affichées dans le panneau **Logique** ; ne les comptez pas deux fois. La mémoire du processus s’affiche en Mio pour le lot de l’image sélectionnée, ou sous forme de tiret si elle est indisponible.

### Streaming des textures

Dans le panneau **Image principale**, **Texture Upload** (`textureUpload`) indique le temps de transfert des textures en millisecondes pour l’image sélectionnée, et les cinq lignes situées dessous affichent l’instantané `textureStreaming` capturé avec cette image (y compris lors de la consultation de l’historique).

La version 1 du protocole de profilage exige ces deux champs pour chaque image principale. En mode **Jeu local**, l’éditeur ignore les images dont un champ manque ou est invalide tout en conservant les images valides du même lot, et journalise dans la Console une fois par lot les champs concernés et les indices d’images à partir de zéro (par exemple, `mainFrames[1,4].textureUpload` désigne la deuxième et la cinquième image). Sur un appareil mobile, un lot invalide met fin à la session.

| Mesure | Interprétation |
|---|---|
| Textures | Nombres cumulés d’accès réussis au cache, de requêtes fusionnées, de décodages, de transferts, d’échecs et d’annulations. |
| Temps et volume | Durées cumulées de décodage et de transfert en ms, et volume total transféré en Mio. |
| Requêtes | Nombre de requêtes en attente, en cours de décodage et prêtes au transfert à cet instant. |
| Mémoire | Volume de données décodées en attente de transfert et pic atteint jusque-là, en Mio. |

### Échantillons de streaming du monde

Lors du profilage d’un monde composite, le Moniteur de performances inclut un instantané `worldStreaming` facultatif (omis pour les cartes ordinaires et les ticks non profilés) :

| Champ | Signification |
|---|---|
| `queueDepth` | Régions enfants en attente dans la file de streaming. |
| `reading` | Régions actuellement à l’état `Reading`. |
| `prepared` | Régions chargées à l’état `Prepared`. |
| `active` | Régions à l’état `Active`. |
| `dormant` | Régions chargées à l’état `Dormant`. |
| `cacheBytes` | Estimation prudente du cache des régions qui ne sont pas à l’état Active (et non un total exact de la mémoire du processus, de Lua, du code natif ou du GPU). |
| `publishMilliseconds` | Temps consacré à la conversion et à la publication des régions pendant le tick de logique. |
| `visibleTileChunks` | Chunks `TileLayer` distincts de 32×32 cellules soumis par les calques enfants visibles lors du dernier dessin. |
| `activeActors` | Acteurs actuellement présents dans les lots de mise à jour et de rendu Active du monde. |
