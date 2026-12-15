# Engine : Contrôles UI interactifs et déclaratifs

Cette page documente les contrôles UI interactifs (`TextBox`, `CheckBox`, `DropBox`, `TabView`, `GamepadHintBar`, `ProgressBar`, `Slider`), la primitive graphique de secteur circulaire (`SectorShape`) et les handles d’UI déclarative instanciée (`AssetInstance`). Les tableaux de méthodes d’instance omettent le receveur implicite `self`, que les nœuds de Blueprint exposent comme première broche de cible (le propriétaire du graphe par défaut lorsqu’elle n’est pas définie) ; les constructeurs statiques (`new`) ne prennent pas de receveur.

## TextBox

**Hérite de :** `Engine.ControlBase`, `Engine.FunctionalBase`

Contrôle de saisie de texte UTF-8 sur une seule ligne, avec l’édition initialement désactivée. Un clic, un tap ou l’action Confirm active le mode édition ; le focus seul ne l’active pas.

- **Édition sur ordinateur :** prend en charge un caret clignotant, la sélection, le défilement horizontal, la navigation et la suppression par graphème, Home/End et les raccourcis du presse-papiers. Sur Windows, le jeu en mode intégré comme les fenêtres indépendantes prennent en charge la saisie de caractères et la composition IME ; la perte de la connexion du pont met fin à l’édition selon les mêmes règles de texte validé que lors d’une perte de focus.
- **Confirmation et annulation :** Enter ou `finishEdit` valide le texte modifié, tandis qu’Escape, le bouton B/Cancel d’une manette connectée ou `cancelEdit` restaure la valeur capturée au début de l’édition (aucun ne soumet le formulaire englobant). La perte de focus conserve le texte validé et rejette la composition inachevée. Masquer, désactiver, détacher ou détruire le contrôle met fin à l’édition. Un seul `TextBox` peut être en édition à la fois.
- **Mobile et HarmonyOS :** les téléphones et tablettes iOS, Android et HarmonyOS ouvrent une boîte de dialogue de saisie du système (les HarmonyOS 2-en-1 utilisent l’édition sur ordinateur). Le bouton natif Done valide le texte et Cancel restaure la valeur d’avant la boîte de dialogue ; le passage en arrière-plan ferme la session sans la rouvrir au retour.
- **Callbacks et nettoyage :** `setOnTextChanged` se déclenche sur les changements de valeur validée (y compris `setString` et l’annulation), tandis que la composition IME ne modifie pas `getString()`. Les retours à la ligne et les tabulations sont convertis en espaces et les autres caractères de contrôle sont supprimés. La validation de formulaire appartient au Controller.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `new` | `size: sf.Vector2f`, `windowSkin: sf.Image`, `textConfig: Engine.PlainTextConfig`, `text: string = ""` | `Engine.TextBox` | Statique. |
| `getString` | — | `string` | — |
| `setString` | `text: string` | — | — |
| `isEditing` | — | `bool` | — |
| `beginEdit` | — | `bool` | — |
| `finishEdit` | — | — | — |
| `cancelEdit` | — | — | — |
| `setInputDialogLabels` | `title: string`, `done: string`, `cancel: string` | — | — |
| `setOnTextChanged` | `callback: function(text: string) \| nil` | — | — |
| `setOnEditingChanged` | `callback: function(editing: bool) \| nil` | — | — |
| `getSize` | — | `sf.Vector2f` | — |
| `resize` | `size: sf.Vector2f` | — | — |
| `setWindowSkin` | `windowSkin: sf.Image` | — | — |
| `setTextConfig` | `textConfig: Engine.PlainTextConfig` | — | — |

## CheckBox

**Hérite de :** `Engine.ControlBase`, `Engine.FunctionalBase`

