# Contrôles UI de la palette

Parcourez tous les contrôles intégrés de la palette de l’éditeur de ressources UI, avec leurs règles d’enfants et de Slots, leurs propriétés sérialisées et leur référence d’API d’exécution.

## Comment lire cette page

Les entrées sont regroupées par catégorie de la palette et portent pour titre le `controlId` exact écrit dans le JSON de la ressource UI. Les tableaux indiquent la politique d’enfants, le type de Slot et les clés de propriétés sérialisées propres à chaque contrôle (le panneau Détails affiche des libellés en anglais britannique tels que **Colour**, **Fill Colour**, **Outline Colour**, **Glow Colour** et **Background Colour**).

### Enfants et Slots

`childPolicy` et `slotType` déterminent les enfants qu’un conteneur accepte et leur positionnement :

| `childPolicy` | `slotType` | Contrôles | Disposition des enfants |
|---|---|---|---|
| `multiple` | `canvas` | `Canvas` | Ancres, décalages, alignement, taille automatique et ordre Z |
| `multiple` | `list` | `ListView`, `ScrollBox` | Placement en liste géré par le parent |
| `single` | `list` | `WrapBox` | Placement en liste pour un unique enfant modèle |
| `none` | — | Les 19 autres contrôles | N’accepte aucun enfant |

