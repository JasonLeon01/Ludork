# Vue d’ensemble du modèle par défaut

Cette section décrit les fondations communes du démarrage, des scènes, des fenêtres, des ressources, de la configuration et des sauvegardes livrées dans le projet de base **Vide**. Les modèles de jeu spécialisés superposent leurs propres systèmes à cette base — voir [Tour magique](<../../Modèles de jeu/Tour magique/Vue d’ensemble.md>) pour les déplacements dans la tour, les combats, le HUD, les boutiques, les dialogues et les données d’exemple, ou [Modèles de projet](<../../Premiers pas/Modèles de projet.md>) pour choisir le contenu initial.

## Entrée et modules

Le nom de l’application et les paramètres de publication suivent l’[Empaquetage](<../../Guide de l’éditeur/Exécution, débogage et empaquetage.md#empaquetage>). `Scripts/Entry.lua` initialise le runtime et confie le contrôle à la boucle native ; voir [Entrée et ordre des modules](<../Runtime Lua et modules.md#entrée-et-ordre-des-modules>) pour l’ordre de chargement des modules natifs.

Le démarrage appelle explicitement les fonctions ci-dessous — charger leurs modules avec `require` n’initialise pas les services :

| Appel | Responsabilité |
|---|---|
| `Engine.setAppName(...)` | Définit le répertoire utilisateur et les remplacements de ressources de l’application avant le chargement des modules du projet. |
| `Source.Locale.Core.Init()` | Charge les dictionnaires de locale avant de lire la configuration et de choisir la langue. |
| `Source.Configs.Main.LoadOrCreate()` | Lit la [configuration de jeu de la plateforme](<Données d’exécution, configuration et sauvegardes.md#configuration>), en créant les valeurs par défaut si elle est absente. |
| `Source.Data.InitializeRuntime()` | Transmet le callback de configuration et les classes de base d’aperçu à `Global.Data.InitializeRuntime(options)`, ce qui crée les services de données partagés et enregistre les fournisseurs de données et de Blueprint avant la première scène. |
| `Source.System.InstallRuntimeProviders()` | Enregistre le fournisseur de configuration avant la première scène. |
| `Source.System.Init()` | Applique `System.json`, `Audio.json` et `Source.Configs.Gameplay.Apply()` (utilisé par des modèles tels que [Tour magique](<../../Modèles de jeu/Tour magique/Configuration de gameplay et sauvegardes.md#configuration-gameplay-partagée>)), et prépare les ressources d’affichage via `GlobalCore.Display` avant d’entrer dans la boucle native. |

`Entry` initialise aussi la mise à jour des opérations asynchrones et le System natif avant de créer `SceneInit`. Enregistrez les fournisseurs une seule fois par session ; le [rechargement à chaud de Lua](<../Runtime Lua et modules.md#rechargement-à-chaud-de-lua>) ne réexécute pas le démarrage. Voir [Données d’exécution, configuration et sauvegardes](<Données d’exécution, configuration et sauvegardes.md>) pour les chemins de configuration et de sauvegarde.

### Image de démarrage et préparation du cache de `SceneInit`

À chaque lancement, `SceneInit` fait apparaître en fondu une image de démarrage plein écran affichant `"Made With Ludork Engine"` en blanc, centré sur un fond gris :

- **Durée :** apparition en fondu sur `0.30` seconde, visibilité complète pendant au moins `0.20` seconde (ou plus longtemps, jusqu’à la fin des vérifications initiales du cache), puis disparition en fondu sur `0.25` seconde avant d’afficher l’arrière-plan Init, la barre de progression et le libellé d’étape.
- **Étapes de préparation :** pendant le fondu d’apparition, `SceneInit` détermine quels matériaux doivent être exportés, quels shaders doivent être compilés et quelles animations doivent être compressées. Sa [tâche requise](<../../Premiers pas/Ludork Lua avancé.md#tâches-coopératives-et-lots-de-fichiers>) exécute ces trois étapes dans l’ordre (en sautant celles qui n’ont rien à faire), puis charge les données de jeu partagées.
- **Progression et achèvement :** chaque étape active occupe une part égale de la barre de progression, avec un libellé localisé en dessous. Lorsque tous les caches sont à jour, le seul libellé est `"Loading game data..."`. L’achèvement de la tâche ouvre la scène de titre ; tout échec d’une opération requise arrête le démarrage. Voir [Planification des caches graphiques](<../Modules globaux et Core/Core Modules/Engine/Cartes et matériaux.md#planification-des-caches-graphiques>).

Le comportement en arrière-plan et à la reprise sur mobile suit le [cycle de vie SceneBase](<../Modules globaux et Core/Core Modules/GlobalCore/Scènes et système.md#scenebase>).

## Organisation du gameplay

| Chemin | Responsabilité |
|---|---|
| `Scripts/Global` | Infrastructure partagée (`Global.Data`, audio de carte sous `Global.Audio`, `Global.Utils.MapPath`). Séparée du démarrage du projet et des requêtes de gameplay par le contrat des [services de données](<Données d’exécution, configuration et sauvegardes.md#services-de-données>). |
| `Scripts/Source/MapActors` | Classes d’acteurs de carte réutilisables. |
| `Scripts/Source/Utils` | Aides de gameplay, dont les modules d’implémentation Enemy et GameInstance et `Source.Utils.AnimationCache`. Les scènes, fenêtres et composants résident dans leurs propres répertoires sous `Scripts/Source`. |
| `Scripts/GlobalFunctions` | Bibliothèques indépendantes de fonctions Blueprint Lua (chemins commençant par `GlobalFunctions.`, distincts du module racine natif). |
| `Scripts/Internal` | Fondations du Débogage en direct et de l’UI, dont les classes de base de fenêtres partagées. |
| `Scripts/Internal/UI` | Views Lua générées depuis `Data/UI` par **Exporter**. Les fichiers UI et de locale générés sont omis des modèles et du contrôle de version ; exportez le projet avant de l’exécuter pour la première fois (voir [Processus de création de l’UI déclarative](<../UI déclarative/Processus de création.md>)). |
| `Scripts/Mixins` | Modules de Mixin de script directement attachables et leurs fichiers compagnons `_meta.lua`. |
| `Data/Blueprints` | Définitions des classes d’acteurs et code Lua généré lors de la [Compilation des Blueprints](<../Scripts Blueprint/Flux d’exécution, événements et variables.md#compilation-des-blueprints>). |
| `Data/Materials` | Graphes de matériaux créés ; `SceneInit` génère les shaders d’exécution et les métadonnées dans le répertoire de données utilisateur (les modèles livrent les graphes sources, pas les caches). |
| `Data/General` | Bases de données générales pour les objets, ennemis, équipements, classes, joueurs, états et effets spéciaux. |
| `Data/Maps`, `Data/Tilesets` | Cartes jouables et définitions de tilesets. |
| `Engine/` | Runtime C++ natif, modules et dépendances. |

Voir [Compilation et organisation des modules](<../../Développement C++ natif/Compilation et organisation des modules.md>) pour la propriété des sources natives et les dépendances.

## Variantes de modèles

Choisissez un modèle C++ Source ou Standalone en suivant [Modèles de projet](<../../Premiers pas/Modèles de projet.md>). Les mises à jour du projet Game ne modifient pas automatiquement les projets existants ; appliquez les changements projet par projet ou régénérez le modèle.

Un projet C++ Source existant peut être [converti en Standalone](<../../Guide de l’éditeur/Exécution, débogage et empaquetage.md#convertir-un-projet-source-en-projet-standalone>) en préservant le gameplay créé, les déclarations et les exportations actuelles. Voir [Runtime Lua et modules](<../Runtime Lua et modules.md>) pour les règles de propriété de Lua, `Scripts/stub` et `_meta.lua`.