Contrôle de bascule à deux états, rendu avec une apparence de fenêtre et une configuration de texte brut.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getSize` | — | `sf.Vector2f` | Pure. |
| `resize` | `size: sf.Vector2f` | — | — |
| `isChecked` | — | `bool` | Pure. |
| `setChecked` | `checked: bool` | — | — |
| `toggle` | — | — | — |
| `setWindowSkin` | `windowSkin: sf.Image` | — | — |
| `setTextConfig` | `textConfig: Engine.PlainTextConfig` | — | — |
| `setOnCheckedChanged` | `callback: function` | — | — |
| `getLocalBounds` | — | `sf.FloatRect` | Pure. |
| `update` | `deltaTime: float` | — | — |
| `onConfirm` | `arguments: Engine.UiInputEventArguments` | — | — |
| `onClick` | `arguments: Engine.UiInputEventArguments` | — | — |
| `onMouseButtonDown` | `arguments: Engine.UiInputEventArguments` | `bool` | — |
| `onKeyDown` | `arguments: Engine.UiInputEventArguments` | — | — |
| `draw` | `target: sf.RenderTarget`, `states: sf.RenderStates` | — | — |

## DropBox

**Hérite de :** `Engine.ControlBase`, `Engine.FunctionalBase`

Contrôle de sélection déroulant affichant un bouton replié et une liste surgissante défilable en surcouche.

### Surcouche et mesure

- **Rendu de la surcouche :** sous un ancêtre `Canvas`, la liste surgissante déployée se dessine dans la couche de surcouche du `Canvas` ancêtre le plus externe, après le contenu ordinaire et les animations, échappant au découpage des `Canvas` imbriqués sans redimensionner ni déplacer les contrôles frères.
- **Direction et hauteur :** la hauteur visible de la liste surgissante est bornée à l’intersection du rectangle de contenu du `Canvas` racine et de l’écran de jeu. La liste s’ouvre vers le bas si la liste complète y tient, vers le haut si elle y tient à la place, ou du côté offrant le plus d’espace avec un défilement interne.
- **Limites :** `getSize()` renvoie toujours la taille de disposition repliée. `getLocalBounds()` renvoie le rectangle replié lorsque la liste est fermée, et son union avec la liste surgissante visible lorsqu’elle est déployée (une liste ouverte vers le haut peut produire un Y local négatif). Les limites absolues héritées et la zone sensible tactile par défaut suivent cette étendue.

### Défilement et sélection de la liste surgissante

Une molette de souris ordinaire fait défiler vers une cible de la hauteur d’une ligne, tandis qu’une molette précise et le glissement tactile mobile/Web appliquent directement des décalages. Le défilement ne déplace que le viewport de la liste surgissante — jamais le curseur ni la sélection validée — et relâcher un glissement ne confirme jamais un élément.

Les touches directionnelles déplacent le curseur et le font défiler jusqu’à le rendre visible. Le survol à la souris prévisualise un élément visible et un clic le confirme ; les taps mobiles et Web utilisent une confirmation en deux étapes. Tous les indices s’adressent au tableau `items` complet.

### Confirmation tactile

Sur mobile et Web, un `DropBox` déployé utilise une confirmation en deux étapes : toucher un élément qui n’est pas en surbrillance déplace la surbrillance et joue le son du curseur sans modifier `selectedIndex` ni déclencher les callbacks de sélection ; toucher l’élément en surbrillance (y compris la surbrillance initiale) le confirme. L’annulation rejette la prévisualisation et conserve `selectedIndex`.

### Callbacks de sélection

- `setOnSelectedIndexChanged(callback)` se déclenche avec le nouvel indice uniquement lorsque `setSelectedIndex` aboutit à une sélection différente ; il s’exécute avant le callback de confirmation lors d’une confirmation.
- `setOnSelectionConfirmed(callback)` se déclenche avec l’indice actuel chaque fois qu’un `DropBox` déployé et non vide confirme (même si l’indice est inchangé). La sélection par programme, le remplacement d’éléments, l’annulation et la confirmation à vide ne le déclenchent pas.
- Passez `nil` à l’un ou l’autre setter pour effacer son callback.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getSize` | — | `sf.Vector2f` | Pure. |
| `getLocalBounds` | — | `sf.FloatRect` | Pure. |
| `resize` | `size: sf.Vector2f` | — | — |
| `setWindowSkin` | `windowSkin: sf.Image`, `repeated: bool = false` | — | — |
| `setTextConfig` | `textConfig: Engine.PlainTextConfig` | — | — |
| `getItems` | — | `string[]` | Pure. |
| `setItems` | `items: string[]` | — | — |
| `getSelectedIndex` | — | `int` | Pure. |
| `setSelectedIndex` | `index: int` | — | — |
| `getSelectedItem` | — | `string` | Pure. |
| `isExpanded` | — | `bool` | Pure. |
| `setExpanded` | `expanded: bool` | — | — |
| `open` | — | — | — |
| `cancel` | — | — | — |
| `setOnSelectedIndexChanged` | `callback: function` | — | — |
| `setOnSelectionConfirmed` | `callback: function` | — | — |
| `setOnExpandedChanged` | `callback: function` | — | — |
| `setOpenSound` | `filename: string` | — | — |
| `getOpenSound` | — | `string` | Pure. |
| `setCursorSound` | `filename: string` | — | — |
| `getCursorSound` | — | `string` | Pure. |
| `setSelectSound` | `filename: string` | — | — |
| `getSelectSound` | — | `string` | Pure. |
| `setCancelSound` | `filename: string` | — | — |
| `getCancelSound` | — | `string` | Pure. |
| `update` | `deltaTime: float` | — | — |
| `onConfirm` | `arguments: Engine.UiInputEventArguments` | — | — |
| `onCancel` | `arguments: Engine.UiInputEventArguments` | — | — |
| `onClick` | `arguments: Engine.UiInputEventArguments` | — | — |
| `onMouseButtonDown` | `arguments: Engine.UiInputEventArguments` | `bool` | — |
| `onMouseMoved` | `arguments: Engine.UiInputEventArguments` | — | — |
| `onMouseWheelScrolled` | `arguments: Engine.UiInputEventArguments` | — | — |
| `onKeyDown` | `arguments: Engine.UiInputEventArguments` | — | — |
| `draw` | `target: sf.RenderTarget`, `states: sf.RenderStates` | — | — |

