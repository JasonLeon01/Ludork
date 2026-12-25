# Engine : Événements et racine du module

Cette page documente les opérations asynchrones (`AsyncOperation`), la messagerie par publication/abonnement (`EventBus`), les fonctions d’interrogation et les constantes à la racine du module `Engine`, les constantes de fichiers de ressources, le débogage en direct de l’éditeur, les vues web natives, les entrées/sorties de données typées/JSON/LDC, les écritures de sauvegarde asynchrones (`SaveWriteRequest`), les lectures de sauvegarde asynchrones (`SaveReadRequest`) et les aperçus de sauvegarde asynchrones (`SavePreviewReader`). Les tables de méthodes d’instance omettent le receveur implicite `self`, exposé comme première broche de cible Blueprint ; les constructeurs, les méthodes statiques et les fonctions de niveau module n’ont pas de receveur.

## AsyncOperation

`Engine.AsyncOperation` représente un travail asynchrone partagé entre Lua et Blueprint. Les appelants Lua attendent avec `asyncio.await(operation)` dans une tâche coopérative, tandis que les nœuds latents Blueprint reprennent l’exécution via leurs étapes déclarées.

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `new` | `poll?: function(operation: Engine.AsyncOperation)` | `Engine.AsyncOperation` | Statique. Crée une opération en attente. Le callback facultatif `poll(operation)` s’exécute une fois par mise à jour logique jusqu’à l’achèvement ou l’annulation. |
| `emit` | `value: any` | — | Publie une étape Blueprint intermédiaire sans mettre fin à l’attente côté Lua. |
| `complete` | `result?: any` | — | Termine l’opération avec un résultat conservé, également utilisé comme valeur de la dernière étape Blueprint (`nil`, `false` et `0` sont des résultats valides). |
| `cancel` | — | — | Annule l’opération et ses exécutions en attente. Les opérations terminées ou annulées restent inchangées. |
| `getStatus` | — | `string` | Renvoie les constantes en lecture seule `AsyncOperation.PENDING` (`"pending"`), `COMPLETED` (`"completed"`) ou `CANCELLED` (`"cancelled"`). |
| `getResult` | — | `any` | Lit le résultat terminé ; les opérations en attente ou annulées lèvent une erreur. |

Sémantique d’exécution et de nettoyage :

