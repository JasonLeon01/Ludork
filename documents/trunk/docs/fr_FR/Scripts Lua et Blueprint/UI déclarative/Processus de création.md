# Processus de création de l’UI déclarative

L’UI déclarative génère des Views Lua typées à partir de ressources JSON, tandis que la logique métier reste dans des Controllers écrits à la main. Utilisez l’[Éditeur de ressources UI](<../../Guide de l’éditeur/Éditeur de ressources UI.md>) pour la disposition visuelle.

| Couche | Responsabilité |
|---|---|
| View JSON | Hiérarchie, noms de nœuds propres à la ressource, propriétés statiques des contrôles, Slots, chronologies d’animation et données d’aperçu réservées à la conception |
| View Lua générée | Arbre complet et typé des contrôles et des Views enfants, identité de la ressource, montage et durée de vie des objets possédés |
| Controller Lua | Accès au modèle de données, callbacks, texte localisé et formaté, actualisation de l’état et composition dynamique |
| UI de fenêtre | État de la fenêtre native et des entrées, sa View générée et son Controller privé |
| Contrôle natif | Rendu, mesure, test de clic, focus et état d’interaction primitif |
| `UIManager` | Montage et retrait des contrôles racines préparés |

> **Important :** Ne stockez jamais de fonctions de Controller, d’expressions, de gestionnaires d’événements ou d’appels `LOC(...)` dans une ressource UI. Définissez dans le JSON les positions, dimensions, espacements et styles de texte fixes ; les Controllers ne lisent les contrôles préparés que lorsque le contenu dynamique exige une mesure ou un redimensionnement.

## Organisation des fichiers

Les ressources UI se trouvent sous `Data/UI` :

```text
Data/UI/
├── Inventory.json
└── Parts/
    ├── Inventory/ItemRow.json
    └── Shared/KeyPrompt.json
```

Placez les écrans complets, les fenêtres, les HUD et les superpositions directement sous `Data/UI`. Placez les sous-parties appartenant à une seule UI sous `Parts/<Owner>` et les parties partagées réutilisables sous `Parts/Shared`. N’organisez pas les répertoires uniquement par type de contrôle.

Les Views Lua générées reflètent l’arborescence des ressources. Tout ce qui se trouve sous `Scripts/Internal/UI`, `Scripts/stub/Internal/UI` et `Scripts/stub/Internal/UIWindows` appartient au générateur — ne modifiez pas les fichiers générés à la main :

```text
Scripts/Internal/UI/
├── Inventory.lua
└── Parts/
    ├── Inventory/ItemRow.lua
    └── Shared/KeyPrompt.lua
```