## TabView

**Hérite de :** `Engine.ControlBase`, `Engine.FunctionalBase`

Rangée horizontale d’onglets avec un nombre d’éléments fixe, des invites clavier/manette facultatives sur les bords et une navigation qui ne prend pas le focus.

### Sélection et navigation

- **Disposition et construction :** un `TabView` a un nombre d’éléments fixe et non nul, des indices bornés à partir de zéro et une sélection toujours visible. Des emplacements d’onglets égaux occupent le centre, avec `16` pixels logiques réservés de chaque côté pour les invites. Il ne prend jamais le focus clavier. Les ressources déclaratives établissent le nombre fixe à partir de la propriété obligatoire non vide `items: string[]` (`tabCount` n’est pas une propriété de ressource).
- **Mise à jour des éléments et de la sélection :** `setItems(items)` remplace les libellés lorsque le nombre correspond, sans modifier la sélection ni les callbacks (un nombre différent laisse le contrôle inchangé). `setOnSelectedIndexChanged(callback)` définit ou efface (`nil`) le callback. Un vrai changement via `setSelectedIndex` invoque le callback silencieusement ; `selectPrevious`, `selectNext` et les vrais changements par Q/E, LB/RB, mouvement de souris ou tap tactile jouent le son du curseur une fois puis invoquent le callback. Les sélections inchangées et aux bornes ne font ni l’un ni l’autre, et les onglets ne bouclent pas.
- **Traitement des entrées :** le contenu qui a le focus appelle `handleNavigationInput()`, qui consomme Q, E, LB et RB tant que le `TabView` est visible et actif (des entrées en double dans la même direction ne déplacent qu’une fois ; des entrées opposées s’annulent). Le mouvement de la souris sélectionne les emplacements centraux ; un clic gauche à cet endroit est consommé sans sélectionner, tandis que les clics droit/milieu et les gouttières d’invites passent au travers. Le tap tactile sélectionne ; le mouvement tactile non.

### Invites de touches

