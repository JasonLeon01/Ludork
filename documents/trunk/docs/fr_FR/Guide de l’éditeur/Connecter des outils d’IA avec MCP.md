# Connecter des outils d’IA avec MCP

Le protocole MCP (Model Context Protocol) permet à un client d’IA d’appeler l’éditeur Ludork installé sur votre ordinateur. Chaque connexion locale utilise l’entrée et la sortie standard (`stdio`) et cible un seul projet. Si le projet est déjà ouvert, le client accède à la même copie de travail, y compris aux modifications non enregistrées.

## Connecter un projet

Dans **Nouveau projet**, cochez **Installer le guide de développement avec l’IA et la configuration MCP**. Cette option, désactivée par défaut, est disponible pour les deux types de projet. Elle ajoute les consignes `AGENTS.md`, un lien symbolique `CLAUDE.md` vers ce fichier, des exemples de requêtes dans `AgentPrompts/` et une configuration en lecture seule pour Codex et Claude Code. Si le volume ou le compte empêche la création du lien, Ludork conserve le projet et affiche la commande pour créer le lien ultérieurement.

Pour un projet existant, ajoutez l’entrée correspondante à la configuration du client en conservant les autres serveurs. Adaptez les deux chemins absolus. Sous macOS, utilisez l’exécutable du paquet de l’application. Sous Windows, utilisez `Ludork.exe` à la racine du dossier d’installation. Git ignore les deux fichiers de configuration générés, car ils contiennent des chemins locaux. Après un déplacement du projet ou de l’éditeur, actualisez ces chemins et reconnectez le client.

**Codex** utilise `.codex/config.toml`.

```toml
[mcp_servers.ludork]
command = "/Applications/Ludork.app/Contents/MacOS/Ludork"
args = ["--mcp", "--project", "/Users/me/Games/Tower/Main.proj"]
```

**Claude Code** utilise `.mcp.json`.

```json
{
  "mcpServers": {
    "ludork": {
      "type": "stdio",
      "command": "C:/Tools/Ludork/Ludork.exe",
      "args": ["--mcp", "--project", "C:/Games/Tower/Main.proj"]
    }
  }
}
```

Après avoir autorisé le serveur local dans votre client, essayez la requête « Lis l’interface Title de ce projet et dresse la liste de ses contrôles sans rien modifier. » L’appel `ludork_capabilities` indique la version, les permissions, les catégories de ressources et les outils sans ouvrir de fenêtre. Le premier appel concernant le projet lance l’éditeur de bureau ou s’y connecte et ouvre `Main.proj` si nécessaire. Vérifiez le projet avec `ludork_project_status`.

## Choisir les permissions

Par défaut, le client peut examiner le projet, valider les données, rechercher du code et de la documentation, consulter les journaux récents et examiner les valeurs des Blueprints en pause. Réservez cet accès aux clients de confiance. Pour autoriser d’autres opérations, ajoutez les arguments à la fin de `args`, par exemple `"--allow", "edit,run"`, puis reconnectez le client.

| Option | Effet |
|---|---|
| `--allow edit` | Modifier les ressources, utiliser l’historique, gérer les fichiers et enregistrer toutes les modifications du projet. |
| `--allow run` | Compiler, exporter, empaqueter pour WebGL, exporter des projets Xcode, lancer ou arrêter le jeu, suivre ses performances et piloter le débogueur de Blueprints. Ces opérations peuvent exécuter du code du projet et des hooks d’extensions. |
| `--allow edit,delete` | Permettre aussi de prévisualiser et de confirmer des suppressions de fichiers. `delete` exige `edit`. |
| `--import-root <répertoire-absolu>` | Avec `edit`, autoriser l’importation de médias depuis ce dossier. Répétez l’option pour chaque dossier source. |
| `--allow-plugin <id>` | Autoriser les outils inscrits par une extension. Répétez l’option pour chaque ID exact du manifeste. Chaque outil exige aussi les permissions correspondant à son action. |

