# Référence des inscriptions et des hooks

Référence de toutes les méthodes d’inscription, contextes de commande, passerelles hôte et hooks de cycle de vie exposés sur `IPluginRegistrar`. Toutes les inscriptions ont lieu exclusivement dans `IEditorPlugin.Register` ; une méthode `Register` vide (telle que générée par les modèles de création) est valide.

## Portée et ordre d’exécution

- **Portée active :** la page de démarrage ne charge que les extensions globales. Une fenêtre de projet combine les extensions globales et celles de ce projet pour les menus, les outils MCP, les menus contextuels de carte, les indications de texte, les noms affichés, les hooks Export/Run/Pack et les empreintes des participants à l’exportation. Chaque fenêtre résout ces inscriptions par rapport à son propre projet, même lorsqu’une autre fenêtre de projet a le focus.
- **Préséance des sources :** dans chaque portée, les inscriptions du répertoire de travail et celles de l’utilisateur fusionnent par ID d’extension, la copie du répertoire de travail l’emportant ; seule la copie sélectionnée contribue des commandes, des outils, des fournisseurs et des hooks.
- **Ordre et unicité :** les extensions globales s’exécutent avant les extensions de projet pour les fournisseurs et les hooks. Les éléments de menu sont triés par emplacement de menu et par `Order` (les commandes globales l’emportent en cas d’égalité). Les ID d’extension et les ID de commande doivent être uniques au sein de l’ensemble effectif des extensions globales et du projet actuel — les commandes de menu ordinaires et les commandes de menu contextuel de carte partagent un seul espace de noms d’ID de commande. Les inscriptions en conflit échouent au lieu d’écraser les précédentes. Des portées de projet indépendantes peuvent réutiliser des ID, et l’échec de chargement d’un projet ne bloque jamais les extensions globales ni celles des autres projets.

## Outils MCP

Appelez `RegisterToolset(new PluginToolset(name, tools))` dans `Register`. Seuls les outils explicitement inscrits apparaissent dans MCP. Les commandes de menu et les hooks restent distincts. L’exemple suivant utilise `Ludork.Plugin.Abstractions` et `System.Text.Json.Nodes` pour lire une ressource d’interface dans l’éditeur, y compris les modifications non enregistrées.

```csharp
public void Register(IPluginRegistrar registrar)
{
    JsonObject schema = new()
    {
        ["type"] = "object",
        ["properties"] = new JsonObject
        {
            ["key"] = new JsonObject { ["type"] = "string" }
        },
        ["required"] = new JsonArray("key"),
        ["additionalProperties"] = false
    };
    registrar.RegisterToolset(new PluginToolset("ui", [
        new PluginToolDefinition("read_type", "Read a UI asset's type by key.",
            PluginToolAccess.Read, schema, async (context, args, token) =>
            {
                string key = args["key"]!.GetValue<string>();
                JsonObject asset = await context.ReadResourceAsync("UI", key, token);
                return asset["value"]?["type"]?.DeepClone();
            })
    ]));
}
```

