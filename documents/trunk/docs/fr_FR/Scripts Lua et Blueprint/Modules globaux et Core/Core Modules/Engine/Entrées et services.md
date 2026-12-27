# Engine : Entrées et services

Cette page documente les boutons de manette logiques (`JoystickButton`), les règles d’entrée WebGL, les enregistrements d’entrée (`InputActionKey`, `InjectedInputEvent`, `JoystickAxisEvent`), le suivi des invites d’entrée, la capture des entrées par le toucher, la WebView et les sessions de texte, le [joystick virtuel](#virtualjoystick), le singleton `Input` et la classe `Service`. Les tableaux de méthodes d’instance de `Engine.Service` omettent le receveur implicite `self`, exposé comme première broche de cible Blueprint ; `Engine.Input` expose des enveloppes statiques de singleton correspondantes, sans receveur.

## JoystickButton

`Engine.JoystickButton` renvoie des jetons de boutons logiques (`Engine.InputNamedValue`) via `getA()`, `getB()`, `getX()`, `getY()`, `getLB()`, `getRB()`, `getView()`, `getMenu()`, `getLS()`, `getRS()`, `getXBox()` et `getShare()`.

- **Résolution par périphérique :** transmettez l’`Engine.InputNamedValue` complet aux requêtes d’entrée et aux liaisons UI. Ludork le résout pour chaque manette connectée lors de la lecture des entrées, si bien que les liaisons mises en cache survivent au branchement à chaud et aux connexions mixtes Xbox/PlayStation. Son champ `value` stocke le numéro de jeton par défaut de la plateforme plutôt que l’indice de bouton brut d’une manette PlayStation connectée.
- **Requêtes brutes et logiques :** les requêtes d’entrée prenant un entier et `sf.Joystick` conservent les numéros de boutons SFML bruts. `Input.isJoystickButtonDown(id, button)` et `Input.isAnyJoystickButtonDown(button)` acceptent aussi bien une valeur de getter logique qu’un entier brut, et respectent le blocage des entrées et le focus. La disponibilité d’un getter ne garantit pas un bouton physique sur chaque manette ; `getShare()` est indisponible sur Android, HarmonyOS et le Web.

Indices de boutons bruts du backend par plateforme et famille de manette :

| Plateforme / périphérique | A / B / X / Y | LB / RB | View / Menu | LS / RS | XBox / Share |
|---|---|---|---|---|---|
| Windows Xbox | `0/1/2/3` | `4/5` | `6/7` | `8/9` | `10/11` |
| macOS Xbox | `0/1/3/4` | `6/7` | `10/11` | `13/14` | `12/15` |
| Windows / macOS PlayStation | `1/2/0/3` | `4/5` | `8/9` | `10/11` | `12` / indisponible |
| Android, HarmonyOS | `0/1/3/4` | `6/7` | `13/12` | `10/11` | `14` / indisponible |
| iOS | `0/1/3/4` | `6/7` | `13/12` | `10/11` | `14/15` (Xbox) ; Share indisponible (PlayStation) |
| Manette standard Web | `0/1/2/3` | `4/5` | `8/9` | `10/11` | `16` / indisponible |

Détails du mappage des manettes et des invites UI :

- **Prise en charge PlayStation :** la prise en charge officielle couvre DUALSHOCK 4, DualSense et DualSense Edge. Les périphériques non identifiés utilisent la disposition par défaut de la plateforme (aucun profil tiers). Chaque emplacement de joystick SFML suit sa propre identité et son propre état de maintien/répétition. Sur PlayStation : A/B/X/Y correspondent à Cross/Circle/Square/Triangle, LB/RB à L1/R1, LS/RS à L3/R3, Menu à Options, XBox à PS, et View à Share (DUALSHOCK 4) ou Create (DualSense/Edge) ; le bouton Share de Xbox n’a pas d’équivalent.
- **Normalisation mobile :** Android, HarmonyOS et iOS normalisent nativement les manettes prises en charge au lieu d’utiliser la table brute PlayStation des plateformes de bureau. Les axes `X/Y` du stick gauche et `PovX/PovY` de la croix directionnelle suivent les règles de direction ci-dessous ; les autres axes restent des axes SFML bruts.
- **Invites UI et appui long :** les invites de `Button`, `GamepadHintBar` et `TabView` suivent la manette la plus récemment active (ou l’emplacement connecté le plus bas avant toute activité). Changer de manette ou en déconnecter une efface la progression d’appui long inachevée ; un maintien d’une seconde doit provenir d’une seule manette.
- **`GCExtendedGamepad` iOS :** utilise le profil Apple [GCExtendedGamepad](https://developer.apple.com/documentation/gamecontroller/gcextendedgamepad), avec les appuis sur les gâchettes gauche/droite à `8/9` et les emplacements inutilisés `2/5`. Les entrées facultatives de clic de stick, View, Home/XBox et Share de [GCXboxGamepad](https://developer.apple.com/documentation/gamecontroller/gcxboxgamepad) dépendent du périphérique et de la version de l’OS ; les gestes Home/Share réservés par le système peuvent ne pas parvenir au jeu.
- **Signes des axes iOS :** les deux axes Y de stick sont inversés par rapport au profil Apple, tandis que l’Y de la croix directionnelle conserve le signe d’Apple. Le backend SFML n’attribue pas les actions Confirm, Cancel ni de déplacement.

| Entrée iOS / Web | Axes SFML | Valeurs et direction |
|---|---|---|
| Stick gauche | `X/Y` | `-100` à `100` ; `X` positif vers la droite, `Y` positif vers le bas |
| Stick droit | `Z/R` | `-100` à `100` ; `Z` positif vers la droite, `R` positif vers le bas |
| Gâchettes gauche / droite | `U/V` | `0` à `100` ; `0` relâchée, `100` enfoncée à fond |
| Croix directionnelle | `PovX/PovY` | `-100` à `100` ; `PovX` positif vers la droite, `PovY` positif vers le haut |

## Entrées Web

Un unique paquet WebGL gère le clavier, la souris et le toucher sur les navigateurs de bureau et mobiles, en signalant `PLATFORM == "web"` :

- **Focus :** un appui tactile ou souris de confiance accorde au canvas visible et actif le focus d’entrée du jeu, même lorsque WebKit ne signale aucun focus clavier du document. Le focus du pointeur est libéré lorsqu’un champ de texte ou un autre contrôle de la page prend le focus, que la fenêtre ou le canvas perd le focus ou que la page devient masquée, et il est repris au prochain appui sur le canvas.
- **Toucher :** utilise les règles standard de capture, de tap, de glissement, d’appui long et d’annulation à deux doigts, mappées sur le tampon de dessin du canvas et l’échelle actuelle. L’annulation du toucher par le navigateur, la perte de focus et le masquage de la page libèrent les captures sans confirmer d’élément ni laisser de bouton maintenu, et le toucher n’émet pas de clics souris de compatibilité en double. Les invites d’entrée suivent le périphérique le plus récemment utilisé.
- **Saisie de texte :** les zones de texte ouvrent un champ de saisie modal du navigateur avec leur titre, leur invite, leur placeholder et leurs libellés de confirmation/annulation configurés (touchez le champ si le navigateur ne donne pas automatiquement le focus au clavier logiciel). La composition et la sélection fonctionnent pour le chinois et les émojis ; Enter ne valide pas une composition inachevée, Cancel ou Escape restaure le texte d’origine, le masquage de la page annule la session, et les entrées clavier restent capturées tant que la boîte de dialogue est ouverte.
- **Manettes :** utilise le mappage `standard` du navigateur et les tables ci-dessus, en effaçant les états de maintien et de répétition à la déconnexion. Les manettes non mappées ou les navigateurs sans prise en charge Gamepad ne signalent aucun périphérique, sans bloquer le démarrage ; les commandes réservées par le navigateur ou le système peuvent ne pas parvenir au jeu.

## InputActionKey

Lie une entrée clavier, souris ou manette à une action. Une action `JoystickButton` avec un `name` logique résout le `code` de jeton de son getter pour chaque périphérique ; utilisez un `name` vide avec un `code` numérique pour une liaison de bouton brut. Les actions par défaut Confirm et Cancel utilisent les liaisons logiques A et B.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `kind` | `InputActionKind` | — | — |
| `name` | `string` | — | — |
| `code` | `int` | `0` | — |
| `threshold` | `float` | `0` | — |

## InjectedInputEvent

Décrit un événement d’entrée synthétique transmis à `Service.injectEvent`. Utilisez les constantes de classe en lecture seule de `Engine.InjectedInputEvent` pour `type` et `button` ; les propriétés et le protocole sous-jacents conservent leurs valeurs chaînes.

| Constantes de `Engine.InjectedInputEvent` | Valeurs chaînes |
|---|---|
| `KEY_PRESSED`, `KEY_RELEASED` | `"KeyPressed"`, `"KeyReleased"` |
| `MOUSE_MOVED` | `"MouseMoved"` |
| `MOUSE_BUTTON_PRESSED`, `MOUSE_BUTTON_RELEASED` | `"MouseButtonPressed"`, `"MouseButtonReleased"` |
| `MOUSE_WHEEL_SCROLLED` | `"MouseWheelScrolled"` |
| `MOUSE_ENTERED`, `MOUSE_LEFT` | `"MouseEntered"`, `"MouseLeft"` |
| `TEXT_ENTERED`, `TEXT_PREEDIT`, `TEXT_COMPOSITION` | `"TextEntered"`, `"TextPreedit"`, `"TextComposition"` |
| `FOCUS_GAINED`, `FOCUS_LOST` | `"FocusGained"`, `"FocusLost"` |
| `BUTTON_LEFT`, `BUTTON_RIGHT`, `BUTTON_MIDDLE` | `"Left"`, `"Right"`, `"Middle"` |
| `BUTTON_EXTRA1`, `BUTTON_EXTRA2` | `"Extra1"`, `"Extra2"` |

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `type` | `string` | — | — |
| `key` | `string` | — | — |
| `scan` | `int` | — | — |
| `button` | `string` | `"Left"` | — |
| `x` | `int` | `0` | — |
| `y` | `int` | `0` | — |
| `delta` | `float` | `0` | — |
| `alt` | `bool` | `false` | — |
| `control` | `bool` | `false` | — |
| `shift` | `bool` | `false` | — |
| `system` | `bool` | `false` | — |
| `session` | `string` | — | ID de la session d’édition de texte active (chaîne décimale). |
| `unicode` | `int` | `0` | Scalaire Unicode pour `TextEntered`. |
| `text` | `string` | — | Chaîne de pré-édition UTF-8 pour `TextPreedit`. |
| `preeditCaret` | `int` | `0` | Décalage en octets UTF-8 pour `TextPreedit`. |
| `composing` | `bool` | `false` | État de composition pour `TextComposition`. |

L’édition de texte exige l’ID de session active dans `session` (les sessions obsolètes sont ignorées). Un événement `TextEntered` sans session n’atteint le gameplay que lorsque l’édition ne bloque pas les entrées. Les événements de texte, de composition, de touche et de focus préservent l’ordre d’injection.

## JoystickAxisEvent

Charge utile renvoyée par `Service.getJoystickAxisMoved`.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `axis` | `sf.Joystick.Axis` | — | — |
| `position` | `float` | `0` | — |

## Périphérique des invites d’entrée

`Engine.Input.getInputHintDevice()` renvoie `Engine.InputHintDevice.KeyboardMouse`, `Gamepad` ou `Touch`. Cet état de présentation est indépendant de `isMouseInputMode()`, qui distingue l’interaction au pointeur de la navigation au clavier ou à la manette.

- **État initial et mises à jour de connexion :** une manette connectée sélectionne `Gamepad` au démarrage, et connecter une manette bascule immédiatement sur `Gamepad`. Une déconnexion conserve `Gamepad` tant qu’une autre manette reste connectée ; déconnecter la dernière restaure la valeur par défaut de la plateforme (`Touch` sur mobile ; `KeyboardMouse` sur ordinateur, y compris HarmonyOS de bureau).
- **Priorité à l’activité :** une entrée valide clavier/souris, manette ou tactile bascule sur son périphérique et l’emporte sur les changements de connexion dans la même image. Un mouvement de stick dans la zone morte, l’annulation de souris générée par le toucher et les événements de manettes déconnectées ne changent jamais le périphérique des invites.

Lisez cette valeur lors de la résolution du texte des tutoriels, des listes d’aide et des autres invites d’entrée, et actualisez le texte visible lorsqu’elle change. Connecter une manette ne verrouille pas définitivement la présentation sur `Gamepad`.

## Possession du toucher brut

- **Sélection du doigt principal :** le service ne suppose jamais que l’ID de toucher brut vaut `0`. Lorsqu’aucun toucher accepté n’est suivi, le premier `TouchBegan` dans le viewport du pointeur devient le doigt principal pour l’état à un seul doigt et les requêtes de tap, de position et de delta, à moins qu’il ne commence sur le [joystick virtuel](<../../../Gameplay par défaut/Fenêtres, menus, entrées et contrôles.md#joystick-virtuel>) visible. Les touchers qui commencent sur la base du joystick (y compris dans la marge de la fenêtre) appartiennent au joystick, même s’ils comptent toujours pour l’annulation à deux doigts. Si le doigt principal se lève alors qu’un autre doigt reste posé, un nouveau doigt principal ne commence qu’après la levée de tous les doigts suivis et l’arrivée d’un `TouchBegan` valide ultérieur.
- **Annulation à deux doigts :** poser un deuxième doigt accepté annule immédiatement le geste actif à un seul doigt et émet l’appui puis le relâchement synthétiques du bouton droit de la souris utilisés pour l’annulation des menus. Le mouvement ou la levée du doigt secondaire ne peut ni reprendre le geste annulé, ni devenir principal, ni émettre un tap.
- **Annulation explicite (`cancelTouchGesture`) :** annule le geste principal et supprime ses états restants de début, de mouvement, de fin et de tap jusqu’à ce que tous les doigts du geste physique soient levés ; le prochain `TouchBegan` valide démarre ensuite normalement.
- **Appui long (`isTouchLongPressed`) :** `isTouchLongPressed(handled = false)` se déclenche une seule fois lorsqu’un toucher principal est maintenu pendant au moins `600` ms dans la tolérance de glissement de `8` pixels logiques, et ne peut pas se redéclencher avant qu’un nouveau geste physique ne commence. `getTouchLongPressPosition()` renvoie la position dans les coordonnées de la vue de fenêtre (comme `getTouchTapPosition()`), ou `nil` en dehors de cette image.
- **Consommation et annulation de l’appui long :** passer `true` à `isTouchLongPressed` consomme l’événement et supprime le tap de relâchement ; observer sans consommer préserve le tap normal. Un glissement, un deuxième doigt, une perte de focus, une capture des entrées, un blocage du toucher, une recréation de fenêtre ou `cancelTouchGesture()` annule la reconnaissance.

## Capture des entrées par la WebView

Sous WebGL, [`Engine.OpenWebView(url)`](<Événements et racine du module.md#openwebview>) ne capture pas les entrées du jeu. Si le navigateur change d’onglet, les [règles habituelles de focus et de visibilité de la page](#entrées-web) s’appliquent.

Dans les lecteurs natifs, une requête acceptée capture les entrées du jeu indépendamment de `blockInput()` et des verrous de périphérique. Les requêtes d’entrée, les actions, l’UI native et les événements injectés restent supprimés tandis que les mises à jour et le rendu continuent, et `unblockInput()` ne peut pas y mettre fin. Après la fermeture de la WebView, les commandes maintenues doivent être relâchées avant de piloter à nouveau le gameplay.

## Annulation par le bouton Retour de la plateforme

Sur Android et HarmonyOS, le bouton ou le geste Retour du système annule tout geste tactile actif et met en file une impulsion d’appui-relâchement Escape pour la prochaine image d’entrée (plusieurs requêtes avant cette image fusionnent). Comme l’impulsion correspond à `getCancelKeys()`, le traitement UI de Cancel s’exécute sans quitter le runtime ni le passer en arrière-plan. L’annulation à deux doigts reste distincte et émet une entrée souris droite synthétique.

## Sémantique des fronts et de la répétition du clavier

- **Déduplication des fronts :** les touches et scancodes connus n’émettent d’événements d’appui et de relâchement que lorsque l’état maintenu change. Des événements Down physiques répétés (répétition automatique native ou livraison native/injectée en double) n’émettent aucun appui supplémentaire, des événements Up sans correspondance ou répétés n’émettent aucun relâchement, et les touches inconnues n’entrent jamais dans l’état maintenu. Les événements injectés utilisent leur scancode valide ou dérivent le scancode ou la touche manquant à partir du champ connu fourni.
- **Claviers externes HarmonyOS :** les claviers physiques transmettent chaque touche ordinaire mappée par la table de codes de touches Harmony de SFML sous forme de fronts portant le scancode, la touche logique résolue et les modificateurs Alt/Control/Shift/System, selon les mêmes règles de déduplication. La perte de focus, le passage en arrière-plan ou la destruction de l’hôte relâche toutes les touches maintenues par l’hôte. La transmission des touches physiques est distincte de la saisie de texte : les touches Surface ordinaires peuvent émettre à la fois des fronts et du texte, les entrées focalisées sur l’IME utilisent le chemin texte, et les codes de touches non pris en charge restent chez l’hôte.
- **Touches par défaut et répétition :** `getConfirmKeys()` inclut Enter et Space ; `getCancelKeys()` inclut Escape. La répétition des touches maintenues s’applique à `isKeyTriggered` et `isActionTriggered` en dehors de l’édition de texte.

## Directions par défaut de la manette

Pour les manettes physiques, les actions par défaut Up, Down, Left et Right utilisent les axes `X`/`Y` du stick gauche (zone morte `10`) et `PovX`/`PovY` de la croix directionnelle (seuil `50`). Pour `isActionTriggered` comme pour `isActionHeld`, `|X| >= |Y|` sélectionne l’horizontale et `|Y| > |X|` la verticale (une diagonale exacte à 45 degrés est résolue comme horizontale). Les axes du stick droit et des gâchettes ne concourent pas à cette direction dominante, tandis que les mappages d’actions personnalisés sur des axes de joystick évaluent leur axe configuré indépendamment.

## Sessions d’édition de texte

Un [TextBox](<Contrôles UI interactifs et déclaratifs.md#textbox>) en cours d’édition consomme le texte, les raccourcis et les actions clavier/manette, si bien que `getEnteredText()` reste vide pour le gameplay. Les entrées du pointeur sur ordinateur restent disponibles. Les frappes de fermeture ne sont pas transmises au gameplay, et les touches maintenues restent bloquées jusqu’à leur relâchement.

## InputCapture

`Engine.Input.captureInput()` renvoie un handle de capture qui bloque les entrées normales et l’interaction UI tandis que les mises à jour, le rendu et la planification latente continuent. `Engine.Input.isInputCaptured()` signale les captures actives ainsi que l’attente, après la libération, du relâchement des commandes maintenues.

- **Confirmation :** désactivée initialement ; activez-la avec `handle:setConfirmEnabled(true)` et lisez-la avec `handle:consumeConfirm()`. Seuls de nouveaux appuis sur Enter/Space, le bouton gauche de la souris ou A/Cross logique, et les taps à un seul doigt confirment (les taps doivent commencer dans le viewport du pointeur après l’activation et se terminer sur le même handle actif ; un glissement ou un multi-toucher annule). Basculer l’activation rejette la confirmation en attente et les taps en cours.
- **Empilement et libération :** appelez `handle:release()` lors de l’annulation ou de la destruction (idempotent ; la destruction du handle libère aussi la capture). Seul le handle actif le plus récent reçoit la confirmation, la WebView native étant prioritaire. Libérer un handle laisse les captures restantes actives et bloque l’image de fermeture et les commandes maintenues jusqu’au relâchement.

## VirtualJoystick

Si `LUDORK_ENABLE_VIRTUAL_JOYSTICK` vaut `true`, `require("Engine")` affecte l’instance `Engine.VirtualJoystick` du moteur à la variable globale Lua `VIRTUAL_JOYSTICK_OBJ`. Cette variable vaut `nil` avant le chargement du module et sur les lecteurs sans prise en charge du joystick virtuel. Le joystick est masqué par défaut. L’objet reste accessible même lorsque le joystick est masqué.

- `VIRTUAL_JOYSTICK_OBJ:getVisible()` renvoie un booléen indiquant si le joystick est visible.
- `VIRTUAL_JOYSTICK_OBJ:setVisible(visible)` prend un booléen et ne renvoie aucune valeur. Masquer le joystick libère le pointeur capturé, recentre le stick et efface la direction maintenue. La base masquée n’intercepte ni les touchers ni les clics. Lorsque le joystick réapparaît, un nouvel appui est nécessaire pour se déplacer.

Changer la visibilité préserve le réglage de déplacement et la disposition du canvas WebGL. Utilisez `Engine.Input.setVirtualJoystickMovementEnabled(enabled)` pour autoriser le déplacement séparément. Consultez [le réglage du joystick dans une scène de carte](<../../../Gameplay par défaut/Fenêtres, menus, entrées et contrôles.md#joystick-virtuel>).

## Input

`Engine.Input` expose des enveloppes statiques de singleton liées pour les méthodes publiques de `Engine.Service` ci-dessous. Leurs nœuds de Blueprint prennent les mêmes paramètres et valeurs par défaut, sans entrée `self` — par exemple, `Engine.Input.getKeyDown(key)` utilise directement le service d’entrées actif, tandis que `Engine.Service.getKeyDown(self, key)` prend un receveur `Service` explicite.

## Service

Gère l’interrogation des entrées à chaque image, l’injection d’événements, le blocage des périphériques et les requêtes d’actions pour une `sf.RenderWindow`.

- `update(window)` exige un `sf.RenderWindow`. Les positions de la souris et du toucher convertissent les pixels en coordonnées du monde via la vue actuelle de cette fenêtre, et `setMousePosition(position)` convertit les coordonnées du monde en pixels.
- La méthode native `onWindowRecreated(window)` exige un `sf::RenderWindow&` et réinitialise la fenêtre d’entrée active après recréation. La surcharge native `setMousePosition(position, sf::WindowBase&)` accepte directement des coordonnées en pixels.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `update` | `window: sf.RenderWindow` | — | — |
| `injectEvent` | `event: Engine.InjectedInputEvent` | — | — |
| `setUseInjectedMouseOnly` | `value: bool` | — | — |
| `getVirtualJoystickBounds` | — | `sf.FloatRect?` | Renvoie le rectangle englobant de la base du joystick virtuel en coordonnées de jeu logiques (il peut être négatif ou s’étendre au-delà du canvas de jeu lorsqu’il se trouve dans une marge de fenêtre), ou `nil` si le joystick est indisponible ou masqué, ou si la disposition de la fenêtre n’est pas encore établie. |
| `setVirtualJoystickMovementEnabled` | `enabled: bool` | — | Active ou désactive le déplacement directionnel depuis le joystick virtuel visible sans modifier sa visibilité. L’entrée et la sortie de scène désactivent le déplacement. Changer ce réglage efface la direction actuelle et exige un nouvel appui. |
| `getVirtualJoystickMoveOffset` | — | `sf.Vector2i?` | Renvoie un décalage cardinal d’une cellule (`(-1, 0)`, `(1, 0)`, `(0, -1)` ou `(0, 1)`), ou `nil` si le joystick est indisponible, masqué ou au point neutre, si le déplacement est désactivé, si le jeu perd le focus ou si une fenêtre modale capture les entrées. |
| `getInputHintDevice` | — | `Engine.InputHintDevice` | Pure. Énumération Blueprint : `Enums.Engine.InputHintDevice`. |
| `isFocused` | — | `bool` | Pure. |
| `isFocusLost` | — | `bool` | Pure. |
| `isFocusGained` | — | `bool` | Pure. |
| `isKeyPressed` | — | `bool` | Pure. |
| `isKeyReleased` | — | `bool` | Pure. |
| `getKeyPressed` | `key: sf.Keyboard.Key`, `handled: bool`, `alt: bool`, `ctrl: bool`, `shift: bool`, `system: bool` | `bool` | — |
| `getScanPressed` | `scan: sf.Keyboard.Scancode`, `handled: bool`, `alt: bool`, `ctrl: bool`, `shift: bool`, `system: bool` | `bool` | — |
| `getKeyReleased` | `key: sf.Keyboard.Key`, `handled: bool`, `alt: bool`, `ctrl: bool`, `shift: bool`, `system: bool` | `bool` | — |
| `getScanReleased` | `scan: sf.Keyboard.Scancode`, `handled: bool`, `alt: bool`, `ctrl: bool`, `shift: bool`, `system: bool` | `bool` | — |
| `isMouseWheelScrolled` | — | `bool` | Pure. |
| `getMouseScrolledWheel` | — | `sf.Mouse.Wheel` | Pure. |
| `getMouseScrolledWheelDelta` | — | `float` | Pure. |
| `isMouseWheelPrecise` | — | `bool` | Pure. |
| `getMouseScrolledWheelPosition` | — | `sf.Vector2i` | Pure. |
| `isMouseButtonPressed` | — | `bool` | Pure. |
| `isMouseButtonReleased` | — | `bool` | Pure. |
| `getMouseButtonPressed` | `button: sf.Mouse.Button`, `handled: bool` | `bool` | — |
| `getMouseButtonPressedPosition` | `button: sf.Mouse.Button` | `sf.Vector2i?` | Renvoie les coordonnées de la vue de fenêtre du dernier appui non traité sur `button` dans l’image actuelle sans le consommer (insensible aux mouvements ultérieurs du pointeur), ou `nil` s’il n’en existe aucun, si les entrées souris sont bloquées ou si `getMouseButtonPressed(button, true)` l’a déjà consommé. |
| `getMouseButtonReleased` | `button: sf.Mouse.Button`, `handled: bool` | `bool` | — |
| `isMouseMoved` | — | `bool` | Pure. |
| `getMousePosition` | — | `sf.Vector2i` | Pure. |
| `getMouseMovedDelta` | — | `sf.Vector2i` | Pure. |
| `setMousePosition` | `position: sf.Vector2i` | — | — |
| `isMouseEntered` | — | `bool` | Pure. |
| `isMouseLeft` | — | `bool` | Pure. |
| `isTouchBegan` | `handled: bool` | `bool` | — |
| `isTouchTap` | `handled: bool` | `bool` | — |
| `isTouchLongPressed` | `handled: bool = false` | `bool` | — |
| `getTouchLongPressPosition` | — | `sf.Vector2i` | Pure. |
| `isTouchEnded` | — | `bool` | Pure. |
| `isTouchMoved` | — | `bool` | Pure. |
| `isTouchActive` | — | `bool` | Pure. |
| `isTouchDragged` | — | `bool` | Pure. |
| `getTouchPosition` | — | `sf.Vector2i` | Pure. |
| `getTouchBeganPosition` | — | `sf.Vector2i` | Pure. |
| `getTouchTapPosition` | — | `sf.Vector2i` | Pure. |
| `getTouchEndedPosition` | — | `sf.Vector2i` | Pure. |
| `getTouchMovedDelta` | — | `sf.Vector2i` | Pure. |
| `isTouchTriggered` | `handled: bool` | `bool` | — |
| `isTouchBlocked` | — | `bool` | Pure. |
| `cancelTouchGesture` | — | — | — |
| `blockTouch` | — | — | — |
| `unblockTouch` | — | — | — |
| `isJoystickButtonPressed` | — | `bool` | Pure. |
| `isJoystickButtonReleased` | — | `bool` | Pure. |
| `isMouseInputMode` | — | `bool` | Pure. |
| `getJoystickButtonPressed` | `joystickId: int`, `button: int`, `handled: bool` | `bool` | — |
| `getJoystickButtonReleased` | `joystickId: int`, `button: int`, `handled: bool` | `bool` | — |
| `isJoystickAxisMoved` | — | `bool` | Pure. |
| `getJoystickAxisMoved` | `joystickId: int`, `handled: bool` | `Engine.JoystickAxisEvent` | — |
| `isJoystickConnected` | — | `bool` | Pure. |
| `isJoystickDisconnected` | — | `bool` | Pure. |
| `isKeyTriggered` | `key: sf.Keyboard.Key`, `alt: bool`, `ctrl: bool`, `shift: bool`, `system: bool`, `handled: bool`, `repeatDelay: float`, `repeatInterval: float` | `bool` | — |
| `isJoystickButtonDown` | `joystickId: int`, `button: int` | `bool` | Pure. |
| `isAnyJoystickButtonDown` | `button: int` | `bool` | Pure. |
| `isAnyJoystickButtonTriggered` | `button: int`, `handled: bool`, `repeatDelay: float`, `repeatInterval: float` | `bool` | — |
| `isActionTriggered` | `actionKeys: Engine.InputActionKey[]`, `handled: bool`, `repeatDelay: float`, `repeatInterval: float` | `bool` | — |
| `isActionHeld` | `actionKeys: Engine.InputActionKey[]` | `bool` | Pure. |
| `isMouseButtonTriggered` | `button: sf.Mouse.Button`, `handled: bool` | `bool` | — |
| `isMouseButtonDown` | `button: sf.Mouse.Button` | `bool` | Pure. |
| `getEnteredText` | — | `string` | Pure. |
| `isTextEntered` | — | `bool` | Pure. |
| `isKeyboardBlocked` | — | `bool` | Pure. |
| `isMouseBlocked` | — | `bool` | Pure. |
| `isJoystickBlocked` | — | `bool` | Pure. |
| `blockKeyboard` | — | — | — |
| `blockMouse` | — | — | — |
| `blockJoystick` | — | — | — |
| `unblockKeyboard` | — | — | — |
| `unblockMouse` | — | — | — |
| `unblockJoystick` | — | — | — |
| `blockInput` | — | — | — |
| `unblockInput` | — | — | — |
| `getConfirmKeys` | — | `Engine.InputActionKey[]` | Pure. |
| `getCancelKeys` | — | `Engine.InputActionKey[]` | Pure. |
| `getUpKeys` | — | `Engine.InputActionKey[]` | Pure. |
| `getDownKeys` | — | `Engine.InputActionKey[]` | Pure. |
| `getLeftKeys` | — | `Engine.InputActionKey[]` | Pure. |
| `getRightKeys` | — | `Engine.InputActionKey[]` | Pure. |
| `registerActionMapping` | `object: any`, `actionName: string`, `actionKeys: Engine.InputActionKey[]`, `callback: function`, `triggerOnHold: bool` | — | — |
| `unregisterActionMapping` | `object: any`, `actionName: string` | — | — |