`setKeyHint(leftHint, rightHint)` accepte deux valeurs `Engine.KeyHint` avec des champs facultatifs `Keyboard` (`sf.Keyboard.Key` autre que Unknown) et `Joystick` (valeur de getter `Engine.JoystickButton`). Une invite vide efface ce côté, l’absence du champ du périphérique actuel le masque, et une entrée invalide laisse les deux invites inchangées.

```lua
tabView:setKeyHint(
    Engine.KeyHint.new({ Keyboard = sf.Keyboard.Key.Q, Joystick = Engine.JoystickButton.getLB() }),
    Engine.KeyHint.new({ Keyboard = sf.Keyboard.Key.E, Joystick = Engine.JoystickButton.getRB() })
)
```

Les invites n’apparaissent que là où un déplacement est possible : un joystick connecté affiche `Joystick`, sinon les ordinateurs, les HarmonyOS 2-en-1 et les tablettes HarmonyOS affichent `Keyboard`, tandis que les téléphones Android, iOS et HarmonyOS masquent les invites. Les invites ne remappent ni ne désactivent jamais les entrées.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getSize` | — | `sf.Vector2f` | Pure. |
| `resize` | `size: sf.Vector2f` | — | — |
| `setWindowSkin` | `windowSkin: sf.Image` | — | — |
| `setTextConfig` | `textConfig: Engine.PlainTextConfig` | — | — |
| `getItems` | — | `string[]` | Pure. |
| `setItems` | `items: string[]` | — | — |
| `setOnSelectedIndexChanged` | `callback: function \| nil` | — | — |
| `getSelectedIndex` | — | `int` | Pure. |
| `setSelectedIndex` | `index: int` | — | — |
| `getSelectedItem` | — | `string` | Pure. |
| `selectPrevious` | — | `bool` | — |
| `selectNext` | — | `bool` | — |
| `handleNavigationInput` | — | `bool` | — |
| `setCursorSound` | `filename: string` | — | — |
| `getCursorSound` | — | `string` | Pure. |
| `setKeyHint` | `leftHint: Engine.KeyHint`, `rightHint: Engine.KeyHint` | — | — |
| `getLocalBounds` | — | `sf.FloatRect` | Pure. |
| `update` | `deltaTime: float` | — | — |
| `onClick` | `arguments: Engine.UiInputEventArguments` | — | — |
| `onMouseButtonDown` | `arguments: Engine.UiInputEventArguments` | `bool` | — |
| `onMouseMoved` | `arguments: Engine.UiInputEventArguments` | — | — |
| `draw` | `target: sf.RenderTarget`, `states: sf.RenderStates` | — | — |

## GamepadHintBar

**Hérite de :** `Engine.ControlBase`, `Engine.FunctionalBase`

Affiche jusqu’à trois invites de boutons de manette centrées tant qu’une manette est connectée ; `setHints` rejette plus de trois entrées. Chaque entrée est un `Engine.GamepadHint` avec `Button` (valeur de getter `Engine.JoystickButton`), `LongPress` et `Text`. Les fenêtres par défaut la placent le long du bord inférieur via la ressource partagée `WindowChrome`, `WindowBase` liant ses callbacks.

Une invite d’appui bref dessine le glyphe de la manette active sur un cercle blanc de `16` pixels logiques, suivi de son libellé. Une invite d’appui long ajoute un secteur vert qui se remplit dans le sens horaire en une seconde, déclenchant `setOnHintTriggered` une seule fois avec l’indice à partir de zéro à une seconde (relâcher réinitialise la progression). `setHintEnabled` grise une invite, arrête sa progression et bloque son déclenchement.

### Propriétés

Aucune propriété modifiable n’est déclarée au-delà de `size` et de la configuration de texte brut.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getSize` | — | `sf.Vector2f` | Pure. |
| `resize` | `size: sf.Vector2f` | — | — |
| `setTextConfig` | `textConfig: Engine.PlainTextConfig` | — | — |
| `setHints` | `hints: Engine.GamepadHint[]` | — | — |
| `getHintCount` | — | `int` | Pure. |
| `setHintEnabled` | `index: int`, `enabled: bool` | — | — |
| `isHintEnabled` | `index: int` | `bool` | Pure. |
| `isGamepadConnected` | — | `bool` | Pure. |
| `setOnHintTriggered` | `callback: function \| nil` | — | — |
| `getLocalBounds` | — | `sf.FloatRect` | Pure. |
| `update` | `deltaTime: float` | — | — |
| `draw` | `target: sf.RenderTarget`, `states: sf.RenderStates` | — | — |

