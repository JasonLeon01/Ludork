# GlobalCore : Caméra et focus

Cette page documente `Camera`, les notifications d’astuce flottantes (`CommonTipController`) et la navigation du focus UI au clavier et à la manette (`FocusNeighbor`, `FocusGroup`, `FocusManager`). Les tables de méthodes d’instance omettent le receveur implicite `self`, exposé comme première broche cible Blueprint.

## Camera

Contrôle la transformation de la vue de la carte, le viewport, l’attachement à un acteur, la carte liée et la texture de rendu hors écran.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `setViewport` | `inViewport: sf.FloatRect` | — | Exécution (`default`). |
| `getView` | — | `view: sf.View` | Pure. |
| `getViewPosition` | — | `position: sf.Vector2f` | Pure. |
| `setViewPosition` | `inPosition: sf.Vector2f` | — | Exécution (`default`). |
| `getViewSize` | — | `size: sf.Vector2f` | Pure. |
| `setViewSize` | `inSize: sf.Vector2f` | — | Exécution (`default`). |
| `getViewRotation` | — | `rotation: sf.Angle` | Pure. |
| `setViewRotation` | `inRotation: sf.Angle` | — | Exécution (`default`). |
| `moveView` | `delta: sf.Vector2f` | — | Exécution (`default`). |
| `rotateView` | `delta: sf.Angle` | — | Exécution (`default`). |
| `resumeViewport` | — | — | Exécution (`default`). |
| `getPosition` | — | `position: sf.Vector2f` | Pure. |
| `setPosition` | `inPosition: sf.Vector2f` | — | Exécution (`default`). |
| `move` | `delta: sf.Vector2f` | — | Exécution (`default`). |
| `getRotation` | — | `rotation: sf.Angle` | Pure. |
| `setRotation` | `inRotation: sf.Angle` | — | Exécution (`default`). |
| `rotate` | `delta: sf.Angle` | — | Exécution (`default`). |
| `getScale` | — | `scale: sf.Vector2f` | Pure. |
| `setScale` | `factors: sf.Vector2f` | — | Exécution (`default`). |
| `scale` | `delta: sf.Vector2f` | — | Exécution (`default`). |
| `getParent` | — | `parent: Engine.Actor` | Pure. |
| `setParent` | `actor: Engine.Actor` | — | Exécution (`default`). |
| `setMap` | `map: GlobalCore.GameMapBase` | — | Exécution (`default`). |
| `getMap` | — | `map: GlobalCore.GameMapBase` | Pure. |
| `mapPixelToCoords` | `point: sf.Vector2i` | `sf.Vector2f` | — |
| `mapCoordsToPixel` | `point: sf.Vector2f` | `sf.Vector2i` | — |
| `getRenderTexture` | — | `renderTexture: sf.RenderTexture` | Pure. |
| `getTexture` | — | `sf.Texture` | Lua et C++ uniquement. Texture de couleur de la caméra. |
| `getImage` | — | `sf.Image` | Lua et C++ uniquement. Copie de l’image de la caméra. |

`Graphics.draw(camera)` applique la [distorsion des particules](<../../../../Guide de l’éditeur/Particules communes.md#distorsion>) lors du dessin de la caméra sur le canevas principal. Si vous fournissez un shader personnalisé, la caméra applique d’abord la distorsion et transmet le résultat au shader. `getTexture()`, `getImage()` et `getRenderTexture()` donnent tous accès à l’image d’origine avant ces deux traitements.

## CommonTipController

Gère les bandeaux de texte d’astuce transitoires affichés à l’écran.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `addTip` | `text: string` | — | — |
| `onTick` | `deltaTime: float` | — | — |

## FocusNeighbor

Décrit une arête de navigation directionnelle d’un `FocusGroup` vers un groupe voisin.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `group` | `GlobalCore.FocusGroup` | — | Référence non propriétaire. |
| `transition` | `string` | — | — |

> **Remarque :** `group` est non propriétaire : `FocusManager` ou l’appelant doit donc conserver le groupe cible. Si la cible est détruite, `group` se lit comme `nil` et l’arête est ignorée. Des voisins réciproques ne prolongent pas mutuellement leur durée de vie.

## FocusGroup

Regroupe les contrôles `Engine.FunctionalBase` pouvant recevoir le focus et définit les transitions directionnelles entre groupes voisins.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `name` | `string` | — | — |
| `activeOwner` | `Engine.FunctionalBase` | — | — |

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `addItem` | `item: Engine.FunctionalBase` | — | — |
| `removeItem` | `item: Engine.FunctionalBase` | — | — |
| `getItems` | — | `Engine.FunctionalBase[]` | — |
| `setNeighbor` | `direction: string`, `neighbor: GlobalCore.FocusGroup`, `transition: string = "directional"` | — | — |
| `getNeighbor` | `direction: string` | `GlobalCore.FocusNeighbor` | — |
| `canEnter` | — | `bool` | — |
| `findInitialFocus` | — | `Engine.FunctionalBase` | — |
| `rememberFocus` | `element: Engine.FunctionalBase` | — | — |
| `moveWithin` | `current: Engine.FunctionalBase`, `direction: string` | `Engine.FunctionalBase` | — |

## FocusManager

Coordonne le focus clavier et manette actif parmi les éléments UI enregistrés et les instances `FocusGroup`.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `setNavigationEnabled` | `enabled: bool` | — | — |
| `getNavigationEnabled` | — | `bool` | — |
| `isRoutingKeyboard` | — | `bool` | — |
| `registerElement` | `element: Engine.FunctionalBase` | — | — |
| `unregisterElement` | `element: Engine.FunctionalBase` | — | — |
| `registerFocusGroup` | `group: GlobalCore.FocusGroup` | — | — |
| `unregisterFocusGroup` | `group: GlobalCore.FocusGroup` | — | — |
| `getFocus` | — | `Engine.FunctionalBase` | — |
| `setFocus` | `element: Engine.FunctionalBase` | `bool` | — |
| `clearFocus` | — | — | — |
| `prepareFrame` | — | — | — |
| `shouldDispatchKeyboardTo` | `element: Engine.FunctionalBase` | `bool` | — |
| `isFocused` | `element: Engine.FunctionalBase` | `bool` | — |
| `isCursorFocusOwner` | `element: Engine.FunctionalBase` | `bool` | — |
| `requestDirectionalMove` | `element: Engine.FunctionalBase`, `direction: string` | `bool` | — |
| `moveFocus` | `direction: string`, `source: Engine.FunctionalBase = nil` | `bool` | — |
| `activateGroup` | `group: GlobalCore.FocusGroup` | `bool` | — |