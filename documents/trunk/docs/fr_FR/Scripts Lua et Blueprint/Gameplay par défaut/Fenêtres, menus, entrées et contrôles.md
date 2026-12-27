# Fenêtres, menus, entrées et contrôles

Cette page couvre l’habillage de fenêtre, les transitions, la sélection, le toucher, les entrées, le joystick virtuel et les contrôles Config du projet de base. Pour les raccourcis du HUD, le menu en jeu, les boutiques, les dialogues, le téléporteur d’étage, les tutoriels et la fenêtre de nom du joueur de Tour magique, voir [Tour magique : Fenêtres, HUD et boutiques](<../../Modèles de jeu/Tour magique/Fenêtres, HUD et boutiques.md>). Pour créer des ressources UI et des Controllers personnalisés, voir le [Processus de création d’UI déclarative](<../UI déclarative/Processus de création.md>).

## Fenêtres et menus

Les fenêtres par défaut suivent le [Contrat du runtime de l’UI déclarative](<../UI déclarative/Contrat du runtime.md>) : chaque écran possède une ressource de premier niveau avec des sous-panneaux imbriqués, les hôtes d’entrées frères réutilisent les listes imbriquées et les boîtes de défilement, les menus séparent des clés de commande stables du texte affiché, et les listes dont le contenu déborde utilisent [`Engine.ScrollBox`](<../Modules globaux et Core/Core Modules/Engine/Contrôles de mise en page et d’image.md#scrollbox>).

- **Construction paresseuse** : les fenêtres Save/Load et Config de l’écran de titre ainsi que les fenêtres Save/Load de la carte de base utilisent des [handles `LazyWindow`](<../UI déclarative/Contrat du runtime.md#créer-les-fenêtres-optionnelles-à-la-première-utilisation>) distincts et se construisent à leur premier affichage.
- **Fenêtre de commandes du titre** : le `WindowCommand` de l’écran de titre lie les lignes dans `Parts/Title/CommandWindow` (placé par `Title`) en suivant les [règles de plateforme de la scène de titre](<Nouvelle partie, titre et enchaînement des scènes.md#nouvelle-partie-titre-et-enchaînement-des-scènes>).

### Transitions de fenêtre

Les transitions des fenêtres de premier niveau interpolent linéairement (`0.2` seconde par défaut), tandis que les panneaux et onglets internes commutent immédiatement. Les entrées se verrouillent pendant la lecture, les callbacks de fermeture s’exécutent après que `FadeOut` a masqué la racine, et l’initialisation/la libération masquent immédiatement. Les transitions `FadeOut` associées peuvent s’exécuter en parallèle.

| UI | Comportement temporel |
|---|---|
| Fenêtres par défaut et Config | `FadeIn` : échelle centrée de `0.5` à `1` plus couleur ; `FadeOut` : couleur uniquement. |
| Commandes du titre | `FadeIn` : Y local de `80` à `0` plus couleur. Ouvrir Config ou Save/Load le laisse visible. |

Passez `Enums.WindowTransitionProfile.DEFAULT` (`"Default"`) ou `.MENU` (`"Menu"`) à l’ouverture des fenêtres prenant en charge les profils telles que Save/Load. Pour les transitions supplémentaires de menu, dialogue, Game Over et titre de région de Tour magique, voir [Transitions de fenêtre de Tour magique](<../../Modèles de jeu/Tour magique/Fenêtres, HUD et boutiques.md#transitions-de-fenêtre-de-tour-magique>).

### Sélection, habillage, toucher et localisation

- **Sélection et défilement** : donner le focus à une liste sélectionnable (à l’ouverture, au changement de panneau ou au retour au parent) fait défiler la sélection active jusqu’à la rendre visible sans déplacer le curseur de la souris. Démarrer une nouvelle session d’ouverture sur Config ou d’autres fenêtres sélectionnables réinitialise les sélecteurs à `0` (ou `nil` si vide) et fait défiler vers le haut ; les changements de focus et les actualisations sur place au sein d’une session conservent la sélection.
- **Listes tactiles et Web** : sur mobile et Web, toucher une ligne non sélectionnée la sélectionne sans confirmer, toucher la ligne sélectionnée la confirme, et faire glisser fait défiler sans confirmer (s’applique aux commandes du titre, aux emplacements Save/Load et à toutes les fenêtres sélectionnables ; Web prend aussi en charge la sélection à la souris — voir [Entrées Web](<../Modules globaux et Core/Core Modules/Engine/Entrées et services.md#entrées-web>)). Sur l’écran de titre, les fenêtres Config ou Save/Load ouvertes empêchent la fenêtre de commandes sous-jacente de recevoir la moindre partie du même geste tactile.
- **Bouton de retour de fenêtre** : `Parts/Shared/WindowChrome` place un bouton de retour `16 × 16` sur la bordure supérieure gauche (à l’extérieur de `Content`). `WindowBase` le lie pour les fenêtres qui définissent `windowOptions.returnButton = true` et implémentent `Controller:onReturn()`, en jouant une seule fois le `CancelSE` système (les autres sources de Cancel ne doivent pas le dupliquer). Les fenêtres à plusieurs panneaux ne l’affichent que sur le panneau interactif actif ; les fenêtres masquées, inactives ou inhibées le masquent.
- **Indices de manette et marque de pause** : `WindowChrome` place aussi une `Engine.GamepadHintBar` sur la bordure inférieure, affichant jusqu’à trois entrées `Engine.GamepadHint` lorsqu’une manette est connectée (`setGamepadHints`, `setGamepadHintEnabled`, `getGamepadHintCount`, `isGamepadConnected`, `setOnGamepadHintTriggered` ; voir [GamepadHintBar](<../Modules globaux et Core/Core Modules/Engine/Contrôles UI interactifs et déclaratifs.md#gamepadhintbar>)). `Parts/Shared/WindowPauseMark` définit les limites de la marque de pause tandis que `WindowBase` pilote son animation et sa visibilité.
- **Lignes statiques et dynamiques** : les lignes de commande statiques stockent `localeKey` et les lignes dynamiques stockent un `text` littéral (jamais les deux), ce qui permet aux changements de langue d’actualiser les contrôles sur place sans perdre les callbacks ni l’état du curseur.
- **Actualisations de locale en direct** : les commandes du titre et les onglets Save/Load s’actualisent sur place sur `Enums.EventKey.LocaleChanged` en préservant sélection, mode et focus ; les Controllers de Config et d’emplacements de sauvegarde gèrent leurs propres abonnements.

## Entrées

Les entrées d’exécution proviennent du service d’entrées C++ plutôt que de l’état de l’éditeur (en lecture embarquée sous Windows, les entrées compatibles sont transmises via le protocole du runtime ; les compilations autonomes lisent directement la fenêtre native).

- **Raccourcis clavier** : `Source.Configs.HotKey` lie des touches natives à une `Scene`, un `Filter` et des callbacks facultatifs `FunctionWhenPressed` / `FunctionWhenReleased` recevant l’instance de scène.
- **Actions clavier et manette** : les touches physiques **Enter** et **Space** correspondent à Confirm et **Escape** correspond à Cancel (la pression et le relâchement sont des événements de front). Les manettes utilisent les boutons logiques `Engine.JoystickButton.getA()` à `getShare()`, où **A**/**Cross** est Confirm et **B**/**Circle** est Cancel (voir [Engine : entrées et services](<../Modules globaux et Core/Core Modules/Engine/Entrées et services.md>)).
- **Directions de manette** : le déplacement sur la carte et la navigation dans les menus utilisent le stick gauche et la croix directionnelle de la manette physique. Voir [Directions de manette par défaut](<../Modules globaux et Core/Core Modules/Engine/Entrées et services.md#directions-par-défaut-de-la-manette>) pour les axes, les seuils et le départage des diagonales.
- **Gestes mobiles et HarmonyOS** : sur Android et HarmonyOS, le bouton/geste Retour du système émet une seule impulsion Cancel/Escape au lieu de fermer l’application ou de la mettre en arrière-plan — distinct du transfert du clavier externe HarmonyOS (qui émet des fronts de scancodes SFML, des fronts de touches logiques résolvables et l’état des modificateurs) et distinct du toucher à deux doigts (un geste d’annulation par clic droit). Le Retour système et le toucher à deux doigts atteignent tous deux l’`onReturn()` de la fenêtre ayant le focus, mais seul le toucher à deux doigts émet une entrée souris droite.
- **Annulation de fenêtre** : `WindowSelectable` possède la fermeture par défaut via la touche Cancel et le clic droit ; les fenêtres dérivées lui transmettent les entrées non gérées afin que chaque front déclenche un seul `CancelSE` et une seule transition de fermeture.

### Joystick virtuel

Avec l’option [**Activer le joystick virtuel**](<../../Guide de l’éditeur/Exécution, débogage et empaquetage.md#empaquetage>), le joystick est masqué au démarrage. Par défaut, la scène de carte l’affiche à l’entrée et le masque à la sortie. Il reste donc masqué sur l’écran de titre. Lorsqu’un menu, un dialogue bloquant ou un combat se superpose à la carte, le joystick reste visible mais ne permet plus de déplacer le personnage.

- **Disposition et ressources** : ancré au coin inférieur gauche de la fenêtre complète ou du canvas du navigateur, de sorte que sa base peut se trouver en partie ou entièrement dans la marge letterbox autour du jeu. La base et le stick mesurent `96` et `36` unités indépendantes de la densité de diamètre (pixels CSS sur Web, points sur iOS, dp sur Android et vp sur HarmonyOS), en retrait de `16` unités des bords gauche et inférieur ; les très petites fenêtres mettent le joystick et ses retraits à l’échelle ensemble pour tenir. Les projets activant le joystick doivent conserver `/Game/Assets/System/VirtualJoystickBase.png` (base) et `/Game/Assets/System/VirtualJoystickThumb.png` (stick).
- **Déplacement sur la carte et priorité** : pendant le contrôle de la carte, touchez l’intérieur de la base et faites glisser (ou glissez avec le bouton gauche de la souris sur Web) pour marcher cellule par cellule. Le stick suit le pointeur jusqu’au bord de la base et conserve sa direction si l’on continue à glisser au-delà. Le déplacement s’engage dès que le déplacement horizontal ou vertical dépasse `10%` de la course maximale ; l’axe dominant sélectionne haut, bas, gauche ou droite, les diagonales exactes étant résolues horizontalement. Les directions maintenues au clavier ou sur une manette physique ont la priorité. Relâcher recentre le stick et laisse le pas en cours se terminer.
- **Possession des gestes et réinitialisation** : les appuis et appuis longs commençant à l’intérieur de la base visible appartiennent au joystick même s’ils sont relâchés au-dessus de la carte, tandis que les gestes commençant ailleurs conservent leur comportement normal de carte ou d’UI en la traversant. Le [geste Cancel à deux doigts](<../Modules globaux et Core/Core Modules/Engine/Entrées et services.md#possession-du-toucher-brut>) continue de fonctionner normalement. Ouvrir un menu, entrer dans un dialogue ou tutoriel bloquant, changer de carte, annuler le geste ou perdre le focus efface la direction maintenue, ce qui exige une nouvelle pression lorsque le contrôle de la carte reprend.

**Pour un projet existant**, mettez à jour le lecteur et reprenez les appels à `setVisible` du fichier `Scripts/Source/Scenes/MapSceneBase.lua` du modèle. Si vous redéfinissez `onEnter` ou `onQuit`, appelez la méthode correspondante de la classe de base. Si votre scène n’hérite pas de cette classe, utilisez une fonction qui vérifie la disponibilité de [`VIRTUAL_JOYSTICK_OBJ`](<../Modules globaux et Core/Core Modules/Engine/Entrées et services.md#virtualjoystick>).

```lua
local function setVirtualJoystickVisible(visible)
    local joystick = VIRTUAL_JOYSTICK_OBJ
    if joystick ~= nil then
        joystick:setVisible(visible)
    end
end
```

Appelez `setVirtualJoystickVisible(true)` dans `onEnter` et `setVirtualJoystickVisible(false)` dans `onQuit`.

## Focus et navigation

Définissez un ordre de focus explicite pour la navigation au clavier et à la manette, et veillez à ce que les contrôles désactivés ou masqués ne gardent jamais le focus.

## Contrôles de configuration

- **Onglets et navigation de Config** : s’ouvre sur **Graphics** avec la ligne 1 ayant le focus. **Q**/**E**, **LB**/**RB**, le survol à la souris et l’appui tactile changent d’onglet avec `CursorSE`. Chaque onglet conserve son curseur et son défilement au sein d’une session d’ouverture et à travers les actualisations de locale ; la réouverture réinitialise tous les onglets. Voir [Référence des paramètres de jeu](<Référence des paramètres de jeu.md>) pour la signification des options.
- **Contrôles DropBox** : changer d’onglet replie silencieusement un DropBox ouvert ; Cancel et le bouton de retour le replient d’abord et ferment Config à la pression suivante. Un DropBox déployé se superpose aux lignes, défile en interne lorsque la hauteur est limitée, capture les entrées jusqu’à sa fermeture et utilise le principe aperçu puis confirmation au toucher mobile/Web (voir [Contrôles UI interactifs et déclaratifs](<../Modules globaux et Core/Core Modules/Engine/Contrôles UI interactifs et déclaratifs.md>)).
- **Sliders mobiles et Web** : toucher un Slider définit sa valeur au relâchement. Une fois le seuil de glissement dépassé, les glissements horizontaux appartiennent au Slider tandis que les glissements verticaux ou d’amplitude égale font défiler la liste de Config (en cas de débordement), la possession du geste restant verrouillée jusqu’au relâchement.
- **Fenêtre Save/Load** : partage une seule liste d’emplacements entre les onglets Load File et Save File, en préservant curseur, défilement et détail au changement d’onglet. La réouverture s’effectue par défaut en mode Load sur la sauvegarde la plus récente (ou l’emplacement `0` s’il n’en existe aucune), tandis que le raccourci clavier de carte **S** ouvre en mode Save. Cancel ferme la fenêtre ; le mode chargement seul du titre masque les onglets et centre les panneaux restants.

Pour les API bas niveau d’UI et d’entrées, commencez par [GlobalFunctions.Container](<../Fonctions de nœud/Container.md>). Pour les clés de localisation de texte, voir le [Processus de localisation du jeu](<../../Développement et installation d’extensions/Extensions officielles/Processus de localisation du jeu.md>).