Les noms des ensembles d’outils et des outils doivent respecter le motif `[a-z][a-z0-9_]*`. Ludork convertit l’ID du manifeste en minuscules et remplace les points et traits d’union par des tirets bas. Pour `Example.UiTools`, l’outil de l’exemple se nomme `ludork_plugin_example_uitools_ui_read_type`. Un nom en double après conversion fait échouer l’inscription. [Autorisez l’extension](<../Guide de l’éditeur/Connecter des outils d’IA avec MCP.md#choisir-les-permissions>), puis transmettez `{"key":"Title"}` pour consulter le type de l’interface Title.

Chaque `PluginToolDefinition` fournit un nom, une description, un niveau `PluginToolAccess`, un schéma d’entrée et un gestionnaire asynchrone. L’entrée est un objet. Déclarez `properties` et `additionalProperties: false` sur chaque objet, y compris les objets imbriqués. Le tableau facultatif `required` accepte les champs déclarés, sans doublons. L’hôte réserve `revision` et `confirmation` au premier niveau. Utilisez `type` pour les chaînes, les entiers sur 32 bits, les nombres, les booléens, les objets et les tableaux avec `items`. Vous pouvez ajouter un tableau `enum` non vide et une `description`. Un mot-clé non pris en charge fait échouer l’inscription.

Le gestionnaire reçoit un `PluginToolContext`, un `JsonObject` contenant les arguments et un `CancellationToken`. Il renvoie `Task<JsonNode?>`. Transmettez le jeton d’annulation aux opérations asynchrones. Le contexte est valable uniquement pendant cet appel. `ReadResourceAsync(section, key, token)` renvoie l’objet `data` de `ludork_resource_read`. Excluez les identifiants secrets et les réglages privés des résultats et des journaux. Si le gestionnaire lève une exception, `Run` signale l’échec de la tâche et les autres appels renvoient `plugin_failed`.

`PluginToolContext.Revision` indique la révision du projet au début de l’appel. Durant cet appel, `MapEditorHost` permet de lire les instantanés et d’appeler `ValidateRegion`. Il ne propose aucune carte par défaut, aucun rendu natif des acteurs et aucun enregistrement direct. Seul un outil `Run` peut appeler `RunProjectScriptAsync`, avec un fichier d’entrée situé dans le dossier de sa propre extension. Pour une modification après aperçu, conservez avec la proposition la révision du projet et la `Revision` de l’instantané de carte. Refusez l’application si le projet a changé et transmettez la révision de la carte dans `baseRevision` lors de la [modification de région](<../Guide de l’éditeur/Connecter des outils d’IA avec MCP.md#vérifier-et-enregistrer-les-modifications>).

| Accès | Contrat du gestionnaire |
|---|---|
| `Read` | Renvoyez du JSON sans modifier le projet. |
| `Edit` | Renvoyez une opération que l’éditeur appliquera à sa copie de travail. Le client fournit la `revision` actuelle à l’outil de l’extension. L’examen des modifications et l’enregistrement restent des étapes distinctes. |
| `Run` | Le projet doit être disponible et les modifications enregistrées. Le client reçoit un `taskId`. Consignez la progression avec `context.WriteLine(message)`. Le résultat figure dans `data.output` de `ludork_task_status`. L’accès à l’extension est requis pour consulter l’état, lire les journaux ou annuler la tâche. Le lancement et l’annulation exigent aussi `run`. |
| `Delete` | Lors de la prévisualisation, renvoyez le chemin du fichier relatif au projet sous forme de chaîne JSON. L’éditeur vérifie les références et gère la suppression. |

Pour `Edit`, utilisez `resource_edit`, `resource_create`, `resource_batch`, `map_paint`, `map_layers`, `map_actors`, `map_replace_region` ou `world_place`. Par exemple, pour modifier la fréquence de simulation d’un effet de particules existant, renvoyez `{"operation":"resource_edit","arguments":{"section":"Particles","key":"Sparks","changes":{"simulationRate":60}}}`.

Pour `Delete`, Ludork inscrit aussi un outil de prévisualisation portant le suffixe `_preview`. Appelez-le avec les arguments de l’outil et la `revision` actuelle. Vérifiez la cible, puis appelez l’outil de suppression correspondant dans les deux minutes, sur la même connexion, avec les mêmes arguments, la même révision et la `confirmation` à usage unique. Une nouvelle prévisualisation invalide la confirmation précédente sur la même connexion. L’éditeur vérifie à nouveau la cible et la supprime sans rappeler le gestionnaire. [La suppression est immédiate et irréversible dans l’éditeur](<../Guide de l’éditeur/Connecter des outils d’IA avec MCP.md#gérer-les-fichiers>).

## Commandes de menu

`RegisterMenuCommand(PluginMenuCommand)` ajoute une commande à `File`, `Edit`, `Game`, `Database`, `Help` ou `Plugins`. Les ID de commande doivent être non vides et uniques dans l’ensemble effectif, et `Order` détermine le placement dans le menu.

| Champ `PluginMenuCommand` | Signification |
|---|---|
| `Id` | ID de commande non vide, unique dans l’ensemble effectif |
| `Location` | L’un des six emplacements de menu pris en charge |
| `Order` | Clé de tri numérique dans le menu |
| `Label` | Texte affiché, déjà localisé |
| `Handler` | `PluginMenuHandler` asynchrone |

Le `PluginMenuContext` transmis à `Handler` fournit le chemin de projet facultatif, la langue de l’éditeur, le répertoire en lecture seule de l’extension, le répertoire de données d’extension accessible en écriture, l’UI de messages, l’invalidation des indications de texte, le magasin de secrets propre à l’extension, les passerelles hôte facultatives (assistant Blueprint, espace de travail Blueprint du projet et nettoyage des ressources) et un `CancellationToken`. Les extensions source Avalonia qui référencent `Ludork.Plugin.Avalonia` peuvent convertir `UserInterface` en `IAvaloniaPluginUserInterface` pour obtenir la véritable fenêtre propriétaire. Retournez `PluginResult.Completed()` en cas de succès ou `PluginResult.Failed(error)` en cas d’échec géré.

## Commandes de menu contextuel des éléments de carte

`RegisterMapContextMenuCommand(PluginMapContextMenuCommand)` ajoute une commande après les actions intégrées lorsque l’utilisateur fait un clic droit sur un élément de carte (jamais lors d’un clic droit sur un espace vide de la liste des cartes). Les ID de commande partagent l’espace de noms unique avec les commandes de menu ordinaires, `Order` trie les commandes d’extension et `Label` est le texte affiché, déjà localisé.

| Champ `PluginMapContextMenuCommand` | Signification |
|---|---|
| `Id` | ID de commande non vide, unique dans l’ensemble effectif |
| `Order` | Clé de tri numérique |
| `Label` | Texte affiché, déjà localisé |
| `Handler` | `PluginMapContextMenuHandler` asynchrone |

`PluginMapContextMenuContext` fournit `MapKey` (la carte ayant reçu le clic droit), le chemin du projet, la langue de l’éditeur, les répertoires de l’extension, l’UI de messages, l’invalidation des indications de texte, le magasin de secrets, `CancellationToken` et `MapEditorHost`, et retourne `PluginResult` comme une commande de menu ordinaire.

### Contrat `IMapEditorHost`

`IMapEditorHost` est une frontière lecture/écriture étroite — les extensions ne reçoivent jamais `ProjectDataStore`, les view models de l’éditeur, `MapPanel`, les contrôles de l’hôte ni du JSON modifiable de l’éditeur.

| Membre `IMapEditorHost` | Signification |
|---|---|
| `ProjectPath` | Racine du projet ouvert |
| `CellSize` | Taille de cellule source en lecture seule, issue de la déclaration compilée du moteur, indépendante du zoom de l’aperçu |
| `SuggestedMapKey` | Carte ayant ouvert l’extension, lorsqu’elle est disponible |
| `ListMaps()` | Résumés ordonnés des cartes, contenant la clé et le nom d’affichage |
| `ReadMap(mapKey)` | Instantané immuable de la carte actuelle en mémoire |
| `ReadTileset(tilesetKey)` | Instantané immuable du tileset |
| `ListActorBlueprints()` | Résumés des Blueprints d’acteur (`Key` est la référence canonique de la classe ; `DisplayName` est la clé du Blueprint de projet) |
| `ReadActorBlueprintPreview(blueprintReference)` | Apparence par défaut résolue de l’acteur à la cellule `(0, 0)` pour un Blueprint d’acteur existant |
| `AcquireActorPreview(snapshot)` | Poignée d’aperçu de matériau natif (`IPluginActorPreview`) pour un instantané d’acteur résolu |
| `ResolveAssetFile(assetPath)` | Résout un chemin logique au moment des E/S de fichiers finales de l’éditeur ; vide si indisponible |
| `GetSaveDirectoryAsync(cancellationToken)` | Retourne le répertoire de sauvegarde utilisateur absolu du projet sans le créer |
| `ReplaceLayerAndSaveAsync(request, cancellationToken)` | Remplacement de calque contrôlé par révision et enregistrement direct d’une seule carte |
| `ReplaceActorsInRegionAndSaveAsync(request, cancellationToken)` | Remplacement contrôlé par révision des placements d’acteurs dans la région rectangulaire d’un calque |
| `ValidateRegion(request)` | Vérifie un remplacement de terrain et d’acteurs sans modifier la carte ni l’historique |
| `ReplaceRegionAndSaveAsync(request, cancellationToken)` | Vérifie à nouveau la proposition et enregistre les deux changements ensemble |
| `RunProjectScriptAsync(scriptPath, request, cancellationToken)` | Exécute une entrée Lua avec le runtime de jeu du projet actuel et retourne son résultat d’objet JSON |

`GetSaveDirectoryAsync` lit le `APP_NAME` statique dans le `Scripts/Entry.lua` enregistré et suit les [règles des répertoires de jeu de bureau](<../Guide de l’éditeur/Paramètres du projet et organisation des ressources.md#configuration-du-jeu>). Il n’exécute jamais Lua et ne crée jamais de répertoires ; un nom illisible ou invalide, un répertoire personnel indisponible ou une annulation font échouer l’appel.

### Instantanés de carte, de tileset et d’acteur

- **Instantanés de carte et de passage (`PluginMapSnapshot`) :** expose l’identité, les dimensions, une `Revision` opaque (à recopier telle quelle dans les requêtes d’écriture), les calques ordonnés avec `Visible`, les matrices rectangulaires `Tiles` et `AutoTiles`, et une matrice `Passage` à la taille de la carte. Chaque `PluginMapPassage` donne le `Passable` du terrain ainsi que les permissions de déplacement résolues `Up`, `Right`, `Down` et `Left`, à travers les calques de terrain visibles, les AutoTiles, les bords de carte et les indicateurs directionnels des deux extrémités ; l’occupation par les acteurs est traitée séparément.
- **Tilesets et chemins de ressources :** les instantanés de tileset incluent les dimensions des tuiles, leur nombre et leur praticabilité. Les valeurs `AssetPath` des tilesets et des acteurs restent des chemins `/Game/Assets/...` à la casse exacte — n’appelez `ResolveAssetFile` qu’aux E/S de fichiers natives finales, jamais pour des instantanés ou des caches intermédiaires.
- **Instantanés d’acteurs (`PluginMapActorSnapshot`) :** chaque calque expose des instantanés d’acteurs immuables portant `Tag`, `BlueprintReference` et des visuels résolus par le résolveur de l’éditeur de carte, qui applique Blueprints, scripts et surcharges d’instance. `SourceRect` est le rectangle de texture statique résolu (y compris la première image de la direction du personnage — ne recalculez pas la disposition des planches de personnages).
- **Transformations d’acteurs, propriétés de surface et substituts :** la translation, l’échelle, l’origine, la rotation, `SurfaceProperties`, `Material`, `MaterialParameters` et `PreviewOpacity` (`0.25` pour les acteurs invisibles, `1.0` pour les acteurs visibles) sont pré-résolus. `PluginMapActorSnapshot.SurfaceProperties` est un enregistrement `Ludork.Plugin.Abstractions.SurfaceProperties` contenant `Hue`, `Opacity`, `LightBlock` et `LightingWeight` (valeurs par défaut `0`, `1`, `0`, `1`). Si le visuel manque, `AssetPath` est vide et `SourceRect` vaut `null` pour les substituts de cellule. Mettez le rendu à l’échelle selon `CellSize`, et non selon les dimensions des tuiles du tileset.
- **Aperçu natif de matériau d’acteur :** appelez `IMapEditorHost.AcquireActorPreview(snapshot)` pour un rendu natif du matériau sur l’image source résolue. Le `IPluginActorPreview` retourné expose `Changed` et une `Frame` avec des pixels BGRA prémultipliés, des dimensions, `OffsetX`/`OffsetY` et toute erreur de matériau. Appliquez `OffsetX`/`OffsetY` par rapport à l’origine de l’image source avant la transformation de l’acteur (les matériaux déplacés peuvent agrandir l’image). Définissez `IsActive = false` tant que l’aperçu est masqué et libérez la poignée une fois terminé ; l’animation de l’image source reste à la charge de l’extension.

### Écritures de calque et de région d’acteurs

- **Remplacement de calque de tuiles (`PluginMapLayerWriteRequest`) :** identifie la carte et le calque, reprend `BaseRevision` et `ExpectedTilesetKey`, et fournit les matrices complètes `Tiles` et `AutoTiles` de taille `Height × Width`. Pour des modifications régionales de tuiles, copiez les matrices de l’instantané et ne modifiez que le rectangle cible. `PluginMapWriteResult` distingue le succès, le conflit de révision/tileset et l’erreur, et retourne la révision actuelle. Les échecs de validation ou d’écriture laissent intacts la mémoire de l’éditeur, l’historique d’annulation et l’UI.
- **Remplacement de région d’acteurs (`PluginMapActorRegionWriteRequest`) :** identifie `MapKey`, `LayerName`, `BaseRevision`, un `PluginMapRegion(X, Y, Width, Height)` indexé à partir de zéro, un `PreserveBaseClassReference` requis et une liste non vide de `PluginMapActorPlacement(BlueprintReference, X, Y)`. L’hôte préserve les acteurs hors du rectangle et ceux à l’intérieur dont la classe résolue dérive de `PreserveBaseClassReference`, en supprimant les autres acteurs intérieurs et leurs surcharges d’instance, tout en gardant intacts les enregistrements préservés. Les tuiles et les AutoTiles ne sont pas touchés.
- **Validation des placements d’acteurs :** les nouveaux placements doivent référencer des Blueprints d’acteur valides sur des cellules praticables distinctes à l’intérieur du rectangle, sans collision avec les acteurs préservés ni avec les acteurs des autres calques ; l’hôte attribue des tags uniques à l’échelle de la carte. Les calques masqués, les limites invalides, les classes non résolues, les tags existants invalides ou en double et les conflits de révision font échouer l’opération avant l’écriture.
- **Remplacement combiné (`PluginMapRegionWriteRequest`)** avec `MapKey`, `TerrainLayerName`, `ActorLayerName`, `BaseRevision`, `ExpectedTilesetKey`, `Region`, `Tiles` et `Placements`. Les deux calques doivent être visibles et peuvent être identiques. `Tiles` contient exactement `Region.Height` lignes de `Region.Width` indices de tuiles. La valeur `null` efface la tuile correspondante. Toutes les AutoTiles du rectangle sur le calque de terrain sont effacées.
- **Suppression et placement des acteurs.** Le remplacement combiné retire tous les acteurs du rectangle sur le calque d’acteurs, avec leurs tags et leurs surcharges d’instance. Une liste `Placements` vide laisse le rectangle sans nouvel acteur. Indiquez les coordonnées absolues sur la carte. L’hôte vérifie les positions sur le terrain obtenu et tient compte des acteurs conservés. Les autres calques et le contenu hors du rectangle restent intacts.
- **Vérification des passages.** Avec `RequireOpenGround = true`, le terrain obtenu doit être praticable dans les cellules effacées et bloqué dans les cellules peintes. Deux cellules effacées du rectangle qui partagent un côté doivent communiquer. La valeur par défaut est `false`. `ValidateRegion` renvoie un `PluginMapWriteResult` sans enregistrer. Transmettez de nouveau la révision d’origine lors de l’application.
- **Enregistrement direct et sémantique d’annulation :** chaque écriture réussie met à jour la carte en mémoire, enregistre atomiquement uniquement `Data/Maps/<mapKey>.json`, ajoute une étape d’annulation à l’historique de cette carte, fait avancer sa révision et actualise la carte et le calque ciblés. Toute modification non enregistrée déjà présente sur cette même carte est incluse dans cet enregistrement ; les autres cartes et documents du projet ne sont pas enregistrés et conservent leur état modifié. Une annulation restaure l’état en mémoire d’avant l’écriture et marque la carte comme modifiée, sans enregistrement automatique.
- **Protection contre un changement de chemin en attente :** les écritures sont refusées tant que la carte cible a un changement de chemin associé non enregistré ; effectuez d’abord un enregistrement global.

### Exécution de scripts de projet

`RunProjectScriptAsync` lance l’exécutable de jeu du projet lui-même sur un fichier d’entrée `.lua` ou `.luac` absolu existant et une requête `JsonObject` indépendante, avec la racine du projet comme répertoire de travail (sans invoquer l’`Entry` normal ni enregistrer les documents du projet).

- **Préconditions :** les documents de projet non enregistrés autres que les cartes sont refusés, et les projets C++ Source exigent une compilation native à jour. L’exécution échoue également si `APP_NAME` ne peut pas être résolu depuis `Scripts/Entry.lua`.
- **Arguments et initialisation :** l’entrée reçoit le chemin du JSON de requête temporaire dans `arg[1]`, le chemin du JSON de sortie requis dans `arg[2]` et le `APP_NAME` résolu dans `arg[3]`. Appelez `Engine.setAppName(arg[3])` avant de charger les modules du projet afin que les données utilisateur et les remplacements de ressources se résolvent correctement. Exportez les matériaux avant de lancer un script qui les utilise.
- **Contrat de résultat et limites :** écrivez un objet JSON dans `arg[2]` avant de quitter. `PluginProjectScriptResult.Success` confirme une exécution et un décodage sans erreur, `Data` contient l’objet JSON et `Error` décrit les échecs côté hôte (les champs de charge utile de l’extension relèvent de sa propre responsabilité). Les résultats dépassant 32 Mio, les objets JSON manquants ou invalides, les codes de sortie non nuls et les modifications des entrées du projet détectées pendant l’exécution font tous échouer la requête.
- **Cycle de vie du processus :** l’hôte capture stdout et stderr, termine le processus en cas d’annulation ou au bout de 60 secondes, puis supprime le répertoire temporaire de requête/résultat. Comme le script s’exécute en tant que processus enfant complet plutôt que dans un bac à sable restreint, il contrôle ce qu’il charge ; [l’extension officielle Mota Map Fill](<Extensions officielles/Mota Map Fill.md>) utilise ce point d’entrée pour décoder des sauvegardes et calculer des aperçus de combat sans démarrer de scène.

## Indications de texte et noms affichés

`RegisterTextHintProvider(ITextHintProvider)` inscrit une résolution synchrone d’indications de texte. `TextHintContext` fournit le chemin du projet, la langue de l’éditeur et le texte actuel du champ.

`RegisterDisplayNameProvider(IDisplayNameProvider)` inscrit une résolution synchrone de noms affichés pour les titres et segments de catégorie des nœuds Blueprint (`DisplayNameKind.BlueprintNode`) ainsi que pour les libellés de variables et noms de ports Blueprint (`DisplayNameKind.Label`). `DisplayNameContext` fournit `ProjectPath`, `EditorLanguage`, `Kind`, la clé brute `Key` et un éventuel `ExplicitName` issu des métadonnées. Renvoyer `null` passe le relais aux fournisseurs suivants, puis à `ExplicitName` ou au formatage anglais par défaut des identifiants.

Les deux chaînes de fournisseurs s’exécutent dans l’ordre des extensions où le premier résultat non vide l’emporte, s’actualisent ensemble lors d’un appel à `ITextHintRefresh.Invalidate()` ou d’un changement de langue de l’éditeur, et consignent les exceptions levées comme diagnostics d’extension.

## Before Export, Before Run et Before Pack

- **Before Export (`RegisterBeforeExportHook`) :** accepte `IProjectExportHook` (qui étend `IProjectOperationHook` avec `ProjectExportFiles GetFiles(string projectPath)`). `GetFiles` inspecte sans modifier les fichiers et retourne des `InputPaths` et `OutputPaths` concrets relatifs au projet, sans doublons ni chevauchement entrée/sortie (déclarez aussi les fichiers d’entrée manquants afin que leur création ultérieure soit détectée) ; `ExecuteAsync` effectue le travail.
- **Séquencement de l’exportation et empreintes :** l’exportation enregistre et valide le projet, exécute les hooks Export séquentiellement, génère les fichiers des données générales et de l’UI, compile les Blueprints et consigne le succès. L’éditeur calcule une empreinte des fichiers déclarés et de l’identité des extensions d’exportation (y compris la portée de projet pour les extensions de projet) pour décider si une nouvelle exportation est nécessaire. Les hooks Export s’exécutent pour **Exporter**, pour **Exporter et lancer** après confirmation, et pour chaque **Empaqueter le projet** de l’éditeur ; un hook Before Run qui modifie les entrées d’exportation force une nouvelle exportation avant le lancement. Consultez [Compiler, exporter et lancer](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md#compiler-exporter-et-lancer>).
- **Before Run et Before Pack (`RegisterBeforeRunHook`, `RegisterBeforePackHook`) :** acceptent `IProjectOperationHook` et s’exécutent séquentiellement avant leur opération. L’empaquetage du jeu par l’éditeur exécute une exportation complète avant de lancer les hooks Before Pack, puis revérifie l’état d’exportation à leur issue et interrompt l’empaquetage si les entrées ou les sorties ont changé. La [conversion en projet Standalone](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md#convertir-un-projet-source-en-projet-standalone>) n’exécute que les hooks Export — elle ignore les hooks Before Pack et leurs exclusions d’empaquetage. Tout résultat d’échec ou toute exception abandonne les hooks suivants et bloque l’opération. Respectez le `CancellationToken` et signalez la progression via `IPluginOutput`.

| Champ du contexte d’opération | Signification |
|---|---|
| `ProjectPath` | Racine du projet ouvert |
| `EditorLanguage` | Clé de langue actuelle de l’éditeur |
| `Operation` | `ProjectOperationKind.Export`, `Run` ou `Pack` |
| `Packaging` | Non null uniquement pendant les hooks Before Pack ; null pendant Export et Before Run |
| `Output` | Sortie d’opération en ajout seul |
| `TextHints` | Demande d’actualisation des indications de texte et des noms affichés |
| `CancellationToken` | Jeton d’annulation de l’opération en cours |

Lorsque `Packaging` est non null, `IProjectPackaging` expose les contrôles suivants :

| Membre `IProjectPackaging` | Signification |
|---|---|
| `UseLuac` | Indique si l’utilisateur a sélectionné la compilation Lua dans les options d’empaquetage |
| `UseLdPak` | Indique si l’empaquetage archive les arborescences `Assets`, `Data` et `Scripts` (après exclusions) dans `Assets.ldpak`, `Data.ldpak` et `Scripts.ldpak` à la racine du paquet |
| `CompileLuaDirectory(relativePath)` | Sélectionne un répertoire Lua à compiler, par son chemin relatif au projet. Sélectionner tout le répertoire `Scripts` compile également le code intégré aux Blueprints. Voir [Empaquetage du code Blueprint](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md#empaquetage-du-code-blueprint>). |
| `ExcludeFile(relativePath)` | Omet un fichier relatif au projet du paquet final |
| `ExcludeDirectory(relativePath)` | Omet une arborescence de répertoire relative au projet du paquet final |

Par exemple, un hook avant empaquetage peut appeler `context.Packaging?.ExcludeDirectory("Assets/ConceptArt")` pour conserver les dessins préparatoires dans le projet tout en les omettant du paquet de jeu. Les [exclusions intégrées](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md#fichiers-empaquetés-et-exclus>) s’appliquent même lorsqu’aucune extension n’est chargée.

## Hooks de fusion de modèle de nouveau projet

`RegisterTemplateMergeHook(IProjectTemplateMergeHook)` permet aux extensions globales de fusionner des ressources structurées lorsque **Nouveau projet** applique un modèle de jeu par-dessus la base Vide :

- `GetManagedFiles(ProjectTemplateMergeContext)` retourne les chemins relatifs au projet (avec `/`) que l’extension fusionnera ; `ludork-toolchain pack game-template apply` ignore ces chemins au lieu de les écraser intégralement. Plusieurs extensions ne peuvent pas revendiquer le même chemin.
- `MergeAsync(ProjectTemplateMergeContext)` lit les copies du projet de base (`BaseProjectPath`) et du modèle de jeu (`GameTemplatePath`) puis écrit les résultats fusionnés dans `BaseProjectPath`. Tout échec interrompt la création du projet et supprime le répertoire de préparation.

## Assistants Blueprint

Un assistant Blueprint inscrit une `PluginMenuCommand` ordinaire et possède sa propre UI, ses paramètres et son historique de conversation (l’hôte ne fournit ni fenêtre ni contrôles d’assistant ; `IAvaloniaPluginUserInterface` ne fournit qu’une fenêtre propriétaire facultative). Dans une fenêtre de projet, `PluginMenuContext.BlueprintAssistantHost` fournit le chemin du projet, le Blueprint actuel suggéré, les clés de Blueprint disponibles et `CreateSession`.

- **Frontières de session et d’espace de travail :** `IBlueprintAssistantSession` se lie à un Blueprint existant, exposant sa révision de base et un `IBlueprintAssistantWorkspace`. L’espace de travail peut lister et lire des Blueprints, interroger le catalogue d’API, rechercher ou lire du code source du projet figurant sur la liste d’autorisation, interroger la documentation officielle, valider des candidats et préparer des propositions — il ne peut pas modifier directement les Blueprints ni accéder à des services arbitraires de l’éditeur.
- **Approbation et application :** l’extension conserve la session et appelle explicitement appliquer ou abandonner après approbation de l’utilisateur. L’application revérifie la révision de base et la validité des candidats, enregistre un instantané d’annulation, marque les données du projet comme modifiées et actualise les éditeurs ouverts pour ce Blueprint, sans enregistrer sur le disque.
- **Secrets :** stockez les clés d’API dans le `PluginMenuContext.SecretStore` à portée limitée ; consultez [Stocker des secrets](<UI Avalonia, secrets et localisation.md#stocker-des-secrets>).

### Requêtes de documentation officielle

| Membre de documentation | Résultat |
|---|---|
| `SearchDocumentationAsync(query, maxResults, cancellationToken)` | Correspondances de mots-clés dans les titres, les chemins et le Markdown complet, avec clés de document, extraits et URL des pages officielles |
| `ReadDocumentationAsync(documentKey, startLine, lineCount, cancellationToken)` | Lignes Markdown numérotées d’après une clé de document et une plage de lignes numérotées à partir de 1, avec l’URL de sa page officielle |

Ces méthodes récupèrent à la demande, depuis le site web prédéfini, l’index de recherche correspondant à la version et à la langue de documentation sélectionnées dans l’éditeur (comme la [documentation en ligne](<../Guide de l’éditeur/Page d’accueil, espace de travail et raccourcis.md#documentation-en-ligne>)), en partageant un instantané en cache par espace de travail de requête. Elles n’acceptent que des requêtes et des clés de document (jamais de chemins de projet ni d’URL arbitraires). Les index manquants ou invalides et les échecs réseau retournent des erreurs d’outil sans changer de version ni de langue.

Les résultats de documentation sont plafonnés à 12 000 caractères : poursuivez la lecture à partir de `nextLine` lorsqu’il est présent, et examinez `truncatedLine` lorsque la fin d’une ligne surdimensionnée a été omise (la reprise se fait à la ligne suivante). Les métadonnées du catalogue d’API restent la référence pour les API Blueprint concrètes ; consultez [l’extension officielle Blueprint AI](<Extensions officielles/Blueprint AI.md#documentation-officielle>).

## Espace de travail Blueprint du projet

Dans une fenêtre de projet, `PluginMenuContext.BlueprintWorkspace` expose `IPluginBlueprintWorkspace` avec le `ProjectPath` absolu. Appelez `CaptureAsync(cancellationToken)` pour obtenir un `IPluginBlueprintSnapshot` reflétant les modifications de Blueprint actuellement en mémoire ; si le projet ne peut pas être modifié, l’espace de travail lève `PluginWorkspaceUnavailableException`.

| Membre de l’instantané | Signification |
|---|---|
| `GeneralData` | Associe chaque clé de type de données générales à son module d’énumération (`EnumModule`) et aux ID de ses membres (`Members`) |
| `ManagedBlueprintPaths`, `PathComparer` | Chemins absolus déjà gérés par l’éditeur et comparateur de chemins du système de fichiers du projet |
| `DescribeClass(reference)` | Référence canonique, ascendance et schémas de champs modifiables d’une classe Lua, ou `null` si inconnue |
| `ResolveBlueprints(additional, fields, cancellationToken)` | Ascendance de classe effective et valeurs de champs demandées à travers les Blueprints gérés et les entrées supplémentaires `PluginBlueprintSource(Path, Data)` |
| `CheckDestination(projectRelativePath)` | Valide un chemin `.json` relatif au projet sous `Data/Blueprints`, en retournant `Available`, `Occupied` ou `Invalid` (`Invalid` si un segment utilise un [nom réservé](<../Premiers pas/Modèles de projet.md#référence-des-modèles>)) |
| `CreateAsync(blueprints, cancellationToken)` | Crée atomiquement un lot de fichiers `PluginBlueprintCreation(Path, Parent, Attributes)` avec leurs graphes d’événements initiaux et actualise l’éditeur |

Chaque source supplémentaire passée à `ResolveBlueprints` doit spécifier un chemin `.json` absolu sous `Data` et un objet JSON de Blueprint ; les Blueprints gérés ont la priorité en cas de chemins identiques, et chaque `PluginResolvedBlueprint` identifie son Blueprint par son `Path` absolu. Pour `CreateAsync`, chaque parent doit dériver de `Engine.Actor` (une classe Lua, un Blueprint de projet existant ou une autre entrée du même lot), toutes les destinations doivent être disponibles et distinctes, et la révision de document capturée doit toujours être actuelle (une révision périmée lève `PluginWorkspaceUnavailableException` ; capturez un nouvel instantané pour réessayer). [L’extension officielle General Data Blueprint Export](<Extensions officielles/General Data Blueprint Export.md>) utilise cet espace de travail pour créer les Blueprints d’acteur manquants.

## Nettoyage des ressources

Dans une fenêtre de projet, `PluginMenuContext.ResourceCleanupHost` expose `IResourceCleanupHost`. L’extension possède son UI d’analyse, sa liste de conservation native intégrée et la confirmation finale ; l’hôte possède l’analyse des références statiques, la validation des rapports, le stockage de la liste de conservation du projet et la mise à la corbeille du système.

| Membre | Signification |
|---|---|
| `ProjectPath` | Racine du projet ouvert |
| `ReadKeepPathsAsync` / `SaveKeepPathsAsync` | Lit ou remplace les ajouts du projet dans `EditorCache/ResourceCleanupKeep.list` (une liste vide supprime le fichier) |
| `ScanAsync(nativeKeepPaths, userKeepPaths, progress, cancellationToken)` | Analyse les références statiques et retourne un rapport immuable des candidats, catégories, tailles et problèmes |
| `TrashAsync(reportId, progress, cancellationToken)` | Revalide et met à la corbeille tous les candidats du rapport, en retournant les chemins déplacés, les chemins restants et toute erreur |

`ResourceCleanupProgress` signale l’étape, les compteurs effectué/total et le chemin actuel. Les rapports contenant des problèmes d’analyse ne peuvent pas être mis à la corbeille, et des entrées de projet modifiées invalident les rapports existants. L’hôte ne se rabat jamais sur une suppression définitive lorsque la corbeille du système n’est pas disponible. Consultez [l’extension officielle Resource Cleanup](<Extensions officielles/Resource Cleanup.md>) pour les limites de l’analyse et le flux de travail de revue.

## Points d’extension non pris en charge

Il n’existe aucun hook public pour les panneaux ancrés dans l’hôte, les barres d’outils, les menus contextuels arbitraires, les types de données personnalisés ou les événements de l’éditeur. `RegisterMapContextMenuCommand` est le seul point d’extension de menu contextuel. Les extensions peuvent ouvrir leurs propres fenêtres Avalonia depuis une commande, mais ne peuvent pas injecter de contrôles dans les vues appartenant à l’éditeur.
