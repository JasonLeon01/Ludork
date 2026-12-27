# Engine : Valeurs du runtime et contrôles fonctionnels

Cette page documente les valeurs dynamiques du runtime (`RuntimeValue`), les classes de base de l’UI (`ControlBase`, `FocusableMixin`, `FunctionalBase`), les canevas de composition racines (`Canvas`), les boutons interactifs (`Button`) et les variantes de contrôles fonctionnels (`FunctionalImage`, `FunctionalPlainText`, `FunctionalRichText`). Les tableaux de méthodes d’instance omettent le receveur implicite `self`, exposé comme première broche cible Blueprint ; les méthodes statiques ne prennent pas de receveur.

## RuntimeValue

Enregistré sous `Engine` pour les valeurs natives et Lua dynamiques ; les valeurs Lua `any` conservent leurs représentations ordinaires. Pour les règles de propriété et de conversion en C++, voir [En-têtes Core et frontière du runtime](<../../../../Développement C++ natif/Compilation et organisation des modules.md#en-têtes-core-et-frontière-runtime>).

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `isNil` | — | `bool` | Pure. |
| `typeName` | — | `string` | Pure. |

## Button

**Hérite de :** `Engine.Image`, `Engine.FunctionalBase`

Bouton image interactif prenant en charge les états de couleur de survol/d’appui et des invites de raccourci manette facultatives.

- **Arrière-plan :** un `Button` déclaratif avec une `texture` vide dessine l’image du rectangle de sélection de l’apparence de fenêtre actuelle. L’arrière-plan par défaut comme les textures personnalisées restent visibles sur tous les périphériques d’entrée, sans modifier la taille, les limites globales, la zone sensible ni les contrôles de texte séparés.
- **Liaison manette :** `gamepadButton` (nom logique tel que `"X"`, par défaut `""` pour aucune liaison) et `gamepadLongPress` (par défaut `false`) lient un déclencheur de manette. En Lua, appelez `button:setGamepadButton(Engine.JoystickButton.getX())` (ou `nil` pour effacer) et `button:setGamepadLongPress(true)`.
- **Visuel d’invite manette :** tant que `Engine.Input.getInputHintDevice()` vaut `Engine.InputHintDevice.Gamepad`, la touche liée s’affiche sous forme d’un cercle de `16` pixels logiques centré verticalement sur le bord droit intérieur du bouton (insensible à l’étirement de l’arrière-plan), partageant le cercle blanc, le glyphe noir et le remplissage vert dans le sens horaire de l’appui long avec [`GamepadHintBar`](<Contrôles UI interactifs et déclaratifs.md#gamepadhintbar>). L’invite d’un bouton désactivé se dessine en gris.
- **Déclenchement à la manette :** un appui court déclenche `onConfirm` / `addConfirmCallback` une fois ; un appui long déclenche une fois au bout d’une seconde et exige un relâchement avant de pouvoir déclencher à nouveau. Le bouton n’a pas besoin du focus, mais lui-même et sa fenêtre propriétaire doivent être visibles et interactifs (masquer ou désactiver le bouton, désactiver la fenêtre ou déconnecter la manette efface la progression).

### Propriétés

Les propriétés déclaratives incluent `gamepadButton` (par défaut `""`) et `gamepadLongPress` (par défaut `false`), aux côtés des réglages standard de texture et de couleur.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `setVisible` | `visible: bool` | — | — |
| `setColour` | `colour: sf.Color` | — | — |
| `getColour` | — | `sf.Color` | Pure. |
| `setHoverColour` | `colour: sf.Color` | — | — |
| `getHoverColour` | — | `sf.Color` | Pure. |
| `setPressedColour` | `colour: sf.Color` | — | — |
| `getPressedColour` | — | `sf.Color` | Pure. |
| `setGamepadButton` | `button: Engine.InputNamedValue \| nil` | — | — |
| `getGamepadButton` | — | `Engine.InputNamedValue \| nil` | Pure. |
| `setGamepadLongPress` | `longPress: bool` | — | — |
| `getGamepadLongPress` | — | `bool` | Pure. |

## Canvas

**Hérite de :** `Engine.SpriteBase`, `Engine.FunctionalBase`

Surface de composition UI hors écran possédant un arbre d’enfants ordonné en Z, des animations, des transformations de vue et un système de particules CPU facultatif.

Lorsque l’échelle d’affichage change, la vue par défaut s’adapte aux nouvelles dimensions du canevas en pixels. Les contrôles imbriqués restent ainsi alignés. Si vous avez modifié le centre ou la taille de la vue avec `setView`, le canevas conserve ces deux valeurs en coordonnées logiques.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getOrigin` | — | `sf.Vector2f` | Pure. |
| `setOrigin` | `origin: sf.Vector2f` | — | — |
| `getSize` | — | `sf.Vector2u` | Pure. |
| `resize` | `size: sf.Vector2u` | — | — |
| `getNoTranslationRect` | — | `sf.IntRect` | Pure. |
| `getContentRect` | — | `sf.IntRect` | Pure. |
| `getView` | — | `sf.View` | Pure. |
| `getDefaultView` | — | `sf.View` | Pure. |
| `setView` | `view: sf.View` | — | — |
| `getChildren` | — | `Engine.ControlBase[]` | Pure. |
| `addChild` | `child: Engine.ControlBase` | — | — |
| `insertChildBefore` | `child: Engine.ControlBase`, `before: Engine.ControlBase` | — | — |
| `removeChild` | `child: Engine.ControlBase` | — | — |
| `addAnim` | `animation: Engine.AnimSprite` | — | — |
| `removeAnim` | `animation: Engine.AnimSprite` | — | — |
| `clearAnims` | — | — | — |
| `getAnims` | — | `Engine.AnimSprite[]` | Pure. |
| `getParticleSystem` | — | `Engine.ParticleSystem` | — |
| `setZOrder` | `zOrder: int` | — | — |
| `getZOrder` | — | `int` | Pure. |
| `update` | `deltaTime: float` | — | — |
| `render` | — | — | — |
| `lateUpdate` | `deltaTime: float` | — | — |
| `fixedUpdate` | `fixedDelta: float` | — | — |

`insertChildBefore(child, before)` insère `child` immédiatement avant un frère existant dans l’ordre de mise à jour, sans détacher ni réinitialiser les frères (un enfant `nil` ou une ancre manquante est rejeté ; l’empilement visuel suit l’ordre Z de chaque enfant).

### Particules CPU dans un Canvas

- **Propriété et mises à jour :** `getParticleSystem()` crée à la demande et renvoie le `ParticleSystem` CPU indépendant du Canvas. `Canvas` pilote automatiquement ses phases de tick, de late-tick et de fixed-tick (ne le cadencez pas à nouveau depuis Lua) ; les arbres de Canvas masqués ou démontés se mettent en pause selon le cycle de vie UI normal.
- **Rendu et coordonnées :** les particules se dessinent après les enfants ordinaires et les animations, et avant les surcouches, dans les coordonnées logiques et le découpage du Canvas. Créez les `TextParticle` avec `logicalCoordinates = true`. La composition du Canvas applique une seule fois l’échelle d’affichage, les transformations, la couleur et le fondu (ne copiez pas le fondu de fenêtre sur les particules) ; la configuration du texte reste indépendante des modifications de transformation et de couleur des particules.
- **Nettoyage :** appelez `clear()` à la fermeture ou à la réinitialisation d’un propriétaire d’effet (le système reste réutilisable, et la destruction du Canvas le vide même si une autre référence le maintient en vie). `ScrollBox` hérite de cette intégration ; `Engine.Window` est un visuel d’apparence, pas un hôte de Canvas.

## ControlBase

Classe de base racine de tous les contrôles UI, fournissant la visibilité, la hiérarchie, les limites, les transformations et le dessin.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getVisible` | — | `bool` | Pure. |
| `setVisible` | `visible: bool` | — | — |
| `getName` | — | `string` | Pure. |
| `setName` | `name: string` | — | — |
| `getParent` | — | `Engine.ControlBase` | Pure. |
| `setParent` | `parent: Engine.ControlBase` | — | — |
| `getChildren` | — | `Engine.ControlBase[]` | Pure. |
| `getSize` | — | `sf.Vector2f` | Pure. |
| `getLocalBounds` | — | `sf.FloatRect` | Pure. |
| `getAbsoluteBounds` | — | `sf.FloatRect` | Pure. |
| `localToScreenRect` | `bounds: sf.FloatRect` | `sf.FloatRect` | Lua uniquement. Transforme un rectangle de mise en page local en ses limites alignées sur les axes en coordonnées d’écran, en tenant compte de l’échelle d’affichage, des transformations de présentation et du défilement des ancêtres. |
| `getRenderStates` | — | `sf.RenderStates` | Pure. |
| `setPosition` | `position: sf.Vector2f` | — | — |
| `getPosition` | — | `sf.Vector2f` | Pure. |
| `move` | `offset: sf.Vector2f` | — | — |
| `getRotation` | — | `sf.Angle` | Pure. |
| `setRotation` | `angle: sf.Angle` | — | — |
| `rotate` | `angle: sf.Angle` | — | — |
| `getScale` | — | `sf.Vector2f` | Pure. |
| `setScale` | `scale: sf.Vector2f` | — | — |
| `scale` | `factor: sf.Vector2f` | — | — |
| `getOrigin` | — | `sf.Vector2f` | Pure. |
| `setOrigin` | `origin: sf.Vector2f` | — | — |
| `getTransform` | — | `sf.Transform` | Pure. |
| `getInverseTransform` | — | `sf.Transform` | Pure. |
| `draw` | `target: sf.RenderTarget`, `states: sf.RenderStates` | — | — |

## FocusableMixin

Mixin fournissant la participation au focus clavier/manette, la liaison à un groupe de focus et les hooks de gain/perte de focus.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `setCanReceiveFocus` | `canReceiveFocus: bool` | — | — |
| `getCanReceiveFocus` | — | `bool` | Pure. |
| `getFocused` | — | `bool` | Pure. |
| `setFocused` | `focused: bool` | — | — |
| `setFocusGroup` | `focusGroup: Engine.RuntimeObject` | — | — |
| `getFocusGroup` | — | `Engine.RuntimeObject` | Pure. |
| `onFocusGained` | — | — | — |
| `onFocusLost` | — | — | — |

## FunctionalBase

**Hérite de :** `Engine.FocusableMixin`

Mixin de comportement interactif de base fournissant l’aiguillage des entrées pointeur, tactiles, clavier et manette, la capture et des hooks de tick par image.

### Données des événements d’entrée

Les méthodes et callbacks d’entrée reçoivent `Engine.UiInputEventArguments`. Les événements de pointeur remplissent `position: sf.Vector2f` ; les événements de bouton de souris ajoutent `button: sf.Mouse.Button` ; les événements de molette ajoutent `delta: number`. Tous les champs sont facultatifs et omis pour les événements clavier. Construisez `Engine.UiInputEventArguments.new({})` pour une confirmation ou une annulation programmatique.

### Éligibilité à l’interaction

Un `FunctionalBase` n’accepte le focus et les entrées que tant que lui-même et tous ses ancêtres `FunctionalBase` sont actifs, et que lui-même et tous ses ancêtres `ControlBase` sont visibles (`getActive` et `getVisible` n’interrogent que l’état local). Perdre l’éligibilité efface la capture du pointeur et du toucher dans tout le sous-arbre et garde le geste annulé consommé jusqu’au relâchement, tandis que le tick et le rendu continuent.

### Capture tactile

- `setTouchHitBounds(bounds)` définit un rectangle sensible réservé au toucher facultatif, en coordonnées logiques locales (exige des coordonnées finies et une taille positive ou nulle ; `nil` rétablit la valeur par défaut). `getAbsoluteTouchHitBounds()` renvoie son rectangle d’écran aligné sur les axes après l’échelle d’affichage et les transformations de hiérarchie (par défaut les limites absolues du contrôle lorsqu’il est mixé dans un `ControlBase`, ou `nil` pour un `FunctionalBase` autonome).
- Un contrôle éligible capture tout toucher primaire commençant à l’intérieur de ses limites tactiles absolues et continue de recevoir le mouvement et le relâchement même en dehors. Un relâchement à l’extérieur efface l’état d’appui sans déclencher clic ni confirmation, tout en consommant cet appui pour que les contrôles en dessous ne s’activent pas. L’annulation multi-tactile libère aussi la capture. Les limites tactiles n’affectent jamais les tests de zone sensible de la souris.

### Clic au pointeur

Un appui de souris amorce la capture du pointeur sans déclencher `onClick`. `onClick` ne se déclenche que lorsque le bouton enfoncé se relâche en survolant le même contrôle (un relâchement à l’extérieur efface l’état d’appui sans clic) et passe le `button` relâché pour que les gestionnaires de clic gauche puissent filtrer dessus. Les appuis tactiles suivent la capture tactile ci-dessus et préfèrent `onConfirm` lorsqu’un callback de confirmation existe.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `setKeyboardFocusResolver` | `resolver: function` | — | Statique. |
| `setDirectionalFocusRequester` | `requester: function` | — | Statique. |
| `setKeyboardFocusSetter` | `setter: function` | — | Statique. |
| `setKeyboardCursorResolver` | `resolver: function` | — | Statique. |
| `canReceiveFocus` | — | `bool` | Pure. |
| `shouldDispatchKeyboardInput` | — | `bool` | Pure. |
| `requestDirectionalFocusMove` | `direction: string` | `bool` | — |
| `requestKeyboardFocus` | — | `bool` | — |
| `ownsKeyboardCursorFocus` | — | `bool` | Pure. |
| `isHovered` | — | `bool` | Pure. |
| `isPressed` | — | `bool` | Pure. |
| `getActive` | — | `bool` | Pure. |
| `setActive` | `active: bool` | — | — |
| `setTouchHitBounds` | `bounds: sf.FloatRect \| nil` | — | — |
| `getAbsoluteTouchHitBounds` | — | `sf.FloatRect \| nil` | Pure. |
| `addConfirmCallback` | `callback: function` | — | — |
| `addCancelCallback` | `callback: function` | — | — |
| `addClickCallback` | `callback: function` | — | — |
| `addMouseButtonDownCallback` | `callback: function` | — | — |
| `addHoverCallback` | `callback: function` | — | — |
| `addUnHoverCallback` | `callback: function` | — | — |
| `addMouseMovedCallback` | `callback: function` | — | — |
| `addMouseWheelScrolledCallback` | `callback: function` | — | — |
| `addKeyDownCallback` | `callback: function` | — | — |
| `addKeyUpCallback` | `callback: function` | — | — |
| `update` | `deltaTime: float` | — | — |
| `lateUpdate` | `deltaTime: float` | — | — |
| `fixedUpdate` | `fixedDelta: float` | — | — |
| `onConfirm` | `arguments: Engine.UiInputEventArguments` | — | — |
| `onCancel` | `arguments: Engine.UiInputEventArguments` | — | — |
| `onClick` | `arguments: Engine.UiInputEventArguments` | — | — |
| `onMouseButtonDown` | `arguments: Engine.UiInputEventArguments` | `bool` | — |
| `onHover` | `arguments: Engine.UiInputEventArguments` | — | — |
| `onUnHover` | `arguments: Engine.UiInputEventArguments` | — | — |
| `onMouseMoved` | `arguments: Engine.UiInputEventArguments` | — | — |
| `onMouseWheelScrolled` | `arguments: Engine.UiInputEventArguments` | — | — |
| `onKeyDown` | `arguments: Engine.UiInputEventArguments` | — | — |
| `onKeyUp` | `arguments: Engine.UiInputEventArguments` | — | — |
| `onTick` | `deltaTime: float` | — | — |
| `onLateTick` | `deltaTime: float` | — | — |
| `onFixedTick` | `fixedDelta: float` | — | — |

## FunctionalImage

**Hérite de :** `Engine.Image`, `Engine.FunctionalBase`

Contrôle `Image` interactif combinant le rendu de `Image` avec la gestion des entrées et du focus de `FunctionalBase`.

## FunctionalPlainText

**Hérite de :** `Engine.PlainText`, `Engine.FunctionalBase`

Contrôle `PlainText` interactif combinant le rendu de `PlainText` avec la gestion des entrées et du focus de `FunctionalBase`.

## FunctionalRichText

**Hérite de :** `Engine.RichText`, `Engine.FunctionalBase`

Contrôle `RichText` interactif combinant le rendu de `RichText` avec la gestion des entrées et du focus de `FunctionalBase`.