- Plusieurs appelants en attente peuvent partager une même opération sans consommer les étapes des autres. Une opération terminée peut être attendue à plusieurs reprises ; les nouveaux appelants Blueprint ne reçoivent que son résultat final.
- Les callbacks `poll` s’exécutent sur le thread logique, ne doivent pas céder la main et propagent leurs erreurs à l’hôte. Le runtime retient une opération dotée d’un callback `poll` jusqu’à son achèvement ou son annulation ; lorsque vous en créez une sans callback `poll`, conservez une référence dans la minuterie, le gestionnaire d’événement ou tout autre code chargé de la terminer.
- Le propriétaire de l’opération gère le nettoyage des ressources ; l’annulation seule n’annule pas les effets de bord métier. Voir [Utilisation et annulation des tâches Lua](<../../../../Premiers pas/Ludork Lua avancé.md#tâches-coopératives-et-lots-de-fichiers>) et [Annulation côté Blueprint](<../../../Scripts Blueprint/Flux d’exécution, événements et variables.md#annulation-de-lexécution-latente>).

## EventBus

Fournit une distribution d’événements ordonnée par priorité, immédiate (`publish`) ou en file d’attente (`post` / `flush`), pour les callbacks Lua et les événements Blueprint.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `subscribe` | `event: string`, `handler: function`, `priority: int = 0` | `int` | — |
| `once` | `event: string`, `handler: function`, `priority: int = 0` | `int` | — |
| `subscribeObjectHandler` | `event: string`, `object: any`, `handler: function`, `priority: int = 0` | `int` | — |
| `subscribeBlueprintEvent` | `event: string`, `object: any`, `eventName: string`, `priority: int = 0` | `int` | — |
| `onceBlueprintEvent` | `event: string`, `object: any`, `eventName: string`, `priority: int = 0` | `int` | — |
| `unsubscribe` | `token: int` | `bool` | — |
| `unsubscribeEvent` | `event: string` | `bool` | — |
| `unsubscribeObjectHandler` | `event: string`, `object: any` | `bool` | — |
| `clear` | `event: string = nil` | — | — |
| `publish` | `event: string`, `payload: any = nil` | — | — |
| `post` | `event: string`, `payload: any = nil` | — | — |
| `flush` | `limit: int = nil` | `int` | — |

## Engine

Constantes et fonctions d’interrogation du runtime exposées directement à la racine du module, via `require("Engine")`.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `ZeroVector2f` | `sf.Vector2f` | — | — |
| `ZeroVector2i` | `sf.Vector2i` | — | — |
| `ZeroVector2u` | `sf.Vector2u` | — | — |
| `ZeroVector3f` | `sf.Vector3f` | — | — |
| `ZeroVector3i` | `sf.Vector3i` | — | — |
| `ZeroVector3u` | `sf.Vector3u` | — | — |
| `Direction` | table d’énumération | — | `DOWN = 0`, `LEFT = 1`, `RIGHT = 2`, `UP = 3`. |
| `FocusDirection` | `any` | — | — |
| `DefaultFontSize` | `int` | — | — |

### Fonctions et événements

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `GetCellSize` | — | `int` | Pure. |
| `GetGameSize` | — | `sf.Vector2u` | Pure. |
| `GetScale` | — | `float` | Pure. |
| `IsGameRunning` | — | `bool` | Pure. |
| `OpenWebView` | `url: string` | `accepted: bool` | Exécution ordinaire ; renvoie lorsque la requête est acceptée. |
| `C_CompressAnimation` | `frameCount: int`, `frameStep: float`, `frameRate: int`, `timeLines: Engine.AnimationTimeline[]`, `assets: string[]`, `imageFormat: string` | `duration: float`, `frames: string[]`, `sounds: Engine.AnimationSoundEntry[]` | Chaque chaîne contient les octets d’une image au format `imageFormat`. Pour le format PNG, elle commence par la signature PNG. |

Sémantique des constantes et des requêtes du runtime :

- **Requêtes en lecture seule :** `Engine.GetCellSize()` renvoie la taille de cellule fixée à la compilation C++ (actuellement `32`, sans setter au runtime), `GetGameSize()` renvoie une valeur détachée de la taille logique, `GetScale()` renvoie l’échelle de rendu effective et `IsGameRunning()` lit l’état du cycle de vie. Modifiez l’état du runtime via `GlobalCore.Display` et `GlobalCore.System.exit()`.
- **Directions :** `Engine.Direction` et `require("Enums.Engine.Direction")` exposent des valeurs d’énumération natives identiques : `DOWN = 0`, `LEFT = 1`, `RIGHT = 2`, `UP = 3`. Utilisez les membres nommés pour l’orientation des acteurs et `Engine.OppositeDirection(direction)` pour obtenir la direction opposée.
- **Limites d’échelle :** `Engine.DisplayScaleLimits` expose des constantes numériques en lecture seule : `MINIMUM_RENDER_SCALE` (`0.01`) est la borne inférieure de l’échelle de rendu effective, et `MINIMUM_INVERTIBLE_SCALE` (`0.000001`) protège contre la division par une échelle d’affichage proche de zéro.

## ResourceFileConstants

`Engine.ResourceFileConstants` expose des propriétés de chaîne statiques en lecture seule, partagées entre les chargeurs de ressources natifs, Lua et les outils d’empaquetage. La classe utilise `metadata = false` et n’ajoute aucun nœud Blueprint.

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `LUA_SOURCE_EXTENSION` | `string` | `".lua"` | Statique, en lecture seule. |
| `LUA_COMPILED_EXTENSION` | `string` | `".luac"` | Statique, en lecture seule. |
| `DATA_EXTENSION` | `string` | `".json"` | Statique, en lecture seule. |
| `ENCRYPTED_DATA_EXTENSION` | `string` | `".ldc"` | Statique, en lecture seule. |
| `ANIMATION_CACHE_SUFFIX` | `string` | `".anim.json"` | Statique, en lecture seule. |
| `ENCRYPTED_ANIMATION_CACHE_SUFFIX` | `string` | `".anim.ldc"` | Statique, en lecture seule. |

## EditorLiveDebug

`Engine.EditorLiveDebug` est un service intégré de pont avec l’éditeur (`metadata = false`, Lua uniquement, aucun nœud Blueprint).

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `install` | `handler: function` | — | Statique. Lua uniquement (`metadata = false`). Installe ou remplace le gestionnaire de requêtes de la VM actuelle. |
| `uninstall` | — | — | Statique. Lua uniquement (`metadata = false`). Libère le gestionnaire ; peut être appelée plusieurs fois sans danger. |

Le gestionnaire reçoit une table de requête et doit renvoyer exactement une table sérialisable en JSON. Un gestionnaire absent, des erreurs Lua, un nombre de valeurs renvoyées invalide ou des échecs d’encodage produisent `success = false` avec une chaîne `error`. L’enregistrement appartient à la VM Lua et est libéré à l’arrêt ; l’installation ne fait rien sans pont avec l’éditeur.

> **Remarque :** le module Game par défaut possède l’enregistrement du gestionnaire du Débogage en direct ; les scripts du projet ne doivent pas le remplacer pendant le jeu normal. Voir [Débogage en direct](<../../../../Guide de l’éditeur/Exécution, débogage et empaquetage.md#débogage-en-direct>) pour les commandes de l’éditeur.

## Pages web natives

`Engine.OpenWebView(url)` ouvre une page HTTP ou HTTPS au-dessus du jeu, dans une couche native séparée. Sa valeur de retour indique si la requête a été acceptée, et non si le chargement réseau a réussi ; une URL invalide ou un hôte indisponible renvoie `false`. Le nœud Blueprint utilise des broches d’exécution ordinaires et n’attend pas la fermeture de la page.

- **Présentation et commandes :** la superposition fournit un bouton de fermeture, un état de chargement/erreur et la page interactive (JavaScript, liens, défilement et saisie de texte). Les liens vers une nouvelle fenêtre et les appels répétés naviguent dans la même couche. Les téléchargements, les permissions supplémentaires de l’appareil et un pont JavaScript-vers-jeu ne sont pas exposés. Le remplacement de la fenêtre et l’arrêt de l’application ferment la couche. Pour la suppression des entrées, voir [Capture des entrées WebView](<Entrées et services.md#capture-des-entrées-par-la-webview>).
- **Implémentations par plateforme :** macOS et iOS utilisent WKWebView, Android utilise le WebView du système, HarmonyOS utilise ArkWeb et Windows utilise le runtime Evergreen WebView2 installé (un lien d’installation s’affiche s’il est absent ; le jeu ne l’installe pas et n’embarque aucun moteur de navigateur).

Sous macOS, certains sites identifient le navigateur grâce à la chaîne `User-Agent`. Si la chaîne par défaut de WKWebView ne contient ni `Version/` ni `Safari/`, Ludork ajoute ces deux identifiants en utilisant respectivement la version de Safari installée sur le Mac et la version de compatibilité de WebKit. Si l’une des deux versions est indisponible, WKWebView conserve sa chaîne par défaut.

## Valeurs de données typées

- `resolveTypedDataValue(value, type, environment?, declaringModule?, evaluateAnyExpressions?)` restaure et valide les valeurs stockées selon le schéma de [Schéma des métadonnées et décorateurs](<../../../Scripts Blueprint/Schéma des métadonnées et décorateurs.md>), y compris les étiquettes de branche Union. `evaluateAnyExpressions` vaut `true` par défaut ; passer `false` conserve les chaînes `any` imbriquées comme littéraux.
- `resolveRuntimeTypedValue(value, type, declaringModule?)` valide une valeur runtime existante et la renvoie sans évaluer les chaînes ni reconstruire les objets natifs.
- `setRuntimeTypedAttribute(owner, name, value)` valide et affecte un attribut à l’aide des métadonnées du propriétaire. Un `nil` explicite remplace les valeurs par défaut héritées sur les champs de script ordinaires.

## Données JSON

Les API JSON opèrent strictement sur le chemin exact, dans les `Data` détachées ou empaquetées, et ne sélectionnent ni ne décodent jamais une alternative LDC :

- `Engine.getJSONData(path)` analyse du JSON ; `Engine.getJSONText(path)` lit le fichier comme texte ; `Engine.jsonExists(path)` ne vérifie que ce chemin exact. `Engine.writeJSON(path, value)` écrit toujours du texte JSON, quelle que soit l’extension.
- **Frontière d’écriture des données pures :** `Engine.writeJSON(filePath, value)` accepte les marqueurs de tableau JSON enregistrés (y compris les tableaux vides issus de `toTable()` des conteneurs Standard) et `cjson.null`. Les objets natifs, les fonctions, les cycles et les métatables non reconnues sont rejetés ; convertissez explicitement les conteneurs Standard avant l’écriture.
- **Représentation à la lecture en Lua :** les tableaux incluent un entier `n` non négatif qui enregistre leur longueur logique ; les emplacements null des tableaux sont des clés absentes, tandis que les champs null des objets conservent `cjson.null`. Les validateurs de tableaux doivent tenir compte de `n`, et les consommateurs doivent vérifier les éléments requis plutôt que de traiter `n` comme un élément.

## Fichiers de données

Utilisez ces fonctions pour les ressources du jeu et les sauvegardes :

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `Engine.loadData` | `path: string` | `any` | Lit du JSON ou du LDC binaire. Préfère le chemin exact ; seul un chemin `.json` manquant se rabat sur le `.ldc` correspondant. Les chemins `.ldc` explicites ne se rabattent jamais sur le JSON. |
| `Engine.saveData` | `path: string`, `value: any` | — | S’exécute sur la file ordonnée du service de sauvegarde, après les écritures et lectures de sauvegarde antérieures, en écrivant de façon synchrone du JSON vers `.json` ou du LDC binaire vers `.ldc` et en invalidant tout aperçu en cache pour `path`. Rejette les autres extensions et ne renomme jamais le chemin fourni. |
| `Engine.dataExists` | `path: string` | `bool` | Vérifie l’existence avec la même résolution de chemin que `loadData`. |
| `Engine.decodeData` | `bytes: string` | `any` | Décode les octets complets d’un fichier JSON ou LDC (y compris le contenu brut des lots de fichiers). Un en-tête `LDDC` sélectionne exclusivement le LDC ; un LDC invalide ne se rabat jamais sur le JSON. |

Ces API partagent la frontière d’écriture des données pures de JSON et la représentation Lua des tableaux et des null. Le LDC se décode directement en `RuntimeData`, puis en valeurs Lua, sans texte JSON intermédiaire. Sa charge utile est compressée et obfusquée ; voir [Données binaires LDC](<../../../../Développement C++ natif/Compilation et organisation des modules.md#données-binaires-ldc>) pour l’encodage et les limites. Les anciens fichiers LDC contenant du JSON compressé ne sont pas pris en charge et doivent être régénérés à partir des données sources.

## SaveWriteRequest

`Engine.SaveWriteRequest` fournit l’encodage des sauvegardes en arrière-plan et le remplacement atomique des fichiers de sauvegarde `.json` et `.ldc` (en créant les répertoires parents manquants et en compressant le LDC binaire au niveau zlib 3). Cette API est réservée à Lua (`metadata = false`) et ne crée aucun nœud Blueprint.

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `begin` | `path: string`, `data: table`, `image: sf.Image = nil` | `Engine.SaveWriteRequest` | Statique. Lua uniquement. Prend un instantané de la table objet racine (une racine non objet lève immédiatement une erreur) et de la `sf.Image` facultative. Le worker encode `image` en PNG dans le champ de tableau d’octets `screenshot`, ou supprime tout champ `screenshot` existant lorsque `image` est omise. |
| `beginAuto` | `prefix: string`, `extension: string`, `count: int`, `data: table`, `image: sf.Image = nil` | `Engine.SaveWriteRequest` | Statique. Lua uniquement. Exige un `count` positif et une table objet racine, en prenant le même instantané de données que `begin`. Le worker choisit le premier emplacement libre (ou le plus ancien lorsque tout est plein ; à date de modification égale, l’emplacement le plus bas est choisi) et valide `prefix .. slot .. extension` en une seule opération en file d’attente. |
| `getSlot` | — | `int` | Lua uniquement. Renvoie l’emplacement sélectionné par une écriture automatique réussie, indexé à partir de 1, ou `0` pour un chemin explicite. Lève une erreur tant que l’opération est en attente ou après une écriture échouée. |
| `write` | `path: string`, `data: any` | — | Statique. Lua uniquement. Soumet une valeur de sauvegarde complète en préservant tout champ `screenshot` existant et attend la validation, en propageant toute erreur. |
| `getStatus` | — | `string` | Lua uniquement. Renvoie `"pending"`, `"ready"` ou `"failed"` sans attendre. |
| `getResult` | — | — | Lua uniquement. Confirme l’achèvement sans attendre ; lève une erreur tant que l’opération est en attente ou relance l’échec de l’écriture. |
| `wait` | — | — | Lua uniquement. Attend la fin de l’écriture et relance tout échec. |
| `getScreenshot` | — | `int[] \| nil` | Lua uniquement. Attend l’achèvement (en propageant tout échec) et renvoie le tableau d’octets PNG encodé, ou `nil` si aucune image n’a été fournie. |

Les écritures partagent le worker ordonné du service de sauvegarde natif avec `SaveReadRequest` et `Engine.saveData` (tandis que `SavePreviewReader` s’exécute sur un worker d’aperçu séparé, afin que des aperçus lents ne bloquent pas les validations ultérieures) : chaque écriture produit un fichier temporaire à côté de sa destination et remplace atomiquement la cible à l’achèvement, en préservant le fichier précédent en cas d’échec et en invalidant automatiquement l’aperçu en cache du chemin. Les extensions non prises en charge font échouer l’écriture plutôt que de renommer le chemin. Les écritures acceptées sont validées dans l’ordre de soumission, se poursuivent jusqu’à leur achèvement même après la libération du handle de la requête et se terminent avant que l’arrêt du moteur ne rejoigne le worker ; sur WebGL, une écriture ne réussit qu’après la synchronisation IndexedDB (en restaurant le fichier précédent du navigateur ou en supprimant un nouveau fichier en cas d’échec). Le Gameplay par défaut choisit les chemins et les formats via ses [API d’emplacements](<../../../Gameplay par défaut/Données d’exécution, configuration et sauvegardes.md#format-de-sauvegarde-chiffrement-et-contrat-dui>).

## SaveReadRequest

`Engine.SaveReadRequest` fournit la lecture en arrière-plan et la conversion incrémentale en tables Lua pour les chemins de sauvegarde `.json` et `.ldc` exacts, ordonnées après les écritures précédemment soumises sur le worker ordonné du service de sauvegarde. Tous les appels doivent s’exécuter sur le thread de jeu. Cette API est réservée à Lua (`metadata = false`) et ne crée aucun nœud Blueprint.

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `begin` | `path: string` | `Engine.SaveReadRequest` | Statique. Lua uniquement. Met en file d’attente une lecture complète du chemin JSON ou LDC exact ; une racine non objet fait échouer la lecture. |
| `poll` | — | `bool` | Lua uniquement. À appeler une fois par tick de jeu ; fait avancer la conversion incrémentale en valeurs Lua et renvoie `true` une fois le résultat ou l’erreur prêt. |
| `getResult` | — | `table \| nil` | Lua uniquement. Renvoie la table de sauvegarde décodée, `nil` pour un fichier absent, ou lève une erreur tant que l’opération est en attente ou en cas d’échec de lecture. |
| `wait` | — | `table \| nil` | Lua uniquement. Attend de façon synchrone la fin de la lecture et de la conversion, et renvoie le même résultat que `getResult`. |

## SavePreviewReader

`Engine.SavePreviewReader` fournit l’analyse asynchrone des emplacements de sauvegarde et le décodage des miniatures. Tous les appels publics et la scrutation doivent s’exécuter sur le thread de jeu. Cette API est réservée à Lua et ne crée aucun nœud Blueprint.

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `new` | — | `Engine.SavePreviewReader` | Statique. Lua uniquement. Crée un lecteur d’aperçus de sauvegarde asynchrone. |
| `requestScan` | `paths: string[]` | — | Lua uniquement. Analyse jusqu’à 10 000 chemins en arrière-plan ; remplace toute analyse antérieure. |
| `requestScan` | `prefix: string`, `extension: string`, `count: int` | — | Lua uniquement. Analyse les chemins numérotés (`prefix .. slot .. extension`) de `1` à `count` sur le worker ; remplace toute analyse antérieure. À date de modification égale, l’emplacement le plus bas est choisi. |
| `waitScan` | — | — | Lua uniquement. Attend la fin de l’analyse en cours et publie ses résultats pour les getters. |
| `getNextSlot` | — | `int` | Lua uniquement. Renvoie le premier emplacement libre, indexé à partir de 1, ou le plus ancien lorsque tous les emplacements sont pleins (à égalité, l’emplacement le plus bas est choisi). |
| `pollScan` | — | `bool` | Lua uniquement. Renvoie `true` une seule fois par résultat d’analyse terminé. |
| `getLatestSlot` | — | `int` | Lua uniquement. Renvoie l’emplacement le plus récent de l’analyse terminée, indexé à partir de 1, ou `0` en son absence. |
| `getScanError` | — | `string` | Lua uniquement. Renvoie la chaîne d’erreur de l’analyse, ou `""` en cas de succès. |
| `requestPreview` | `path: string`, `width: int`, `height: int` | — | Lua uniquement. Demande les métadonnées et une miniature native (chaque dimension dans `1–1024`), en lisant le fichier JSON ou LDC existant exact ; remplace tout aperçu antérieur. |
| `pollPreview` | — | `bool` | Lua uniquement. Renvoie `true` une seule fois par résultat d’aperçu terminé. |
| `getState` | — | `string` | Lua uniquement. Renvoie une constante `Engine.SavePreviewState`. Une sauvegarde prête sans capture d’écran n’a pas d’image. |
| `getModificationTime` | — | `int` | Lua uniquement. Renvoie l’horodatage Unix de modification publié. |
| `getImage` | — | `sf.Image \| nil` | Lua uniquement. Renvoie l’image miniature décodée ou `nil`. Ne créez les textures que sur le thread de jeu. |
| `getError` | — | `string` | Lua uniquement. Renvoie le texte d’erreur d’aperçu publié. |
| `cancelPreview` | — | — | Lua uniquement. Invalide l’aperçu en attente sans attendre le worker. |
| `cancel` | — | — | Lua uniquement. Invalide à la fois l’analyse et l’aperçu sans attendre le worker. |
| `invalidate` | `path: string` | — | Statique. Lua uniquement. Invalide l’aperçu en cache d’un fichier de sauvegarde immédiatement après une écriture réussie (automatique pour `SaveWriteRequest` et `Engine.saveData`). |

`Engine.SavePreviewState` expose des chaînes d’état en lecture seule : `IDLE = "idle"`, `LOADING = "loading"`, `EMPTY = "empty"`, `READY = "ready"` et `FAILED = "failed"`.

Les analyses et les aperçus attendent les opérations de sauvegarde ordonnées antérieures, puis s’exécutent sur un worker d’aperçu dédié, afin que des aperçus lents ne bloquent pas les sauvegardes ou les lectures complètes ultérieures. Le service natif met en cache jusqu’à huit miniatures, indexées par chemin, date de modification, taille et dimensions demandées. Annulez les lecteurs à la fermeture de leur propriétaire (la destruction annule automatiquement) ; l’arrêt du moteur jette les lectures d’aperçu en file d’attente et rejoint les workers de sauvegarde avant de libérer les magasins de ressources.