## SectorShape

**Hérite de :** `sf.Drawable`, `sf.Transformable`

Primitive graphique de base (ni un contrôle UI, ni présente dans la Palette) qui remplit un secteur circulaire dans le sens horaire à partir de midi, avec un angle borné à `0–360` degrés. Utilisée par `GamepadHintBar` et `Button` pour les indicateurs de progression d’appui long.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `new` | `radius: float = 0.0`, `fillColour: sf.Color = white` | `Engine.SectorShape` | Statique. |
| `getRadius` | — | `float` | Pure. |
| `setRadius` | `radius: float` | — | — |
| `getAngle` | — | `sf.Angle` | Pure. |
| `setAngle` | `angle: sf.Angle` | — | — |
| `getFillColour` | — | `sf.Color` | Pure. |
| `setFillColour` | `colour: sf.Color` | — | — |
| `getLocalBounds` | — | `sf.FloatRect` | Pure. |
| `getGlobalBounds` | — | `sf.FloatRect` | Pure. |

## ProgressBar

**Hérite de :** `Engine.ControlBase`

Contrôle de barre horizontale avec des couches d’arrière-plan et de remplissage distinctes, prenant en charge des couleurs unies ou des textures découpées.

- **Plage de progression :** va de `0` à `1` ; les valeurs hors plage sont bornées et les valeurs non finies deviennent `0`. L’arrière-plan couvre tout le contrôle, tandis que le remplissage révèle proportionnellement la partie gauche en découpant son image au lieu de la comprimer. L’échelle d’affichage et l’opacité de présentation s’appliquent aux deux couches.
- **Textures et teinte :** chaque couche conserve indépendamment sa `sf.Texture` ; passer `nil` efface la texture et restaure le rendu en couleur unie. Les rectangles de texture utilisent les pixels source (`nil` sélectionne l’image entière). La couleur de chaque couche multiplie sa texture (utilisez le blanc pour préserver les couleurs d’origine). Remplacer ou effacer les textures préserve la taille et la progression.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getSize` | — | `sf.Vector2f` | Pure. |
| `resize` | `size: sf.Vector2f` | — | — |
| `getProgress` | — | `float` | Pure. |
| `setProgress` | `progress: float` | — | — |
| `getBackgroundColor` | — | `sf.Color` | Pure. |
| `setBackgroundColor` | `color: sf.Color` | — | — |
| `getFillColor` | — | `sf.Color` | Pure. |
| `setFillColor` | `color: sf.Color` | — | — |
| `getBackgroundTexture` | — | `sf.Texture \| nil` | Pure. |
| `setBackgroundTexture` | `texture: sf.Texture \| nil` | — | — |
| `getFillTexture` | — | `sf.Texture \| nil` | Pure. |
| `setFillTexture` | `texture: sf.Texture \| nil` | — | — |
| `getBackgroundTextureRect` | — | `sf.IntRect \| nil` | Pure. |
| `setBackgroundTextureRect` | `rect: sf.IntRect \| nil` | — | — |
| `getFillTextureRect` | — | `sf.IntRect \| nil` | Pure. |
| `setFillTextureRect` | `rect: sf.IntRect \| nil` | — | — |
| `getLocalBounds` | — | `sf.FloatRect` | Pure. |
| `draw` | `target: sf.RenderTarget`, `states: sf.RenderStates` | — | — |

## Slider

**Hérite de :** `Engine.ControlBase`, `Engine.FunctionalBase`

Curseur de plage entière avec textures de piste et de poignée personnalisables.

### Interaction tactile

Lors de la capture tactile, un `Slider` met à jour sa valeur à partir de la coordonnée X du pointeur relative à ses limites visuelles et continue de mettre à jour et de borner jusqu’au relâchement, même en dehors de la zone sensible. `setTouchHitBounds` ne modifie que la cible tactile, pas les limites visuelles ni celles de la souris.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `setVisible` | `visible: bool` | — | — |
| `getSize` | — | `sf.Vector2f` | Pure. |
| `resize` | `size: sf.Vector2f` | — | — |
| `getValue` | — | `int` | Pure. |
| `setValue` | `value: int` | — | — |
| `setRange` | `minValue: int`, `maxValue: int` | — | — |
| `getRange` | — | `minimum: int`, `maximum: int` | Pure. |
| `setValueFromRatio` | `ratio: float` | — | — |
| `setValueFromBoundsPosition` | `bounds: sf.FloatRect`, `position: sf.Vector2f` | — | — |
| `adjust` | `delta: int` | — | — |
| `getHandlePosition` | — | `int` | Pure. |
| `setLineTexture` | `texture: sf.Texture` | — | — |
| `setHandleTexture` | `texture: sf.Texture` | — | — |
| `setOnValueChanged` | `callback: function` | — | — |
| `getLocalBounds` | — | `sf.FloatRect` | Pure. |
| `update` | `deltaTime: float` | — | — |
| `onClick` | `arguments: Engine.UiInputEventArguments` | — | — |
| `onMouseButtonDown` | `arguments: Engine.UiInputEventArguments` | `bool` | — |
| `onMouseMoved` | `arguments: Engine.UiInputEventArguments` | — | — |
| `onKeyDown` | `arguments: Engine.UiInputEventArguments` | — | — |
| `draw` | `target: sf.RenderTarget`, `states: sf.RenderStates` | — | — |

## AssetInstance

Handle natif exposé comme `.instance` sur les Views d’UI déclarative générées. `requireAsset` natif renvoie un `Engine.AssetInstance`, tandis que `UiController:requireAsset` renvoie une View enfant générée ; voir [Contrat du runtime de l’UI déclarative](<../../../UI déclarative/Contrat du runtime.md>).

- **Propriétés typées :** `setProperty` exige le type runtime déclaré de chaque propriété — par exemple, `Engine.ImageDrawAs.Image` ou `Engine.ImageDrawAs.Tile` pour `drawAs` (les chaînes JSON sont rejetées). Les modèles `WrapBox` forment des frontières d’instance distinctes ; accédez aux racines répétées via `wrapBox:get(i)` au lieu de rechercher les noms de modèles dans la ressource englobante.
- **Reflow ciblé :** `reflowControl(localName, logicalSize)` applique une taille `sf.Vector2u` positive à un contrôle système local nommé et dispose ses descendants déclarés en conservant sa position. Il ne franchit pas les frontières de ressources imbriquées (appelez plutôt `reflowControl` sur l’instance enfant), et le remplacement persiste jusqu’à ce qu’un reflow parent réapplique le Slot déclaré.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getRoot` | — | `Engine.ControlBase` | Pure. |
| `requireControl` | `localName: string` | `Engine.ControlBase` | Pure. |
| `getNodeByName` | `name: string` | `Engine.ControlBase` | Pure. |
| `requireAsset` | `localName: string` | `Engine.AssetInstance` | Pure. |
| `setProperty` | `localName: string`, `propertyId: string`, `value: Union[nil, bool, int, float, string, sf.Vector2f, sf.Vector2u, sf.IntRect, sf.Color, Engine.ImageDrawAs, string[], Engine.SurfaceProperties, Dict[string, any]]` | — | — |
| `setText` | `localName: string`, `text: string` | — | — |
| `reflow` | `logicalSize: sf.Vector2u = nil` | — | — |
| `reflowControl` | `localName: string`, `logicalSize: sf.Vector2u` | — | — |
| `hasAnimation` | `name: string`, `target: string = nil` | `bool` | Pure. |
| `playAnimation` | `name: string`, `target: string = nil`, `onFinished: function = nil` | `bool` | — |
| `stopAnimation` | `name: string`, `target: string = nil` | — | — |