Les Slots Canvas positionnent les limites locales d’un enfant ; les Slots List refusent les champs de Slot Canvas. Voir [Slots et clés de ressources](<../Scripts Lua et Blueprint/UI déclarative/Schéma des ressources et registre des contrôles.md#slots-et-clés-de-ressources>).

### Propriétés communes à tous les contrôles

Les 23 contrôles intégrés partagent `visible`, `rotation`, `scale` et `origin`, omis des tableaux ci-dessous. Six contrôles portant du texte (`PlainText`, `RichText`, `FunctionalPlainText`, `FunctionalRichText`, `TextBox` et `DropBox`) enregistrent aussi un `previewText` réservé à l’éditeur dans `editor`, pour que les mises en page restent lisibles dans le Concepteur avant qu’un Controller n’affecte le texte d’exécution.

### Le groupe de style de texte intégré

Sept contrôles (`CheckBox`, `DropBox`, `FunctionalPlainText`, `GamepadHintBar`, `PlainText`, `TabView` et `TextBox`) partagent les mêmes propriétés de style de texte intégrées : `textConfig`, `font`, `characterSize`, `bold`, `italic`, `underlined`, `strikeThrough`, `slantAngle`, `fillColor`, `letterSpacing`, `lineSpacing`, `lineAlignment`, `outlineColor`, `outlineThickness`, les quatre champs `glow*` et les trois champs `gradient*`.

Les tableaux abrègent ce groupe en *style de texte*. Lorsque `textConfig` n’est pas vide, les champs intégrés sont désactivés dans l’éditeur et ignorés à l’exécution au profit du TextConfig.

`RichText` et `FunctionalRichText` n’acceptent que `textConfig` et stylent les balises nommées via ce TextConfig.

### Contrôles système et ressources du projet

Les 23 contrôles ci-dessous sont intégrés au moteur. Les ressources UI du projet avec **Exposer dans la palette** activé (`palette.exposed = true`) apparaissent aussi dans la palette comme unités réutilisables ; modifiez leur contenu interne dans la ressource source.

## Contrôles Layout

Les contrôles Layout organisent les nœuds enfants et sont les seuls contrôles à accepter des enfants.

### Engine.Canvas

Conteneur à positionnement libre et racine standard d’un nouvel écran. Les enfants se positionnent via des Slots Canvas plutôt que de s’agencer automatiquement.

| Catégorie | Enfants | Slot | Propriétés clés |
|---|---|---|---|
| Layout | nombre quelconque | `canvas` | `size` |

Définit l’espace de coordonnées et l’ordre de dessin de son contenu. API : [Canvas](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Valeurs du runtime et contrôles fonctionnels.md#canvas>).

### Engine.ListView

Conteneur grille/liste à plusieurs enfants, qui dispose les enfants en lignes et colonnes et ne dessine que les entrées visibles.

| Catégorie | Enfants | Slot | Propriétés clés |
|---|---|---|---|
| Layout | nombre quelconque | `list` | `size`, `columns`, `defaultItemHeight`, `fixItemHeight`, `childScrollingEnabled` |

Valeurs par défaut : `columns = 1`, `defaultItemHeight = 32`, `childScrollingEnabled = false` (activez-le dans le panneau Détails pour faire défiler les enfants larges à l’intérieur des colonnes). `fixItemHeight` impose une hauteur de ligne uniforme. API : [ListView](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Contrôles de mise en page et d’image.md#listview>).

### Engine.ScrollBox

Zone d’affichage défilante et découpée, dont le contrôle natif gère le défilement, le découpage et les indicateurs de débordement de l’apparence de fenêtre.

| Catégorie | Enfants | Slot | Propriétés clés |
|---|---|---|---|
| Layout | nombre quelconque | `list` | `size`, `windowSkin` |

Un `windowSkin` vide charge l’apparence de fenêtre système actuelle. API : [ScrollBox](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Contrôles de mise en page et d’image.md#scrollbox>).

### Engine.WrapBox

Répète un modèle d’enfant à espacement régulier — idéal pour les icônes d’état, les grilles et les fonds de cellule.

| Catégorie | Enfants | Slot | Propriétés clés |
|---|---|---|---|
| Layout | un modèle | `list` | `size`, `count`, `spacing` |

Les éléments s’agencent de gauche à droite et reviennent à la ligne à la largeur disponible. Voir [Éditeur de ressources UI](<Éditeur de ressources UI.md>) pour la modification des modèles et [WrapBox](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Contrôles de mise en page et d’image.md#wrapbox>) pour l’accès à l’exécution.

## Contrôles Visual

Les contrôles Visual affichent du contenu sans accepter le focus ni les entrées.

### Engine.CharacterView

Affiche des feuilles de sprites de personnage ou d’ennemi animées image par image, dans des limites fixes.

| Catégorie | Enfants | Slot | Propriétés clés |
|---|---|---|---|
| Visual | aucun | — | `size`, `texture`, `textureRect`, `characterScale`, `animatable`, `switchInterval`, `surfaceProperties`, `material`, `materialParameters`, `colour` |

`textureRect` choisit l’image initiale, `characterScale` la met à l’échelle, et `animatable` associé à un `switchInterval` positif fait défiler en boucle des images horizontales de largeur égale.

Développez **Propriétés de surface** pour régler `surfaceProperties` même lorsque `material` est vide ; choisir une autre ressource `Data/Materials/...json` efface les `materialParameters` de l’ancien graphe tout en conservant ces réglages. API : [CharacterView](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Contrôles de mise en page et d’image.md#characterview>).

### Engine.EmitterView

Affiche un émetteur de particules GPU dans une disposition UI, en découpant les sprites comme les rubans selon le parent. Les événements sonores se jouent sans spatialisation, et les contrôles UI ignorent la [distorsion](<Particules communes.md#distorsion>) ; choisissez donc une piste affichant des couleurs visibles.

| Catégorie | Enfants | Slot | Propriétés clés |
|---|---|---|---|
| Visual | aucun | — | `particle`, `size`, `anchor`, `autoPlay` |

`particle` est une clé sans extension sous `Data/Particles`. Voir [Particules communes](<Particules communes.md>) pour la création et [EmitterView](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Temps, rendu et particules.md#emitterview>) pour la lecture à l’exécution.

### Engine.Image

Image fixe affichée étirée ou en mosaïque.

| Catégorie | Enfants | Slot | Propriétés clés |
|---|---|---|---|
| Visual | aucun | — | `drawAs`, `texture`, `textureRect`, `colour` |

Réglez **Draw As** dans le panneau Détails sur **Image** (étirement) ou **Tile** (répétition de `textureRect` sur toute la zone de disposition, en découpant le dernier motif partiel) ; l’échelle UI globale s’applique au résultat combiné. API : [Image](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Contrôles de mise en page et d’image.md#image>).

### Engine.ProgressBar

Couche d’arrière-plan associée à un remplissage révélé de gauche à droite.

| Catégorie | Enfants | Slot | Propriétés clés |
|---|---|---|---|
| Visual | aucun | — | `size`, `progress`, `backgroundTexture`, `fillTexture`, `backgroundTextureRect`, `fillTextureRect`, `backgroundColor`, `fillColor` |

`progress` est borné à `[0, 1]` (les valeurs non finies deviennent `0`) et découpe le remplissage au lieu de l’écraser. Des textures vides dessinent des couches de couleur unie ; les valeurs non vides utilisent des chemins canoniques `/Game/Assets/...`. Chaque couleur teinte sa couche (`[255, 255, 255, 255]` laisse les textures sans teinte). API : [ProgressBar](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Contrôles UI interactifs et déclaratifs.md#progressbar>).

### Engine.Rect

Rectangle habillé dessiné à partir d’une apparence de fenêtre, pour les panneaux, les cadres et les surbrillances de sélection.

| Catégorie | Enfants | Slot | Propriétés clés |
|---|---|---|---|
| Visual | aucun | — | `size`, `windowSkin`, `opacityCurve` |

`opacityCurve` est une clé de courbe scalaire sans extension, relative à `Data/Curves`. API : [Rect](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Contrôles de mise en page et d’image.md#rect>).

### Engine.SolidRect

Rectangle de couleur unie avec un contour facultatif.

| Catégorie | Enfants | Slot | Propriétés clés |
|---|---|---|---|
| Visual | aucun | — | `size`, `fillColor`, `outlineColor`, `outlineThickness` |

Par défaut, `outlineThickness = 0` et `outlineColor` transparent : seul un remplissage uni est dessiné tant que le contour n’est pas configuré. API : [SolidRect](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Contrôles de mise en page et d’image.md#solidrect>).

### Engine.Window

Cadre de fenêtre habillé, découpé en 9 parties — l’arrière-plan standard des boîtes de dialogue, des menus et des boîtes de messages.

| Catégorie | Enfants | Slot | Propriétés clés |
|---|---|---|---|
| Visual | aucun | — | `size`, `windowSkin`, `repeated`, `colour` |

`repeated` met l’arrière-plan en mosaïque (`true`) ou l’étire (`false`), tandis que les bords sont toujours en mosaïque entre les coins. `colour` vaut par défaut `[255, 255, 255, 255]` ; abaissez son alpha pour un cadre translucide. API : [Window](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Texte et fenêtres.md#window>).

## Contrôles Input

Les contrôles Input dérivent de `FunctionalBase` et ne répondent au focus et aux entrées du joueur que lorsque le contrôle et tous ses ancêtres `FunctionalBase` sont actifs et que tous ses ancêtres `ControlBase` sont visibles.

### Engine.Button

Bouton cliquable avec teintes de survol/d’appui et liaison facultative à une invite de manette.

| Catégorie | Enfants | Slot | Propriétés clés |
|---|---|---|---|
| Input | aucun | — | `texture`, `textureRect`, `colour`, `hoverColour`, `pressedColour`, `gamepadButton`, `gamepadLongPress` |

Une `texture` vide se rabat sur l’image du Rect de sélection de l’apparence de fenêtre active ; les arrière-plans restent visibles quel que soit le périphérique d’entrée. Les boutons n’acceptent aucun enfant — placez les libellés dans des contrôles de texte séparés.

Lorsque `Engine.Input.getInputHintDevice()` sélectionne Gamepad, le glyphe `gamepadButton` lié (nom logique tel que `"X"`, par défaut `""` ; `gamepadLongPress` vaut `false` par défaut) s’affiche sans modifier la taille, les limites, la zone sensible ni les contrôles de texte frères. API : [Button](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Valeurs du runtime et contrôles fonctionnels.md#button>).

### Engine.CheckBox

Bascule à deux états qui affiche son propre libellé et notifie les changements d’état.

| Catégorie | Enfants | Slot | Propriétés clés |
|---|---|---|---|
| Input | aucun | — | `size`, `checked`, `windowSkin`, *style de texte* |

Appelez `toggle()` depuis le code et liez `setOnCheckedChanged` pour recevoir les mises à jour. API : [CheckBox](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Contrôles UI interactifs et déclaratifs.md#checkbox>).

### Engine.DropBox

Sélecteur à choix unique replié, qui se déploie en liste surgissante.

| Catégorie | Enfants | Slot | Propriétés clés |
|---|---|---|---|
| Input | aucun | — | `size`, `windowSkin`, *style de texte* |

Remplissez les choix à l’exécution depuis le Controller via `setItems` (les options ne sont pas sérialisées dans la ressource). API : [DropBox](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Contrôles UI interactifs et déclaratifs.md#dropbox>).

### Engine.FunctionalImage

`Image` focalisable et cliquable, et classe de base de `CharacterView`.

| Catégorie | Enfants | Slot | Propriétés clés |
|---|---|---|---|
| Input | aucun | — | `drawAs`, `texture`, `textureRect`, `colour` |

Partage la sérialisation et le comportement `drawAs` de `Image` ; utilisez `Engine.Image` lorsque les entrées de clic/focus ne sont pas nécessaires. API : [FunctionalImage](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Valeurs du runtime et contrôles fonctionnels.md#functionalimage>).

### Engine.FunctionalPlainText

`PlainText` focalisable et cliquable.

| Catégorie | Enfants | Slot | Propriétés clés |
|---|---|---|---|
| Input | aucun | — | `text`, `colour`, *style de texte* |

API : [FunctionalPlainText](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Valeurs du runtime et contrôles fonctionnels.md#functionalplaintext>).

### Engine.FunctionalRichText

`RichText` focalisable et cliquable.

| Catégorie | Enfants | Slot | Propriétés clés |
|---|---|---|---|
| Input | aucun | — | `textConfig`, `text`, `colour` |

API : [FunctionalRichText](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Valeurs du runtime et contrôles fonctionnels.md#functionalrichtext>).

### Engine.GamepadHintBar

Affiche jusqu’à trois entrées `Engine.GamepadHint` centrées, fournies par le Controller lorsqu’une manette est connectée.

| Catégorie | Enfants | Slot | Propriétés clés |
|---|---|---|---|
| Input | aucun | — | `size`, *style de texte* |

API : [GamepadHintBar](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Contrôles UI interactifs et déclaratifs.md#gamepadhintbar>).

### Engine.Slider

Curseur de plage entière déplaçable, prenant en charge la modification au pointeur, au clavier et au toucher.

| Catégorie | Enfants | Slot | Propriétés clés |
|---|---|---|---|
| Input | aucun | — | `size`, `minValue`, `maxValue`, `value`, `lineTexture`, `handleTexture` |

Valeurs par défaut : `minValue = 0`, `maxValue = 100`, `lineTexture = "/Game/Assets/System/SliderLine.png"`, `handleTexture = "/Game/Assets/System/SliderHandle.png"`. Liez `setOnValueChanged` pour recevoir les mises à jour. API : [Slider](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Contrôles UI interactifs et déclaratifs.md#slider>).

### Engine.TabView

Rangée horizontale d’onglets sélectionnables.

| Catégorie | Enfants | Slot | Propriétés clés |
|---|---|---|---|
| Input | aucun | — | `size`, `windowSkin`, `items`, *style de texte* |

`items` est un `string[]` non vide, défini uniquement à la construction ; le Controller fournit les libellés localisés et les gestionnaires de sélection avant la première image visible. `selectedIndex` et les tables d’invites de touches n’existent qu’à l’exécution, et `tabCount` n’est pas une propriété de ressource.

Voir [Contrat de sérialisation des contrôles](<../Scripts Lua et Blueprint/UI déclarative/Schéma des ressources et registre des contrôles.md#contrat-de-sérialisation-des-contrôles>) et [TabView](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Contrôles UI interactifs et déclaratifs.md#tabview>).

### Engine.TextBox

Saisie de texte modifiable, à un seul champ.

| Catégorie | Enfants | Slot | Propriétés clés |
|---|---|---|---|
| Input | aucun | — | `size`, `windowSkin`, `text`, *style de texte* |

`text` définit la valeur initiale à l’exécution ; `previewText` n’apparaît que dans le Concepteur. API : [TextBox](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Contrôles UI interactifs et déclaratifs.md#textbox>).

## Contrôles Text

Les contrôles Text affichent du texte sans accepter le focus ni les entrées (utilisez les variantes Functional lorsque le texte doit être interactif).

### Engine.PlainText

Texte statique stylé directement sur le nœud ou via un TextConfig.

| Catégorie | Enfants | Slot | Propriétés clés |
|---|---|---|---|
| Text | aucun | — | `text`, `colour`, *style de texte* |

API : [PlainText](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Texte et fenêtres.md#plaintext>).

### Engine.RichText

Texte statique utilisant des balises de texte enrichi nommées, résolues via un TextConfig.

| Catégorie | Enfants | Slot | Propriétés clés |
|---|---|---|---|
| Text | aucun | — | `textConfig`, `text`, `colour` |

API : [RichText](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Texte et fenêtres.md#richtext>).

## Types réservés à l’exécution

`Engine.SectorShape` et `Engine.AssetInstance` ne sont disponibles que dans le code et n’apparaissent pas comme entrées intégrées de la palette (voir [Contrôles UI interactifs et déclaratifs](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Contrôles UI interactifs et déclaratifs.md>)). Les ressources UI du projet exposées apparaissent dans la palette sous leur propre nom, et leurs Views générées exposent la ressource d’exécution sous-jacente sur `.instance`.
