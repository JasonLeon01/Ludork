# Contrat du runtime de l’UI déclarative

Les Views générées construisent et possèdent l’arbre d’objets UI natifs, tandis que les Controllers y superposent le comportement métier, l’observation des données et les collections dynamiques. Cette page définit le cycle de vie au runtime ainsi que les garanties de propriété et de libération entre Views, fenêtres et contrôles.

## Créer une View

```lua
local InventoryView = require("Internal.UI.Inventory")

local inventory = InventoryView.new()
inventory:mount(uiManager, logicalSize)
```

`View.new()` instancie la ressource JSON, enveloppe les ressources imbriquées dans leurs classes de View générées et remplit récursivement toutes les références typées sans nécessiter de Controller. La construction ne monte pas l’arbre à l’écran — appelez `mount` ou `attachTo` explicitement.

- **Membres de la View** : chaque View expose `assetKey`, `designSize: sf.Vector2f`, l’`instance: Engine.AssetInstance` native, sa `root` typée, `controls` (contrôles système natifs) et `assets` (Views enfants typées). Accédez à un contrôle enfant via `inventory.assets.ItemRow.controls.Label` ; les clés correspondent aux noms exacts propres à la ressource, utilisez donc l’indexation par crochets pour les noms qui ne sont pas des identifiants Lua.
- **Partage des ressources** : les références répétées au sein d’une même View de premier niveau partagent la définition de ressource chargée et la texture source, tandis que chaque instance imbriquée possède sa propre View, ses contrôles natifs, son rectangle de texture et son état d’animation indépendants (passez cette View enfant à son Controller). Un `WrapBox` partage les mêmes ressources lorsque son nombre d’instances augmente. Créer une nouvelle View de premier niveau ou reconstruire un instantané d’aperçu alloue de nouvelles ressources.

## Lier le comportement métier

Un module de fenêtre définit un Controller privé et renvoie `Ui.DefineWindow(viewClass, Controller, nativeBase?)` (`nativeBase` par défaut : `Engine.Canvas`). L’UI renvoyée hérite de `nativeBase`, tandis que le Controller (`UiController`) et la View générée restent des objets distincts. Appelez `Window.new(...businessArgs):mount(uiManager)` pour créer et enregistrer la fenêtre ; un Controller vide n’a pas besoin d’`init` et affiche le modèle tel que défini dans la ressource.

### Cycle de vie de construction

1. Créez l’hôte natif et la View générée, liez les deux au Controller et attachez la View.
2. Appelez la méthode métier optionnelle `init(...)`. À ce stade, `self.ui` est la View typée, `self.view` est `Engine.AssetInstance`, `self.root` est la racine native et `self.host` est l’UI de fenêtre (qui expose `window.ui` et garde le Controller privé).
3. Exécutez `prepare` pour appeler `bind`, `refresh` et recalculer la disposition.
4. Appelez `ready` (optionnel, pour la logique métier qui dépend de la disposition préparée) et appliquez l’état masqué initial configuré.