- **Modules UI écrits à la main** : les fondations partagées se trouvent dans `Scripts/Internal/UIBase`. Les modules de fenêtre (comme `Scripts/Source/Windows/WindowInventory.lua`) définissent un Controller privé et exportent la classe UI via `Ui.DefineWindow`. Les Controllers de ligne et de scène indépendants vivent dans des modules `Controller.lua` dédiés (comme `Source.Windows.WindowInventory.ItemRow.Controller` et `Source.Scenes.SceneTitle.Controller`).
- **Déclarations de fenêtre** : le stub écrit à la main d’une fenêtre ne déclare que le Controller privé avec un simple `---@meta` ; le générateur en déduit la déclaration publique de la fenêtre sous `Scripts/stub/Internal/UIWindows`. Les constantes numériques qui n’utilisent pas la syntaxe décimale simple (comme `1e3` ou `0x20`) exigent une annotation explicite `---@field NAME type` sur le Controller. Voir [Déclarer les membres métier une seule fois](<Exemples de Controller.md#déclarer-les-membres-métier-une-seule-fois>).
- **Règles d’analyse du générateur** : le générateur de déclarations résout les appels de premier niveau `local Name = require(...)` à partir des littéraux de chaîne Lua entre guillemets ou entre longs crochets (en décodant les noms de modules UTF-8 valides) et attend un unique `return Ui.DefineWindow(...)` final. Les chaînes mal formées, les commentaires longs ou les littéraux numériques sont signalés en indiquant le fichier, la ligne et la colonne.

## Créer l’UI et ajouter son comportement

1. Créez la ressource JSON dans l’Éditeur de ressources UI et donnez un nom stable à chaque nœud accédé depuis Lua.
2. Activez **Exposer dans la palette** si d’autres ressources UI doivent l’imbriquer depuis la palette du projet.
3. Enregistrez la ressource et cliquez sur **Exporter** pour générer sa View, puis chargez cette View avec `require` depuis votre module de fenêtre.
4. Définissez un Controller local et renvoyez `Ui.DefineWindow(ViewClass, Controller, nativeBase?)`. Placez l’initialisation métier dans `init`, les callbacks natifs dans `bind` et les mises à jour d’état dans `watch` ou `refresh`.
5. Configurez le comportement initial de l’hôte avec `windowOptions`, liez les panneaux enfants déclarés avec `createChild` et remplissez les lignes de longueur variable avec des collections. Voir [Contrat du runtime de l’UI déclarative](<Contrat du runtime.md>) et [Exemples de Controller pour l’UI déclarative](<Exemples de Controller.md>).
6. Maintenez le stub du Controller privé et régénérez. Créez, montez et libérez la fenêtre depuis son propriétaire, en utilisant la [construction à la première utilisation](<Contrat du runtime.md#créer-les-fenêtres-optionnelles-à-la-première-utilisation>) pour les popups optionnels.

> **Remarque :** les ressources fondées sur `WindowBase` ou `WindowSelectable` imbriquent `Parts/Shared/WindowChrome` et `Parts/Shared/WindowPauseMark` sous forme de nœuds nommés `WindowChrome` et `WindowPauseMark`. Leurs Slots positionnent l’habillage au-dessus du cadre et la marque de pause sur le bord inférieur du contenu ; la base de fenêtre lie automatiquement le comportement du bouton de retour, des indications de manette et de la marque de pause.

## Régénérer après modification des ressources

Après avoir déplacé une ressource ou renommé des nœuds, mettez à jour les chemins `require` et les références de nœuds écrits à la main, puis cliquez sur **Exporter**. Pour régénérer les Views UI et les déclarations sans export complet, exécutez :

```bash
ludork-toolchain assets ui-assets generate <project-root>
```

Les actions ordinaires Enregistrer et Compiler ne régénèrent pas le code UI ; exportez avant de lancer ou d’empaqueter depuis la ligne de commande (voir [Exécuter, déboguer et empaqueter](<../../Guide de l’éditeur/Exécution, débogage et empaquetage.md>)).

La génération applique une sécurité stricte des fichiers :
- Les chemins de sortie occupés par des fichiers Lua écrits à la main ou des liens symboliques sont rejetés ; seuls les fichiers obsolètes portant le marqueur du générateur sont supprimés.
- Les Views mises à jour, les déclarations et les renommages de répertoires ne changeant que la casse sont installés en un seul lot atomique. Tout échec d’installation annule les modifications appliquées (et signale les chemins si le retour arrière lui-même échoue). Un renommage de répertoire ne changeant que la casse échoue si le répertoire contient des fichiers écrits à la main.

## Contraintes et conventions de création

- **Structure des écrans** : donnez à chaque écran visible une seule ressource de premier niveau et imbriquez les sous-panneaux propres au propriétaire depuis `Parts/<TopLevelName>/`. Les parties imbriquées exigent `palette.exposed = true` ; les auxiliaires réservés au runtime n’ont pas besoin d’être exposés.
- **Contenu dynamique et localisation** : localisez les libellés d’onglets et remplissez les collections dynamiques avant l’affichage ; les contrôles et les lignes fixes restent les instances construites à partir du JSON. Réservez le `text` JSON littéral aux symboles permanents indépendants de la langue, et utilisez les champs d’aperçu réservés à la conception pour les textes de remplacement (voir [Aperçus UI](<../../PreviewHost/Aperçus UI, acteurs, particules et sous-titres.md#aperçus-ui>)).
- **Personnages animés** : utilisez [`Engine.CharacterView`](<../Modules globaux et Core/Core Modules/Engine/Contrôles de mise en page et d’image.md#characterview>) pour les personnages et les ennemis animés image par image. Fournissez des valeurs d’aperçu par défaut dans le JSON et appelez `setCharacter` au runtime avec le visuel de l’acteur réel.