Si un projet C++ Source doit générer des fichiers à l’ouverture, la préparation automatique exige `run`. En cas d’erreur `preparation_required`, ouvrez le projet dans Ludork pour terminer la préparation ou reconnectez le client avec cette permission. Confirmez les changements de compilateur dans l’éditeur.

Les outils des extensions sont désactivés par défaut. Par exemple, ajoutez `"--allow-plugin", "Example.UiTools"` à `args` et reconnectez-vous pour autoriser les outils en lecture seule de cette extension. Ajouter `"--allow", "edit"` active aussi bien ses outils d’édition que ceux des autres extensions autorisées et de l’éditeur. Les extensions s’exécutent avec les privilèges de l’éditeur. N’autorisez que des extensions de confiance.

Avant le premier appel concernant le projet, `tools/list` affiche uniquement les outils intégrés. Une fois la connexion établie par `ludork_project_status`, Ludork ajoute les outils autorisés des extensions globales et de celles du projet actif déjà chargées. Il avertit le client si la liste change. Si le client conserve l’ancienne liste, consultez de nouveau `ludork_capabilities` sur la même connexion. Comparez `allowedPlugins` (ID autorisés) avec `tools` (noms et permissions des outils disponibles), puis demandez au client d’actualiser `tools/list`. Après un redémarrage de l’éditeur, reconnectez-vous au projet. Voir [Inscrire des outils MCP](<../Développement et installation d’extensions/Référence des inscriptions et des hooks.md#outils-mcp>).

## Vérifier et enregistrer les modifications

Pour connaître les champs modifiables, appelez `ludork_resource_schema` avec, par exemple, `{"section":"Particles"}`. Le résultat contient les types des champs, les contraintes et un exemple. Indiquez la `key` d’une ressource existante pour affiner la réponse. En son absence, `Configs` et `TextConfigs` regroupent les champs par configuration ou par type dans `variants`. Vous pouvez omettre cette consultation si vous connaissez les champs. Vérifiez les valeurs proposées avec `ludork_resource_validate`.

Pour les listes de ressources, de médias et de contrôles UI, `offset` commence à 0 et `limit` vaut 50 par défaut (maximum 200). Recherchez avec `query` puis lisez le fichier source par `path` ou le document par `key` à partir de `startLine` (première ligne 1). La recherche dans les sources ignore les fichiers de plus de 1 Mio, le répertoire du serveur et les produits de compilation.

1. Repérez une entrée avec `ludork_resource_list`. Pour `Data/UI/Title.json`, transmettez `{"section":"UI","key":"Title"}` à `ludork_resource_read`. Consultez les contrôles disponibles avec `ludork_ui_controls`, les déclarations avec `ludork_api_search` et les exemples locaux avec `ludork_source_search`. `ludork_docs_search` interroge le manuel en ligne correspondant à la version et à la langue de l’éditeur.
2. Vérifiez les champs proposés avec `ludork_resource_validate`. Indiquez la dernière `revision` du projet pour chaque modification, y compris les opérations sur les fichiers. Transmettez `changes` à `ludork_resource_edit`. Les champs omis gardent leur valeur. Fournissez les tableaux et sous-arbres de remplacement en entier. Utilisez `ludork_resource_create` pour créer une ressource ou `ludork_resource_batch` pour appliquer ensemble plusieurs modifications ordonnées.

   Pour les [données des composants d’acteur](<../Scripts Lua et Blueprint/Scripts Blueprint/Schéma des métadonnées et décorateurs.md#composants-nommés-des-acteurs>), appelez `ludork_resource_schema` avec `{"section":"Blueprints"}`. Consultez les types, les membres disponibles et les règles d’unicité. Indiquez la `key` du Blueprint pour voir les composants après héritage. Envoyez le tableau `components` complet pour ajouter ou modifier des entrées locales. Utilisez `componentOverrides` pour les membres hérités. Sur une carte, envoyez le dictionnaire complet des surcharges de membres sous `overrides.componentOverrides` avec `ludork_map_actors`. Un membre marqué `blueprintOnly: true` se configure dans le Blueprint et ne peut pas être surchargé sur la carte.

   Avec la permission `edit`, appelez `ludork_blueprint_component_rename` avec `key`, `name`, `newName` et la `revision` actuelle. Pour une suppression, transmettez `key`, `name` et `revision` à `ludork_blueprint_component_delete_preview`. Examinez les Blueprints enfants et les instances qui perdront leurs surcharges. Sur la même connexion, envoyez ces trois paramètres et la `confirmation` à usage unique à `ludork_blueprint_component_delete` dans les deux minutes. Si le projet change, demandez un nouvel aperçu. `ludork_resource_edit` et `ludork_resource_batch` doivent conserver le nom et le type de chaque composant existant. Remplacer le tableau ne permet ni de renommer, ni de supprimer un composant, ni de changer son type.

   Pour `Particles`, transmettez le tableau `tracks` complet (avec `distortion`, `curves.distortion`, `ribbon`, `curves.width` et `curves.progress` lorsqu’ils sont utilisés) ainsi que le tableau `soundTracks` complet lors de la modification d’événements sonores. Utilisez des noms de pistes uniques sur l’ensemble des deux tableaux et des chemins `/Game/Assets/` pour les images et l’audio ; voir [distorsion](<Particules communes.md#distorsion>), [rubans](<Particules communes.md#rubans-et-traînées>) et [pistes sonores](<Particules communes.md#pistes-sonores>).

   `ludork_resource_validate` et `ludork_resource_edit` vérifient [le chemin et l’extension d’image](<Particules communes.md#création-et-édition>) de chaque texture non vide (y compris `distortion.texture`), ainsi que la présence sur disque des textures ordinaires, des fichiers audio et des cartes de déplacement en mode `texture` actif. Ils valident aussi les références et types des courbes utilisées — `curve` pour les canaux scalaires et `vector4Curve` pour les dégradés — y compris `curves.distortion` dès qu’un objet `distortion` est présent, même désactivé. Les références non résolues dans un mode de couleur inactif ne bloquent pas la modification. Le fond d’aperçu, la comparaison de distorsion, les repères, les mouvements d’essai et la coupure du son restent des commandes locales exclues des modifications MCP.

   Modifiez les entrées de `GameVariables` une par une. Avec la permission `edit`, `ludork_variable_delete` retire une variable en mémoire. Pour les cartes, utilisez `ludork_map_layers`, `ludork_map_paint`, `ludork_map_actors` et `ludork_world_place`. Supprimer un calque supprime aussi ses tuiles et ses acteurs. Affectez les matériaux aux tuiles via `Tilesets` et `AutoTiles` ; modifiez les graphes dans `Materials` et lancez **Exporter** pour générer `compiledContent`.

   Pour les [sprites instanciés](<Composants d’acteur/InstancedSprite.md>), déclarez une entrée avec `"name":"Trees"` et `"type":"Engine.InstancedSpriteComponent"` dans `components`. Placez l’atlas, le matériau et les sprites dans le champ `attrs` de cette entrée. Pour vider la liste sur un acteur de carte, écrivez `"Trees":{"instances":[]}` dans `overrides.componentOverrides` en conservant les autres surcharges. Une liste de remplacement doit être complète. Une zone de 32 × 64 pixels à l’origine de l’atlas s’écrit `"textureRect":[[0,0,32,64]]`. Omettez les identifiants attribués à l’exécution. La validation vérifie les limites de l’atlas et les paramètres du matériau partagé. Recherchez `Engine.Actor.findComponentByName` et `Cast.Engine.InstancedSpriteComponent` avec `ludork_api_search`. Passez le nom du groupe à la fonction de recherche et vérifiez le résultat du nœud Cast avant de l’utiliser comme receveur.

   Avec la permission `edit`, `ludork_map_replace_region` remplace le terrain et les acteurs dans la copie de travail en une opération annulable. Indiquez `revision`, la clé de carte `key`, les calques visibles `terrainLayer` et `actorLayer` (éventuellement identiques), le `tileset` lié et la `region` avec son origine `x`, `y` à partir de zéro et ses dimensions `width`, `height`. Le tableau `tiles` couvre le rectangle ligne par ligne. Utilisez `-1` pour effacer une tuile. L’opération efface les AutoTiles du rectangle sur le calque de terrain et **supprime tous les acteurs et leurs surcharges dans ce rectangle sur le calque d’acteurs**. Chaque entrée de `placements` contient `blueprint` et les coordonnées absolues `x`, `y` sur la carte. Un tableau vide ne place aucun nouvel acteur.

   Le paramètre facultatif `baseRevision` permet de vérifier la révision de la carte utilisée pour l’aperçu. Avec `requireOpenGround: true`, les cellules effacées doivent être praticables et communiquer par leurs côtés communs, et les cellules peintes doivent bloquer le passage. En cas de réussite, l’outil renvoie `key`, `region` et le nombre d’acteurs `placed`. Vérifiez puis enregistrez les modifications séparément.
3. Un appel au projet renvoie `revision` et `data` en cas de succès, `error` et `message` en cas d’échec. Après un `revision_conflict` ou une interruption de la connexion, relisez l’état actuel avant de réessayer. Pour `ludork_history`, passez `undo` ou `redo` dans `action` avec les champs `section` et `key` de la liste des modifications. Les barrières de l’historique restent actives.
4. Exécutez `ludork_project_validate` puis vérifiez toute la liste renvoyée par `ludork_project_changes`. Transmettez sa révision à `ludork_project_save` sur la même connexion. L’[enregistrement global](<Page d’accueil, espace de travail et raccourcis.md#édition-et-enregistrement>) écrit **toutes les modifications en attente**, y compris celles d’autres personnes.

## Gérer les fichiers

Parcourez chaque dossier avec `ludork_asset_list`. Les outils de gestion de fichiers prennent un chemin relatif au projet avec son extension, par exemple `Assets/Icons/key.png`. Dans les données d’une ressource, la référence correspondante est `/Game/Assets/Icons/key.png`. Vérifiez les références avec `ludork_file_references` et recherchez les chemins écrits à la main dans le code.

Respectez l’orthographe et la casse exactes des chemins du projet. MCP refuse les liens, les traversées de répertoires ainsi que tout segment qui commence ou se termine par un point, comporte des espaces en début ou en fin, ou enfreint les [règles relatives aux noms réservés](<../Premiers pas/Modèles de projet.md#référence-des-modèles>).

- `ludork_file_import` prend un chemin absolu `source` autorisé et une destination libre `path` sous `Assets/`. L’importation, la copie de médias et la création d’un dossier par `ludork_file_create_directory` écrivent immédiatement sur le disque.
- `ludork_file_copy` et `ludork_file_move` prennent le chemin `path` d’un seul fichier et sa `destination` avec le nom de fichier. Pour `ludork_file_rename`, transmettez le nouveau nom dans `name`. Conservez l’extension. Les copies de ressources gérées, déplacements, renommages et mises à jour de références reconnues prennent effet sur disque à l’enregistrement.
- `ludork_file_delete_preview` vérifie les références actuelles et enregistrées. Vérifiez le chemin concerné et les modifications non enregistrées. Dans les deux minutes, appelez `ludork_file_delete` sur la même connexion avec les mêmes `path`, `revision` et le code à usage unique `confirmation`. **La suppression est immédiate et irréversible dans l’éditeur.** Le dernier fichier enregistré va à la corbeille. Les modifications non enregistrées sont perdues. Une ressource jamais enregistrée n’a aucune copie récupérable. Les [restrictions de l’explorateur de fichiers](<Page d’accueil, espace de travail et raccourcis.md#opérations-sur-les-fichiers-suppression-et-arbre-des-références>) restent applicables. Utilisez la liste des cartes pour supprimer des cartes et des mondes.

## Exécuter un projet

`ludork_project_start` utilise les données enregistrées. Résolvez `save_required` avant de lancer une tâche. Transmettez une seule `operation` à la fois dans l’[ordre de compilation](<Exécution, débogage et empaquetage.md#compiler-exporter-et-lancer>) — `construct` pour C++ Source si nécessaire, `export`, puis `play`. Une compilation ou une exportation obsolète empêche le lancement et renvoie `BuildRequired` ou `ExportRequired`.

Seule l’opération `play` accepte `liveDebug`. En mode **Fenêtre indépendante**, `{"operation":"play","liveDebug":true}` active le [débogage en direct](<Exécution, débogage et empaquetage.md#débogage-en-direct>) pour cette exécution. Passez `false` pour le désactiver cette fois-ci. Si vous omettez l’option, le réglage du projet s’applique. Ces choix temporaires ne modifient pas `Main.proj`. En mode intégré, `true` renvoie `unsupported`.

Sous Windows ou macOS, la permission `run` autorise aussi `ludork_project_start` à empaqueter un projet C++ Source. Par exemple, `{"operation":"ios-xcode","enableVirtualJoystick":true}` exporte un projet iOS avec le joystick virtuel activé. L’éditeur exécute l’exportation et les hooks avant empaquetage, puis écrit le résultat dans le dossier `dist` du projet selon la version de publication et le réglage de test interne (dev) enregistrés. Aucun identifiant ni chemin de sortie personnalisé n’est accepté.

Les opérations d’empaquetage suivantes acceptent toutes `compileLua`. Les options d’empaquetage sont des booléens qui valent `false` par défaut. Une option non prise en charge par l’opération renvoie `invalid_arguments`.

- [`web-pack`](<Exécution, débogage et empaquetage.md#webgl>) accepte aussi `enableVirtualJoystick` et `enableH5motaApi` pour [l’intégration h5mota](<Intégration de l’API h5mota.md>). Le serveur Ludork reste désactivé.
- [`macos-xcode` et `ios-xcode`](<Exécution, débogage et empaquetage.md#projets-xcode>) acceptent aussi `encryptShaders`, `encryptData`, `encryptSaves` et `useLdPak`. Parmi ces deux opérations, seule `ios-xcode` accepte `enableVirtualJoystick` et `enablePerformanceMonitor`. Configurez la signature et, si nécessaire, la connexion au serveur sur le Mac de compilation.

Transmettez le `taskId` obtenu à `ludork_task_status` et vérifiez `finished` et `success` pour suivre l’avancement. Pendant le jeu, `connected` indique que l’éditeur peut communiquer avec le jeu. Consultez `ludork_task_logs` en passant `nextCursor` comme prochain `cursor`. L’éditeur conserve la dernière tâche et jusqu’à 2 000 lignes récentes de 4 096 caractères chacune, en renvoyant par défaut 100 lignes par page (maximum 500) ; `truncated` vaut vrai lorsque des lignes plus anciennes ont quitté le tampon. Appelez `ludork_task_cancel` avec cet identifiant pour annuler la préparation ou l’empaquetage, ou pour arrêter le jeu.

### Suivre les performances d’un jeu en cours

Ces quatre outils exigent la permission `run` et partagent le [Moniteur de performances](<Page d’accueil, espace de travail et raccourcis.md#connecter-le-moniteur-à-un-jeu-mobile>) de l’éditeur. Le suivi sur appareil est indépendant d’une tâche **Lancer** locale.

Seuls les projets C++ Source prennent en charge le suivi sur appareil. Dans un projet Standalone, `ludork_performance_status` permet d’inspecter le jeu local, tandis que la recherche, la connexion et la déconnexion renvoient `unsupported` sans ouvrir le moniteur ni contacter les appareils.

1. `ludork_performance_scan` ouvre le moniteur et renvoie `status`, `diagnostics` et `targets` pour le projet actuel. Chaque cible fournit `targetId`, `platform`, `device`, `applicationId` et `version` ; utilisez `targetId` pour vous connecter dans les 60 secondes et avant toute nouvelle recherche.
2. Transmettez le `targetId` choisi à `ludork_performance_attach` pendant que le jeu est déjà lancé. L’outil renvoie l’état courant du moniteur, ou `stale_target` si la cible a expiré ou n’est plus disponible (relancez la recherche).
3. `ludork_performance_status` indique `state` (`closed`, `local`, `pending`, `attached` ou `detached`). Tant que le moniteur est ouvert, il renvoie aussi `status`, `targetId`, `source`, `droppedBatches` et `summary`. Après déconnexion, `targetId` devient `null`, tandis que `source` identifie toujours l’appareil et la version du jeu affichés sur le graphique.
4. Transmettez le `targetId` actif issu de l’état à `ludork_performance_detach` avant de rechercher un autre jeu. La déconnexion renvoie l’état mis à jour, laisse le jeu tourner et conserve le graphique ; un identifiant inactif ou différent renvoie `stale_target`.

`summary` couvre les cinq dernières secondes de mesures même pendant la consultation de l’historique, et vaut `null` si cette fenêtre ne contient aucun intervalle valide. `frameCount` et `intervalCount` comptent respectivement les images et les intervalles valides, et `averageFps`, `minimumFps` et `maximumFps` sont calculés sur ces intervalles valides. Pour le dernier intervalle complet, `summary` fournit également `timeSeconds`, `fps`, `intervalMs`, `activeMs`, `memoryMiB` et `targetFps` (les deux derniers valent `null` lorsqu’ils sont indisponibles).

Une recherche ou une connexion renvoie `busy` si le moniteur est déjà connecté à un appareil ou traite une autre demande ; la connexion renvoie aussi `busy` si un autre moniteur s’est connecté au jeu après la recherche (attendez sa déconnexion puis relancez la recherche). Fermer le moniteur pendant une recherche, une connexion ou une déconnexion peut renvoyer `monitor_closed`.

### Déboguer des Blueprints

Ces outils partagent le [débogueur de Blueprints](<Exécution, débogage et empaquetage.md#débogueur-de-blueprints>) de l’éditeur. Les points d’arrêt, les règles de comptage et les espions sont conservés dans les [paramètres du débogueur](<Exécution, débogage et empaquetage.md#paramètres-du-débogueur>) du projet. Utilisez les clés `Blueprints/<key>`, `CommonFunctions/<key>` ou `General/<type>/<member>` sans préfixe `Data/` ni extension `.json`.

Dans `General/<type>/<member>`, conservez le chemin du type et échappez uniquement l’identifiant du membre. Remplacez `%`, `/` et `\` respectivement par `%25`, `%2F` et `%5C`. Si l’identifiant complet est `.` ou `..`, utilisez `%2E` ou `%2E%2E`. Par exemple, le membre `A/B` du type `Item` a pour clé `General/Item/A%2FB`.

Respectez le nom exact de l’événement. Les indices des nœuds et des broches du graphe actuel commencent à zéro. Dans le modèle Tour magique, par exemple, le nœud `IF` de l’événement `onUse` du graphe `General/Item/BreakWall` porte le numéro `#4` dans le débogueur. Passez `3` pour `node`.

| Outil | Permission | Paramètres obligatoires pour chaque appel |
|---|---|---|
| `ludork_blueprint_debug_status` | `read` | Aucun |
| `ludork_blueprint_breakpoint` | `run` | `sessionId`, `runId`, `action` |
| `ludork_blueprint_debug_control` | `run` | `runId`, `action` |
| `ludork_blueprint_debug_values` | `read` | `runId`, `pauseId` |
| `ludork_blueprint_debug_watch` | `run` | `sessionId`, `runId` |
| `ludork_live_component_read` | `read` | `runId`, `mapContext`, `instanceId` |
| `ludork_live_component_edit` | `run` | `runId`, `mapContext`, `instanceId`, `component`, `member`, `operation` |

Consultez d’abord l’état du débogueur. Il indique la session du projet `sessionId`, la connexion `runId` (chaîne vide avant le lancement), le filtre et les instances disponibles, les points d’arrêt avec `hitMode`, `hitEvery` et `hitCount`, les espions, l’état de pause, la pile et jusqu’à 100 connexions d’exécution récemment parcourues.

Les indicateurs `muted`, `breakOnError` et `canPause` précisent si les points d’arrêt sont ignorés, si l’arrêt sur erreur est activé et si une pause est possible. Attendez que `connected` et `synchronized` soient vrais avant de déclencher un point d’arrêt. La reconnexion change `runId`. Si le projet se ferme pendant une demande de pause, de reprise ou de pas à pas, l’outil renvoie `project_closed`. Un `runId` périmé donne `stale_session`. Après chaque étape ou en cas de `stale_session` ou de `stale_pause`, relisez l’état. Conservez les identifiants numériques, les références et les curseurs sous forme d’entiers sur 64 bits.

#### Consulter et modifier les composants en jeu

Attendez que `ludork_blueprint_debug_status` renvoie `liveEditable` à vrai. Relevez `runId` et `mapContext` ainsi que le champ `id` de l’acteur voulu dans `instances`. Utilisez cet identifiant comme `instanceId`. Transmettez ces trois paramètres à `ludork_live_component_read` pour obtenir les noms et types des composants, les valeurs prises en charge et un résumé des listes. Après un changement de carte, relisez le contexte.

Pour lire une page, indiquez aussi `component` et `member` (`instances` pour les sprites ou `items` pour l’affichage). La première entrée a pour `offset` la valeur 0. Le paramètre `limit` vaut 32 par défaut et accepte de 1 à 64. Chaque ligne contient `id` et `value`. Passez cet identifiant comme `rowId` pour retrouver la page de cette ligne.

`ludork_live_component_edit` agit sur le jeu en cours. Pour un émetteur, choisissez `resource` pour `member` et `set` pour `operation`. Envoyez `"changes":{"resource":"Smoke"}` ou indiquez `""` pour effacer la ressource. Dans une liste, `add` ajoute une ligne par défaut à la fin, sans identifiant de ligne. Les opérations `set`, `duplicate`, `up`, `down` et `remove` exigent `rowId`. Seule `set` exige `changes`, avec un seul champ, par exemple `{"visible":false}` ou `{"text":"Marché"}`.

Après une modification, utilisez la page renvoyée et `selectedId`. Supprimer la dernière ligne conserve le composant. La réponse contient `rows: []` et les champs `count`, `offset` et `selectedId` valent tous `0`.

Si la lecture renvoie `selectionLost` ou si la modification échoue avec `stale_item`, relisez la liste et choisissez un identifiant de ligne valide. En cas de `stale_session` ou `actor_missing`, consultez à nouveau `ludork_blueprint_debug_status` et vérifiez l’acteur visé.

L’erreur `live_read_failed` indique que les données actuelles n’ont pas pu être lues. Après `live_edit_failed`, une annulation, une expiration du délai ou une déconnexion, le jeu peut avoir déjà appliqué la modification reçue. Vérifiez le résultat avant de réessayer pour éviter un ajout en double.

#### Gérer les points d’arrêt

Au repos, l’éditeur applique les saisies en attente à la copie de travail avant de vérifier un nœud, sans enregistrer le projet. Pour `enable`, `disable` ou `remove`, fournissez soit `graph`, `event` et `node`, soit `breakpointId` avec la valeur actuelle de l’`id` de l’entrée. Utilisez cet identifiant pour les points non liés.

Pour définir une [règle de comptage](<Exécution, débogage et empaquetage.md#nombre-de-passages-et-actions-groupées>), utilisez `enable` ou `disable` en indiquant le nœud. Omettre `hitMode` conserve la règle en vigueur. Utilisez `always` sans `hitEvery`, ou `nth` ou `every` avec un entier `hitEvery` compris entre 1 et 2 147 483 647. Relisez le nouvel identifiant après un changement de règle.

Utilisez `mute`, `unmute`, `enableAll`, `disableAll` ou `clearAll` sans cible ni règle. `clearAll` supprime immédiatement tous les points d’arrêt du projet et conserve les espions.

#### Piloter l’exécution

| `action` | Paramètres supplémentaires et effet |
|---|---|
| `pause` | Aucun. Si `canPause` est vrai, demande un arrêt avant le prochain nœud d’exécution correspondant au filtre. Interrogez l’état jusqu’à ce que `paused` soit vrai. |
| `breakOnError` | Fournissez `sessionId` et le booléen `enabled`. Disponible aussi avant le lancement. |
| `observe` | Indiquez un graphe avec `graph`, ou une chaîne vide pour effacer le choix de suivi de MCP. |
| `instance` | Pendant l’exécution, donnez à `instanceId` la valeur du champ `id` de l’instance choisie dans `instances`, ou une chaîne vide pour toutes les instances. |
| `continue`, `into`, `over`, `out` | Fournissez le `pauseId` actuel. Seule l’action `continue` permet de reprendre après un arrêt sur erreur. |

En cas d’[arrêt sur erreur](<Exécution, débogage et empaquetage.md#arrêt-sur-erreur>), le filtre d’instance détermine où le débogueur s’arrête. L’état fournit `pauseError`, `errorStage` (`input`, `call` ou `execution`) et `errorPin` (indice à partir de zéro, ou `-1` si inconnu). La reprise propage l’erreur d’origine.

#### Lire et surveiller les valeurs

Avec `ludork_blueprint_debug_values`, omettez `frameId` pour examiner l’appel visible le plus interne. Les outils se limitent aux valeurs capturées et ne peuvent pas évaluer d’expressions Lua.

- **Valeurs de premier niveau :** utilisez `offset` (0 par défaut) et `limit` (100 par défaut, entre 1 et 200) pour consulter les lignes déjà chargées. La réponse précise leur nombre dans `total`. Une ligne marquée `unevaluated: true` n’a pas encore de valeur calculée.
- **Développer une valeur :** fournissez une `reference` positive obtenue pour cet appel, sans `offset` ni `limit`. Une ligne avec `scope: "more"` donne accès aux valeurs de premier niveau suivantes. Si `next` est positif, passez-le comme `cursor` avec la même référence pour obtenir la page suivante ; la valeur 0 marque la fin. Les références et les curseurs ne sont valables que pour la pause en cours, et la fin de la pause ou la déconnexion annule les demandes de pages en attente.
- **Ajouter un espion :** avec `ludork_blueprint_debug_watch`, fournissez `pauseId`, éventuellement `frameId`, et `valueIndex`. Ajoutez le numéro de ligne dans la page, à partir de zéro, à `offset` ou, pour les valeurs de premier niveau supplémentaires, à `rootOffset`. Les lignes de portée `item` ou `more` ne peuvent pas recevoir d’espion. Pour retirer un espion, ajoutez aux paramètres obligatoires uniquement son indice `watchIndex` à partir de zéro dans la liste renvoyée par l’état.