`Ui.DefineWindow` transfère les méthodes d’instance du Controller (`camelCase`), les fonctions utilitaires statiques (`PascalCase`), les constantes `SCREAMING_SNAKE_CASE` et `Publish` vers la classe publique de la fenêtre, tout en gardant les hooks de construction privés (voir [Organisation des fichiers](<Processus de création.md#organisation-des-fichiers>)). Les Controllers de ligne et de scène indépendants utilisent `Ui.Define(viewClass, definition, baseClass?)` et `Controller.new(model, ui?)` ; une View fournie doit correspondre à la classe générée et accepte au plus un Controller.

### `Controller.windowOptions`

| Groupe d’options | Champs et comportement |
|---|---|
| Placement et dimensionnement | `position`, `centered`, `screen` (étendue plein écran). La taille de l’hôte provient du modèle, sauf si le comportement plein écran est demandé. |
| Interaction initiale | `hidden`, `returnButton`, `focusable`. |
| Bases de fenêtre | `frame` (par défaut `"WindowFrame"`), `content` (par défaut `"Content"`). |
| Bases sélectionnables | `list`, `scroll`. Les limites de sélection et de clic proviennent de la disposition native des éléments du ListView. |
| Transitions | `transitionTarget` choisit un nœud cible d’animation. |

`windowOptions` ne configure que le comportement de l’hôte ; il ne reproduit jamais la hiérarchie JSON et n’évalue aucune expression métier.

## Observer les champs du modèle de données et lier les callbacks

- **`Controller:watch(target, field, method, immediate?)`** : surveille un champ de table ou d’userdata via le `Class.monitor` natif. Passez une méthode de Controller non liée, qui reçoit `(controller, newValue, oldValue)`. Par défaut (`immediate = true`), elle s’exécute immédiatement avec `Class.MISSING` comme `oldValue` ; passez `false` pour attendre le premier changement. Le `stop()` renvoyé annule cet abonnement, et la libération du Controller ou le recyclage d’une ligne annule automatiquement toutes les surveillances possédées.
- **Sémantique de surveillance superficielle** : `watch` n’observe que les écritures directes sur le champ ; les mutations à l’intérieur d’un champ de type table exigent donc des surveillances distinctes ou un événement d’actualisation explicite. L’égalité, les écritures de `nil` et la propagation des erreurs suivent les [Utilitaires de classe](<../../Premiers pas/Ludork Lua avancé.md#utilitaires-de-classe>).
- **`Controller:bindCallback(method)`** : enveloppe une méthode de classe non liée (par exemple `self:bindCallback(Controller.confirm)`) avec une référence faible, en fournissant `self` et en transmettant les arguments et les valeurs de retour. Les appels cessent après la libération du Controller, le passage du ramasse-miettes ou le recyclage d’une ligne, et les callbacks périmés restent inertes après la réutilisation d’une ligne.

## Préparation, fenêtres enfants et montage

- **Habillages de fenêtre** : attacher une View à un hôte de fenêtre préserve les propriétés `windowSkin` et `repeated` du cadre définies dans la ressource, au lieu de les surcharger par les valeurs par défaut de l’hôte ; des appels explicites à `applyWindowSkin()` appliquent les paramètres de l’hôte.
- **Montage des fenêtres** : `Window.new(...)` prépare et attache automatiquement sa View. `window:mount(uiManager)` enregistre l’hôte une seule fois, `window:unmount()` le détache tout en gardant la fenêtre réutilisable, et `window:dispose()` effectue la libération définitive.
- **Fenêtres enfants** : `self:createChild("AssetName", ChildWindow, ...businessArgs)` appelle `ChildWindow.FromView(self.ui.assets.AssetName, ...)` (qui accepte aussi une View enfant explicite). Les deux réutilisent les contrôles de la View enfant et son parent déclaré, lient un hôte d’entrée et préparent le Controller enfant. La position, la taille et l’empilement suivent la disposition générée ; déplacer l’hôte enfant met à jour son panneau, et la libération de la View parente libère automatiquement la fenêtre enfant. Le framework ne découvre jamais les Controllers depuis le JSON et ne résout jamais implicitement les dépendances métier.
- **Ordre des hôtes d’entrée** : l’hôte d’entrée est inséré immédiatement avant sa View dans l’ordre natif de mise à jour des enfants, afin que les hôtes sélectionnables puissent capturer les gestes de liste avant les lignes individuelles tout en conservant l’ordre visuel entre éléments de même niveau. Les autres contacts (comme le bouton de retour et les contrôles enfants natifs) traversent l’hôte d’entrée et parviennent à la View.
- **Montage direct par la View ou par le Controller** : sur une View brute, `View:prepare(logicalSize?)` recalcule la disposition et renvoie la racine, `View:mount(uiManager, logicalSize?)` prépare et enregistre une seule fois, et `View:attachTo(parent, logicalSize?)` prépare et change le parent (sans exécuter la préparation du Controller). `Controller:attachTo` et `Controller:mount` préparent le Controller une seule fois puis appellent `View:attachPreparedTo(parent)` ou `View:mountPrepared(uiManager)`, afin de préserver la géométrie issue de la préparation.
- **`Controller:prepare(logicalSize?)`** : appelle `bind` une seule fois par cycle de liaison, s’abonne aux `refreshEvents` déclarés, s’enregistre sur le canal partagé de mise à jour des ressources (créé à la première préparation ; charger un module ou créer une View ne suffit pas à s’abonner), appelle `refresh` et prépare la View. Les appels suivants répètent `refresh` et le recalcul de disposition. Omettre `logicalSize` réutilise la taille précédente du même cycle de liaison (utilisé par les Controllers de ligne pour la disposition dynamique et les actualisations de langue). La réutilisation d’une ligne ouvre un nouveau cycle de liaison.

Pour un redimensionnement piloté par le contenu, appelez [`AssetInstance:reflowControl`](<../Modules globaux et Core/Core Modules/Engine/Contrôles UI interactifs et déclaratifs.md#assetinstance>). Gardez la disposition fixe dans le JSON et réservez les Controllers à la mesure du contenu et aux changements de mode.

## Créer les fenêtres optionnelles à la première utilisation

`Internal.UIBase.LazyWindow` diffère la création des popups optionnels jusqu’au premier affichage :

- **`LazyWindow.new(factory)`** : stocke `factory` sans créer d’UI.
- **`handle:get()`** : exécute `factory` au premier appel, met la fenêtre en cache et renvoie ensuite cette même instance.
- **`handle:peek()`** : renvoie la fenêtre en cache ou `nil` sans appeler `factory`. Utilisez `peek()` pour les vérifications de visibilité, le blocage des entrées, la fermeture, les actualisations de langue et la réassociation du joueur, afin qu’une UI inutilisée ne soit jamais créée.
- **`handle:dispose()`** : libère la fenêtre créée (le cas échéant) et abandonne `factory`. La libération est définitive et ne déclenche jamais `factory`.

À l’intérieur de `factory`, chargez le module de fenêtre avec `require` (ce qui diffère aussi le chargement de ses définitions de classe), appelez `Window.new(...)`, configurez les callbacks et le focus, puis montez sur l’`UIManager` existant ; l’appelant invoque ensuite `handle:get():open(...)`. Les factories lisent le joueur, l’instance de jeu et la configuration courants au moment de l’appel. Les propriétaires peuvent précréer des groupes de focus et des voisins vides, en remplissant les contrôles avant de monter et d’activer la fenêtre.

Donnez à chaque popup indépendant — y compris les sous-fenêtres de menu — son propre handle `LazyWindow`. `Window.new(...)` et `View.new()` construisent toujours leurs arbres complets (y compris les Views enfants déclarées) ; la possession paresseuse ne fait que différer cet appel. La réouverture réutilise la fenêtre, le Controller et la View existants, avec le comportement normal d’actualisation et d’animation.

## Collections dynamiques

Utilisez les collections pour les nombres de lignes dépendant du modèle de données, et liez les enfants JSON fixes via `assets`.

- **Opérations sur les collections** : `view:createCollection(container, RowControllerClass)` (ou `self:createCollection(...)` sur un Controller) attache une `UiCollection` possédée à un Canvas ou un ListView et détache les enfants d’aperçu déclarés. `collection:add(model, logicalSize?)` sort une ligne inactive de la réserve ou en crée une, lie `model`, prépare et attache sa racine, puis renvoie le Controller. `collection.items` liste les Controllers actifs dans l’ordre d’insertion ; appelez `collection:layout()` après un lot pour mettre à jour les positions du ListView.
- **Vidage, mise en réserve et libération** : `collection:clear()` vide `items`, masque et détache les racines, efface les callbacks natifs et les animations, annule les surveillances et les abonnements, et abandonne les modèles de données et les tailles logiques en cache. Chaque collection met en réserve jusqu’à 64 arbres Controller/View/contrôle inactifs (non partagés entre conteneurs ou fenêtres) et libère les lignes excédentaires. Les appels répétés à `clear()` sont sûrs. `collection:dispose()` et la libération de la View parente libèrent définitivement les lignes actives et inactives. Ne conservez jamais de références de lignes au-delà d’un `clear()` et ne libérez jamais directement les lignes en réserve.
- **Cycle de vie du Controller de ligne** :
  - `init()` s’exécute une seule fois par instance : capturez ici les couleurs du modèle, les dimensions fixes, les références statiques et les collections possédées ; ne mettez pas en cache les objets appartenant au modèle de données.
  - `bind()` s’exécute pour chaque modèle de données lié : validez les données et enregistrez les callbacks, les surveillances et les abonnements.
  - `refresh()` doit réécrire tous les textes, personnages, couleurs, visibilités et dimensions dépendant du modèle de données, y compris le passage de rempli à vide.
  - Le code métier n’appelle que `clear`, `add` et `layout` ; `releaseForReuse()` et `reuse(model)` sont internes à la fondation.
- **Enfants imbriqués** : les Views enfants déclarées conservent leurs parents et restaurent la visibilité et l’activité de la racine avant l’actualisation. Les Controllers enfants liés perdent leur modèle de données et leurs liaisons précédents au recyclage — assignez le nouveau `model` de l’enfant et appelez `prepare()` dans le `bind()` du parent. Les collections dynamiques imbriquées se vident et se recyclent avec leur propriétaire. Les fenêtres de premier niveau conservent leur durée de vie normale et ne sont pas mises en réserve.

## Contrôles répétés depuis un modèle

Un `Engine.WrapBox` déclaré possède un modèle et instancie `count` sous-arbres natifs indépendants, sans aplatir les descendants du modèle dans les `controls` ou `assets` de la View englobante. Accédez à la racine de chaque instance via `wrapBox:get(i)`, avec une indexation à partir de 1 (les indices invalides lèvent une erreur), et vérifiez les types natifs concrets avec `Class.isInstance` avant d’affiner le type d’un `Engine.ControlBase`.

`getCount()` et `setCount(count)` mettent à jour le nombre d’instances, positif ou nul (`0` ou un modèle vide laisse le contrôle vide). Le recalcul de disposition, le redimensionnement et les changements d’espacement préservent les instances existantes ; augmenter `count` ajoute de nouvelles instances à la fin, et le diminuer ne libère que les instances supprimées en fin de liste. Chaque sous-arbre maintient un état indépendant, `WrapBox` prenant en charge les mises à jour, les entrées et la libération. N’enveloppez pas un `WrapBox` dans une `UiCollection`.

## Espaces de noms et valeurs de propriétés

Les références générées respectent les limites locales de `controls` et de `assets` enfants décrites dans [Créer une View](#créer-une-view). `Controller:requireAsset(name)` renvoie une View enfant générée, les `instance:requireControl(name)` et `instance:requireAsset(name)` natifs renvoient des objets natifs locaux, et `instance:getNodeByName(name)` recherche dans le sous-arbre et rejette les noms ambigus.

`AssetInstance:setProperty(name, propertyId, value)` et `UiController:setProperty` exigent le type runtime déclaré de la propriété ; voir [AssetInstance](<../Modules globaux et Core/Core Modules/Engine/Contrôles UI interactifs et déclaratifs.md#assetinstance>) pour les types et l’effacement des valeurs optionnelles. L’imbrication JSON ne peut pas surcharger les propriétés internes ni la hiérarchie d’une ressource enfant.

## Lecture des animations

`hasAnimation(name, target?)`, `playAnimation(name, target?, onFinished?)` et `stopAnimation(name, target?)` existent sur les instances natives, les Views générées et les Controllers, pour les animations Global ou de nœuds propres à la ressource :

- **Lecture** : l’interpolation est linéaire et applique immédiatement le temps `0`. La fin naturelle conserve l’image finale et appelle `onFinished` une seule fois.
- **Concurrence et arrêt** : les cibles indépendantes jouent en parallèle. Démarrer une nouvelle animation sur la même cible efface l’effet et le callback précédents avant de démarrer au temps `0`. `stopAnimation` n’efface que l’effet et le callback en attente de l’animation correspondante (y compris une image finale conservée). Masquer ou libérer la racine efface tous les effets actifs et les callbacks en attente.
- **Animations manquantes et imbrication** : une animation manquante journalise un avertissement avec la ressource, la cible et le nom, renvoie `false` et invoque `onFinished` de manière synchrone. Les ressources imbriquées n’exportent que les animations Global ; une animation parente de même nom ciblant ce nœud imbriqué ne surcharge que cette instance (les animations Global du parent ne déclenchent pas la surcharge, et les animations de nœuds enfants ne sont jamais exportées).

## Libération

- `View:dispose()` libère le Controller qui lui est lié, les Views imbriquées et les collections dynamiques, arrête les animations et démonte/détache la racine. Utilisez `View:own(child)` pour attacher un objet supplémentaire exposant `dispose()`.
- `window:dispose()` et `Controller:dispose()` libèrent l’arbre UI possédé, effacent les abonnements de mise à jour, les surveillances et les callbacks natifs sur les contrôles générés, et peuvent être appelés plusieurs fois sans risque. Les Controllers n’ont besoin d’un nettoyage supplémentaire que pour les ressources ou callbacks externes.
- La destruction de l’`UIManager` efface les callbacks liés à sa durée de vie (y compris sur les contrôles détachés). `removeUI` préserve les callbacks pour un `loadUI` ultérieur, et le chargement ou le changement de parent transfère la propriété — retirer une racine de l’`UIManager` ne remplace pas `dispose()`.

Une UI libérée l’est définitivement et ne doit pas être réutilisée. Le [rechargement à chaud Lua](<../Runtime Lua et modules.md#rechargement-à-chaud-de-lua>) met à jour les méthodes de Controller compatibles tout en préservant l’état de l’UI active et les abonnements ; il ne réexécute pas `bind`, ne remonte pas les contrôles et ne reconstruit pas l’arbre JSON.
