# Runtime Lua et modules

Ludork exécute Lua 5.5 avec les extensions Standard, LuaSF et les modules natifs du projet. Cette page couvre l’architecture des scripts du projet, les frontières entre modules, le rechargement à chaud, la gestion des erreurs et les déclarations de l’espace de travail.

Vous découvrez Lua ? Commencez par [Bases du Lua](<../Premiers pas/Bases du Lua.md>), puis lisez [Ludork Lua avancé](<../Premiers pas/Ludork Lua avancé.md>) pour les ajouts de langage propres à Ludork (`class`, `bool`, `list`, `dict`, la copie, les aides pour le système de fichiers et `asyncio`).

| Modèle | Le plus adapté à | Source principale |
|---|---|---|
| Graphe Blueprint | Événements visuels traduits en Lua lors de la [Compilation des Blueprints](<Scripts Blueprint/Flux d’exécution, événements et variables.md#compilation-des-blueprints>) | `Data/Blueprints/**/*.json` |
| Classe Lua | Systèmes réutilisables et types de gameplay | `Scripts/**/*.lua` |
| Mixin de script | Comportement Lua attaché directement à une classe Blueprint | `Scripts/Mixins/**/*.lua` plus le `_meta.lua` de même nom |
| UI déclarative | Ressources JSON et arbres de View typés générés | `Data/UI/**/*.json`, les `Scripts/Internal/UI/**/*.lua` générés et les stubs correspondants |
| Comportement UI | Fondations écrites à la main et Controllers métier | `Scripts/Internal/UIBase` ; les Controllers privés à l’intérieur des modules de fenêtre ; les modules `Controller.lua` indépendants de ligne et de scène |

> **Important :** Une chaîne d’héritage de Blueprint utilise soit le mode graphe, soit le mode Mixin de script ; ne changez pas de mode à l’intérieur d’une même chaîne.

## Entrée et ordre des modules

Le démarrage natif exécute le script passé comme premier argument de ligne de commande, ou `Scripts/Entry.lua` lorsqu’aucun argument n’est fourni. Le démarrage ne lit aucune configuration locale du projet ni aucun paramètre `script` pour choisir le fichier d’entrée.

Chargez les modules natifs racines dans l’ordre ci-dessous, terminez les appels `require` directs, puis déclarez les alias locaux :

```lua
local Engine = require("Engine")
Engine.setAppName("MyGame")

local GlobalCore = require("GlobalCore")
local GlobalFunctions = require("GlobalFunctions")
local Logging = require("Global.Utils.Logging")

local Input = Engine.Input
local System = GlobalCore.System
local ManagerFunctions = GlobalFunctions.Manager
```

### Frontières des modules et règles de chargement

- **`GlobalFunctions` natif ou Lua** : Le module natif `GlobalFunctions` expose `Components`, `UI`, `NodeGraph` et `Manager`. Les bibliothèques de fonctions Blueprint Lua situées sous `Scripts/GlobalFunctions` sont des modules distincts, chargés par leur chemin complet (par exemple `require("GlobalFunctions.Math")`), et ne sont pas des membres de la table racine native.
- **Restrictions des bibliothèques de fonctions Blueprint** : Les modules sous `Scripts/GlobalFunctions` ne doivent pas appeler `require` à la portée du module (y compris pour les modules natifs) ; résolvez les dépendances à l’intérieur des fonctions, à la première utilisation, afin que les bibliothèques se chargent sans cycle. Leurs chemins et les noms qu’elles exportent ne doivent pas entrer en collision avec les liaisons C++ `GlobalFunctions`. Exécutez `ludork-toolchain check global-functions <repository-root>` pour valider ces règles statiquement ; l’outil signale aussi les chaînes mal formées, les commentaires longs et les littéraux numériques, avec le fichier, la ligne et la colonne.
- **Ni agrégateurs, ni imports paresseux improvisés** : Chargez les modules du projet par leur chemin pointé complet et n’ajoutez pas d’agrégateurs `init.lua` au niveau des répertoires. En dehors des bibliothèques de fonctions Blueprint, utilisez des appels `require` directs au niveau supérieur ; ne différez un `require` que pour casser un véritable cycle de dépendances, ou à une frontière explicite de première utilisation (comme la fabrique d’une fenêtre facultative) dont le cycle de vie appartient à la scène ou à la fonctionnalité englobante.
- **Sens des dépendances entre couches** : Les dépendances statiques vont des modules natifs racines (y compris `GlobalFunctions` natif) vers `Scripts/Global`, et de `Scripts/Global` vers `Scripts/Source`. Les implémentations et les déclarations de `Scripts/Global` ne doivent dépendre ni des modules ni des types de `Scripts/Internal` ou de `Scripts/Source`, y compris indirectement par l’intermédiaire des bibliothèques de fonctions Blueprint Lua. `Scripts/Internal` et `Scripts/GlobalFunctions` peuvent tous deux dépendre de `Source`.
- **Injection du comportement du projet dans Global** : Une infrastructure générique peut résoudre des noms de modules opaques fournis par les données, mais ne doit pas coder en dur des modules métier de couches supérieures. Injectez les callbacks et les objets de classe du projet au démarrage via [`Global.Data.InitializeRuntime(options)`](<Gameplay par défaut/Données d’exécution, configuration et sauvegardes.md#services-de-données>).
- **Constantes partagées** : `Engine.ResourceFileConstants` expose les suffixes des ressources natives. `Source.Configs.MapConstants` définit les identifiants des cartes. Le modèle Tour magique définit ses tags de gameplay dans `Source.Configs.GameplayConstants`. Les énumérations publiques se trouvent dans `Enums.*`.
- **Classes et encapsulation** : Gardez chaque classe réutilisable dans son propre module, qui renvoie la classe. Un module de fenêtre peut définir un Controller privé et exporter l’UI via `Ui.DefineWindow` (voir [Processus de création de l’UI déclarative](<UI déclarative/Processus de création.md>)) ; les modules utilitaires peuvent regrouper des aides apparentées. N’accédez aux membres privés que via `self` ou un appel `super(..., self)` portant sur la même instance — pour tous les autres objets, y compris en accès chaîné ou dynamique, passez par les getters publics, les commandes ou les données.

### Frontières de stockage des scripts et des données

- **Organisation de la racine des scripts** : La racine du jeu utilise une seule forme de stockage des scripts : un répertoire `Scripts/` non archivé ou, dans les paquets natifs avec l’archivage activé, un `Scripts.ldpak` à la racine. Les dispositions mixtes, manquantes ou invalides font échouer le démarrage. Une fois que `Entry` a appelé `Engine.setAppName`, les fichiers non archivés du répertoire de données utilisateur sont prioritaires sur l’une ou l’autre disposition, selon la [recherche des ressources au runtime](<../Guide de l’éditeur/Paramètres du projet et organisation des ressources.md#résolution-des-ressources-au-runtime>).
- **Résolution des modules et chargeurs Lua** : Chaque état Lua expose les modules du projet via `package.preload` et une fonction de recherche dynamique, sans masquer les modules natifs. Les nouveaux modules du répertoire utilisateur se chargent au premier `require` ; les modules déjà en cache dans `package.loaded` ne se réexécutent pas du seul fait que leur fichier a changé. Les Mixins de script se chargent à neuf à chaque exécution, et les états audio utilisent les mêmes sources de script effectives. `loadfile` et `dofile` acceptent `/Game/Scripts/...` avec la sémantique standard de valeur de retour, d’erreur et d’environnement, en plus des chemins physiques ordinaires. Les API généralistes du système de fichiers n’exposent pas le contenu des archives de scripts.
- **Recherche des données** : Les données `Data` non archivées et empaquetées se résolvent par les chemins logiques `Data/...` et `/Game/Data/...`. Lorsqu’un chemin `.json` est absent, `Engine.loadData` et `Engine.dataExists` se rabattent sur une alternative binaire `.ldc` au sein de chaque source, ce qui donne la priorité aux données utilisateur sur les données racines. Les API JSON de la plateforme ne lisent que le chemin exact. Il s’agit d’une frontière de lecture seule du runtime, et non d’un système de fichiers d’archives généraliste.

## Modules d’énumération

Placez les énumérations propres au client dans `Scripts/Enums` et les [énumérations partagées avec le serveur](<../Serveur simple/Déploiement et paramètres de l’éditeur.md#modules-lua-partagés>) dans `Scripts/Common/Enums`. Chaque énumération possède son propre module qui réunit ses constantes, ses annotations EmmyLua et sa documentation d’API dans le fichier source, sans stub miroir. Une énumération écrite à la main déclare une table locale de clés de chaînes et de littéraux scalaires, puis la renvoie, sans dépendances, sans fonctions et sans construction de classe :

```lua
-- Scripts/Enums/StairDirection.lua
---@enum Enums.StairDirection
local StairDirection = {
    None = "None",
    Up = "Up",
    Down = "Down",
}

return StairDirection
```

Chargez une énumération avec `local StairDirection = require("Enums.StairDirection")` et lisez `StairDirection.Up`. Les métadonnées de Blueprint y font référence via `type = { enum = "Enums.StairDirection" }` ; voir [Schémas d’énumération](<Scripts Blueprint/Schéma des métadonnées et décorateurs.md#schémas-dénumération>).

| Module d’énumération de base | Valeurs ou rôle |
|---|---|
| `Enums.WindowTransitionProfile` | `DEFAULT = "Default"`, `MENU = "Menu"` |
| `Enums.EventKey` | `LocaleChanged` |
| `Enums.MapEventKey` | [Notifications de changement sur la carte](<Modules globaux et Core/Global APIs/GameMap.md#notifications-de-changement-sur-la-carte>) |
| `Enums.SaveLoadMode`, `Enums.SaveLoadCloseReason` | [Mode et motif de fermeture de la fenêtre de sauvegarde/chargement](<Gameplay par défaut/Données d’exécution, configuration et sauvegardes.md#sauvegardes>) |
| `Enums.WorldActorState` | Libellés du cycle de vie des acteurs du monde : `NEVER_ACTIVE = "NeverActive"`, `ACTIVE = "Active"`, `DORMANT = "Dormant"` |
| `Enums.WorldPublishPhase` | Libellés de publication des régions : `CONVERT = "convert"`, `BUILD = "build"`, `INDEX = "index"`, `FINALISE = "finalise"` |

Les modèles de jeu spécialisés ajoutent leurs propres modules d’énumération sous `Scripts/Enums/` — voir [Modules d’énumération de Tour magique](<../Modèles de jeu/Tour magique/Vue d’ensemble.md#modules-dénumération-de-tour-magique>).

Les compilations natives génèrent `Enums.Engine.*`, `Enums.GlobalCore.*`, `Enums.GlobalFunctions.*` et `Enums.sf.*`. L’exportation des données enregistrées du projet génère `Enums.GeneralDataKey`, un module `Enums.GeneralData.<TypeName>` par type de données, `Enums.Animation` et `Enums.Particle`. L’éditeur résout ces énumérations de chaînes gérées par le projet directement à partir du catalogue courant (y compris les modifications non enregistrées), tandis que le `require` du runtime charge les modules générés. Considérez les déclarations natives ou les enregistrements de base de données qui en sont propriétaires comme la source de vérité : modifiez ces sources et régénérez, plutôt que de modifier directement les fichiers d’énumération générés.

## Modules et valeurs natifs

Les globales Standard telles que `os.createDirectories`, `os.removeFile`, `zlib` et `base64` sont installées par l’hôte et n’exigent aucun `require`. L’hôte définit aussi la valeur par défaut de `SAVE_AS_LDC` à partir de `LUDORK_SAVE_AS_LDC` ; voir [Sauvegardes](<Gameplay par défaut/Données d’exécution, configuration et sauvegardes.md#format-de-sauvegarde-chiffrement-et-contrat-dui>) pour les règles de format par plateforme et les remplacements du projet. `LudorkRuntime` est une bibliothèque native et non un module Lua : les liaisons Core ne se chargent que via `Engine`, `GlobalCore` et `GlobalFunctions`, sans alias `Runtime` ni `CoreSystem`.

LuaSF enregistre la globale `sf`. Passez des valeurs natives exactes telles que `sf.Vector2i.new(...)`, `sf.Vector2f.new(...)` et `sf.Color.new(...)` chaque fois qu’une API les attend ; les conteneurs natifs et les tables Lua ordinaires ne se convertissent pas implicitement en vecteurs SFML.

Pour les appels LuaSF surchargés, la résolution classe les surcharges correspondantes d’abord selon la proximité des types d’arguments fournis, puis selon le nombre minimal de paramètres omis, et enfin selon l’ordre d’enregistrement (le plus ancien en premier) — par exemple, `sf.Music.new()` sélectionne le constructeur sans argument.

## Mises à jour des opérations asynchrones

Le `Scripts/Entry.lua` par défaut appelle `GlobalFunctions.NodeGraph.initLatent()` pour piloter les mises à jour des opérations asynchrones. Les scripts d’entrée personnalisés doivent aussi l’appeler, même pour un gameplay uniquement en script. Voir [Tâches coopératives et lots de fichiers](<../Premiers pas/Ludork Lua avancé.md#tâches-coopératives-et-lots-de-fichiers>) et [Flux d’exécution, événements et variables](<Scripts Blueprint/Flux d’exécution, événements et variables.md>).

## Durée de vie de session

Le thread principal et toutes les coroutines d’une même VM Lua partagent une seule session native. Les callbacks capturés et les handles opaques survivent aux `yield` des coroutines, ne peuvent pas traverser les VM et deviennent invalides à l’arrêt de la session. Voir [Durée de vie des sessions et des modules](<../Développement C++ natif/Compilation et organisation des modules.md#durée-de-vie-des-sessions-et-des-modules>) pour l’intégration à l’hôte natif.

## Débogage en direct

Le [débogueur de Blueprints](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md#débogueur-de-blueprints>) peut suspendre un graphe avant la création d’une scène de carte. Son panneau d’inspection est en lecture seule. Pour modifier l’état des acteurs, y compris ceux créés pendant le jeu, consultez [Modifier la carte en jeu](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md#modifier-la-carte-en-jeu>). Ces changements concernent uniquement les instances courantes et ne modifient pas les données du projet.

Le module natif reconnaît automatiquement la scène active lorsqu’elle est une instance de `Source.Scenes.MapSceneBase` (ou d’une de ses sous-classes) et qu’elle accepte les requêtes de gameplay ; aucun enregistrement n’est requis dans les scripts du projet. Implémentez l’une des méthodes facultatives suivantes pour synchroniser l’état de gameplay personnalisé avec les modifications en direct :

- `scene:cancelAutoPath()` est appelée avant que le débogage en direct n’arrête le joueur pour le déplacer ou le supprimer. Tour magique l’utilise pour annuler l’itinéraire de déplacement automatique en cours.
- `actor:onAttributeChanged(name, previous)` est appelée après l’écriture d’un champ d’acteur, avec le nom du champ et son ancienne valeur. Dans Tour magique, `ConditionalActor` actualise ici son abonnement de condition ; si l’évaluation de la nouvelle condition échoue, il rétablit l’ancienne valeur et l’abonnement précédent puis signale l’erreur.

## Rechargement à chaud de Lua

Dans un projet C++ Source ou Standalone exécuté à partir des sources `Scripts/` non archivées via [Lancer](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md#compiler-exporter-et-lancer>) dans l’éditeur, enregistrez vos modifications puis saisissez `$r` dans la Console. En cas de pause dans un Blueprint, reprenez l’exécution avant d’envoyer la commande. À la mise à jour suivante de la Console (entre deux callbacks de gameplay), le runtime met à jour les modules du projet chargés et les Mixins de script utilisés, tout en conservant intacts la scène active, les objets vivants et la VM Lua. Les scripts empaquetés ou uniquement compilés ne prennent pas en charge le rechargement à chaud.

### Ce qui est mis à jour et ce qui exige un redémarrage

- **Mis à jour sur place** : Les fonctions nommées existantes sont remplacées en préservant l’identité des modules et des classes, les champs d’instance, les données de module, les constantes, les valeurs par défaut et les valeurs non fonctionnelles capturées. Les références en cache vers les fonctions mises en correspondance (y compris les callbacks natifs) sont redirigées vers les nouvelles fonctions, et les accès ordinaires aux globales peuvent être ajoutés ou supprimés.
- **Inchangé jusqu’à recréation** : Les callbacks anonymes existants et les trames des coroutines suspendues conservent leur corps d’origine (même si les appels aux aides mises en correspondance sont mis à jour). Les constructeurs et les callbacks de cycle de vie ne sont pas réexécutés. Les [processeurs audio](<Gameplay par défaut/Ressources, audio, vidéo et effets.md#audio>) existants conservent leur code jusqu’au démarrage d’une nouvelle lecture.
- **Exige un redémarrage** : Modifier les valeurs par défaut d’une classe, supprimer un module chargé ou un Mixin de script utilisé, modifier les noms exportés, les bases de classe, la nature d’un membre (champ ou fonction) ou les membres de callback natifs, capturer un état incompatible ou utiliser un `_ENV` personnalisé impossible à mettre en correspondance.
- **Portée et exclusions** : Le runtime compile toutes les sources Lua effectives (y compris les remplacements du répertoire utilisateur) avant d’appliquer les changements. `Entry` est vérifié mais non réexécuté, et les modules nouveaux ou non chargés se chargent à la demande via `require`. Les métadonnées, les déclarations, les données JSON, les ressources UI et le code natif sont exclus.

> **Avertissement :** Les échecs de syntaxe, de compatibilité ou d’exécution candidate laissent les définitions existantes intactes et journalisent une erreur dans la Console, mais les effets de bord externes de l’exécution candidate ne peuvent pas être annulés. Redémarrez le jeu après toute erreur susceptible d’avoir modifié des ressources natives ou des objets partagés. Limitez le niveau supérieur des modules aux définitions et aux dépendances, et placez la création de ressources et les abonnements dans des fonctions explicites de démarrage ou de cycle de vie (voir [Entry et modules](<Gameplay par défaut/Vue d’ensemble du modèle par défaut.md#entrée-et-modules>)).

## Journalisation et erreurs

Journalisez les diagnostics du runtime via `Global.Utils.Logging` : `debug` pour le détail de diagnostic, `info` pour les étapes majeures, `warning` pour les problèmes de données récupérables et `error` pour les défaillances irrécupérables. La journalisation ne lève jamais d’exception ; appelez `error` ou `assert` lorsque l’exécution doit s’arrêter.

- **Isolation des callbacks planifiés** : Lorsqu’un callback planifié d’entrée ou de mise à jour par image d’une scène, un callback de mise à jour par image d’un acteur ou un callback d’entrée, de mise à jour par image ou de fin d’animation d’UI lève une erreur Lua, le moteur abandonne cette invocation et affiche le nom du callback et la trace de pile Lua dans la Console. Les appels synchrones effectués dans le callback en échec sont déroulés avec lui, tandis que les modifications d’état antérieures à l’erreur restent appliquées. Les autres callbacks planifiés continuent, et les callbacks répétitifs peuvent s’exécuter à leur prochain tour. Un callback d’appui sur un bouton de la souris qui échoue laisse l’entrée non consommée.
- **Erreurs fatales au démarrage et tâches asynchrones** : Une erreur qui s’échappe du script d’entrée ou de l’initialisation requise abandonne le lancement. Voir [Tâches coopératives et lots de fichiers](<../Premiers pas/Ludork Lua avancé.md#tâches-coopératives-et-lots-de-fichiers>) et [Minuteurs de scène](<Modules globaux et Core/Core Modules/GlobalCore/Scènes et système.md#minuteurs-de-scène>) pour leurs règles d’erreur.
- **Fournisseurs du runtime** : Les fournisseurs du moteur s’enregistrent explicitement pendant le [démarrage](<Gameplay par défaut/Vue d’ensemble du modèle par défaut.md#entrée-et-modules>), jamais comme effet de bord d’un `require`. Les fournisseurs manquants ou en double, les sessions arrêtées et les nombres ou types de valeurs de retour invalides lèvent des erreurs ; renvoyer zéro valeur diffère de renvoyer un `nil`.

## Runtime, déclarations et métadonnées

Les fichiers Lua se répartissent selon leur responsabilité :

- **Modules runtime `.lua`** : Contiennent le comportement d’exécution et les annotations réservées à l’implémentation. Les tables de constantes pures courtes et les tables de configuration simples gardent leurs annotations publiques et leur documentation directement dans le fichier source (comme les énumérations de données pures), sans stub miroir. Cette exception ne s’applique pas aux modules courts dotés de méthodes métier ou d’un comportement de cycle de vie.
- **Déclarations `Scripts/stub/**/*.d.lua`** : Contiennent le reste de la documentation publique et les déclarations LuaLS, sans effet de bord à l’exécution ni appel `require`. Les déclarations purement typées, sans implémentation d’exécution, vivent ici même lorsqu’elles sont courtes. Les types d’énumération des API natives vivent dans leurs déclarations propriétaires, telles que `Engine.d.lua` et `LuaSF.d.lua`.
- **Métadonnées `*_meta.lua`** : Contiennent des métadonnées d’éditeur pures et ne s’exécutent jamais comme scripts de gameplay.

Une déclaration importable par `require` reflète le chemin de son module d’exécution et commence par `---@meta <module.path>` (par exemple, `Global/Pool.d.lua` déclare `---@meta Global.Pool`). Les déclarations uniquement globales (`Standard.d.lua`, `Class.d.lua`, `LuaSF.d.lua`) et le stub `Scripts/stub/Source/Configs/EventChangePayload.d.lua` du modèle Tour magique, qui n’existe que comme déclaration, utilisent un `---@meta` nu. Les déclarations appartenant à Source omettent `---@meta`. Le serveur de langage lit les déclarations directement dans l’espace de travail, sans `require` au runtime.

EmmyLua utilise `Scripts/stub` comme racine des déclarations et comme bibliothèque. Le modèle Vide utilise les entrées `workspace.moduleMap` ci-dessous pour les modules dont les déclarations figurent dans le code source. Tour magique y ajoute `Source.Configs.Leaderboard`, `Source.Configs.Tutorial`, `Source.Configs.GameplayConstants` et `Source.Configs.RegionDict`, et Tir en barrage y ajoute `Source.Configs.Leaderboard` et `Source.Configs.Stages`. Les autres modules publics sont résolus via leurs stubs correspondants.

```json
"moduleMap": [
    {
        "pattern": "^Scripts[.](Common[.].*)$",
        "replace": "$1"
    },
    {
        "pattern": "^Scripts[.]Enums[.](.*)$",
        "replace": "Enums.$1"
    },
    {
        "pattern": "^Scripts[.](Global[.]WorldMapConstants|Global[.]Data[.]LoadSpecs|Source[.]Configs[.](BlueprintTypes|HotKey|MapConstants))$",
        "replace": "$1"
    }
]
```

Voir [Modèles de projet](<../Premiers pas/Modèles de projet.md>) pour savoir quelles déclarations sont livrées avec les modèles et les paquets de jeu.

Les modèles Standalone et C++ Source incluent la configuration de lancement VS Code pour Windows `Ludork: EmmyLua Attach (Windows)`, qui attache le débogueur `emmylua_attach` de `tangzx.emmylua` à un `Main.exe` en cours d’exécution (Windows uniquement). Les modèles C++ Source incluent aussi des configurations natives de lancement et d’attachement `cppvsdbg` et `lldb`.
