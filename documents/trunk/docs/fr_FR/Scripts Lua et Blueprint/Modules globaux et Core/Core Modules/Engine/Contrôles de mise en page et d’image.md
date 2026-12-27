# Engine : Contrôles de mise en page et d’image

Cette page documente les contrôles d’image, d’aperçu de personnage, de conteneur de mise en page et de rectangle sous `Engine` : `Image`, `CharacterView`, `ListView`, `WrapBox`, `ScrollBox`, `Rect`, `SolidRect` et `SpriteBase`. Les tableaux de méthodes d’instance omettent le receveur implicite `self`, exposé comme première broche cible Blueprint.

## Image

**Hérite de :** `Engine.SpriteBase`

Affiche une image étirée ou en mosaïque (`FunctionalImage` hérite de cette API).

- **Origine des transformations.** `setOrigin` et `getOrigin` utilisent un vecteur `sf.Vector2f` exprimé en pixels logiques dans le repère local du contrôle. Lors d’une rotation ou d’une mise à l’échelle de l’image, l’origine reste à la position du contrôle. Pour centrer une région de texture de 81 × 81, utilisez `image:setOrigin(sf.Vector2f.new(40.5, 40.5))`. Conservez ces valeurs quelle que soit l’échelle d’affichage.
- **Mode `drawAs` :** utilise l’énumération liée `Engine.ImageDrawAs` (`Image` ou `Tile`, par défaut `Engine.ImageDrawAs.Image`) via `getDrawAs()`, `setDrawAs(mode)` ou la propriété `drawAs`. Lua doit passer des membres d’énumération (comme `image:setDrawAs(Engine.ImageDrawAs.Tile)`) plutôt que des nombres ou des chaînes ; le JSON déclaratif sérialise `"Image"` ou `"Tile"` et décode vers la valeur d’énumération.
- **Mise à l’échelle et mosaïque :** `Image` étire l’image à mesure que l’échelle locale grandit, tandis que `Tile` répète des motifs de la taille de la source via la répétition de texture SFML et découpe les motifs partiels en bordure. L’échelle UI globale met le résultat final à l’échelle dans les deux modes.
- **Texture de répétition privée :** chaque `Image` possède sa propre texture de répétition, si bien que changer de mode n’affecte pas les autres contrôles qui partagent la texture source. Un `textureRect` facultatif définit le motif et rafraîchit cette texture privée chaque fois que la texture ou le rectangle change.

## CharacterView

**Hérite de :** `Engine.FunctionalImage`

Affiche des feuilles de sprites de personnage et d’ennemi animées image par image, dans des limites `size` fixes, via le pipeline de matériaux 2D.

- **Cadrage et animation :** `textureRect` choisit l’image initiale, `characterScale` la met à l’échelle avant le centrage et l’ajustement sans agrandissement, et un `switchInterval` positif fait avancer des images horizontales de largeur égale tant que `animatable` vaut `true` (une valeur négative ou nulle met l’animation en pause). `setFrameRect` met à jour l’image de réinitialisation ; changer la `texture` déclarative la réinitialise à la texture entière. Un `CharacterView` invisible ignore le rendu, y compris les appels de dessin directs.
- **Propriétés de surface et matériaux :** `view.surfaceProperties` est l’objet [`Engine.SurfaceProperties`](<Cartes et matériaux.md#surfaceproperties>) propre au contrôle (`view.surfaceProperties.opacity = 0.7` ne modifie que son opacité). Changer de matériau via `view:setMaterial(path)` conserve cet objet et ses valeurs tout en effaçant les `materialParameters` de l’ancien graphe (`""` pour le rendu normal, ou un chemin complet `Data/Materials/...json`). Les surcharges du contrôle sont indépendantes de celles de tout acteur.
- **Construction et mises à jour à l’exécution :** `new` et `setCharacter` acceptent une valeur `surfaceProperties` en dernier argument ; l’omettre rétablit les quatre valeurs par défaut, même en réutilisant le contrôle pour un autre personnage. `require("Global.Utils.Render").CaptureActorVisual(actor)` renvoie un instantané `Global.Utils.Render.ActorVisual` dont les champs `material`, `materialParameters` et `surfaceProperties` peuvent être passés comme trois derniers arguments à `setCharacter` pour reproduire l’apparence d’un acteur.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `new` | `texture: sf.Texture`, `frameRect: sf.IntRect = nil`, `size: sf.Vector2f = nil`, `animatable: bool = true`, `switchInterval: float = 0.2`, `material: string = ""`, `materialParameters: Dict[string, any] = {}`, `surfaceProperties: Engine.SurfaceProperties = {}` | `Engine.CharacterView` | Constructeur. |
| `setCharacter` | `texture: sf.Texture`, `frameRect: sf.IntRect`, `characterScale: sf.Vector2f`, `animatable: bool`, `switchInterval: float`, `material: string = ""`, `materialParameters: Dict[string, any] = {}`, `surfaceProperties: Engine.SurfaceProperties = {}` | — | — |
| `setCharacterTexture` | `texture: sf.Texture` | — | — |
| `getCharacterScale` | — | `sf.Vector2f` | Pure. |
| `setCharacterScale` | `scale: sf.Vector2f` | — | — |
| `getAnimatable` | — | `bool` | Pure. |
| `setAnimatable` | `animatable: bool` | — | — |
| `getSwitchInterval` | — | `float` | Pure. |
| `setSwitchInterval` | `switchInterval: float` | — | — |
| `getSwitchTimer` | — | `float` | Pure. |
| `getFrameRect` | — | `sf.IntRect` | Pure. |
| `setFrameRect` | `frameRect: sf.IntRect` | — | — |
| `resetFrameRectToTexture` | — | — | — |
| `getMaterial` | — | `string` | Pure. |
| `setMaterial` | `material: string` | — | — |
| `getMaterialParameters` | — | `Dict[string, any]` | Pure. |
| `setMaterialParameters` | `parameters: Dict[string, any]` | — | — |
| `resetAnimation` | — | — | — |
| `getSize` | — | `sf.Vector2f` | Pure. |
| `getLocalBounds` | — | `sf.FloatRect` | Pure. |
| `getGlobalBounds` | — | `sf.FloatRect` | Pure. |
| `resize` | `size: sf.Vector2f` | — | — |
| `update` | `deltaTime: float` | — | — |

## ListView

**Hérite de :** `Engine.ControlBase`, `Engine.FunctionalBase`

Conteneur de mise en page verticale à plusieurs colonnes, avec défilement horizontal automatique facultatif pour les enfants larges. Un `ListView` invisible ignore le dessin et la préparation de mise en page pendant le dessin ; les listes visibles ne dessinent que les enfants visibles. Chaque phase de mise à jour (`update`, `lateUpdate`, `fixedUpdate`) met à jour les enfants fonctionnels visibles avant d’exécuter le hook de tick propre à la liste.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getOrigin` | — | `sf.Vector2f` | Pure. |
| `setOrigin` | `origin: sf.Vector2f` | — | — |
| `getColumns` | — | `int` | Pure. |
| `getChildScrollingEnabled` | — | `bool` | Pure. |
| `setChildScrollingEnabled` | `enabled: bool` | — | — |
| `getDefaultItemSize` | — | `sf.Vector2f` | Pure. |
| `getItemLayoutRect` | `index: int` | `sf.FloatRect` | Pure. |
| `getSize` | — | `sf.Vector2f` | Pure. |
| `setSize` | `size: sf.Vector2i` | — | — |
| `setColumns` | `columns: int` | — | — |
| `getChildren` | — | `Engine.ControlBase[]` | Pure. |
| `addChild` | `child: Engine.ControlBase` | — | — |
| `removeChild` | `child: Engine.ControlBase` | — | — |
| `clearChildren` | — | — | — |
| `getRenderStates` | — | `sf.RenderStates` | Pure. |
| `update` | `deltaTime: float` | — | — |
| `lateUpdate` | `deltaTime: float` | — | — |
| `fixedUpdate` | `fixedDelta: float` | — | — |
| `invalidatePositions` | — | — | — |
| `applyPositions` | — | — | — |
| `draw` | `target: sf.RenderTarget`, `states: sf.RenderStates` | — | — |

Requêtes de mise en page et comportement de défilement des enfants :

- **Requêtes de mise en page :** `getDefaultItemSize()` renvoie la largeur de colonne native et la hauteur de ligne par défaut déclarée, en pixels logiques. `getItemLayoutRect(index)` renvoie la cellule indexée à partir de zéro en coordonnées locales de la liste (largeur de colonne et hauteur fixe ou hauteur du plus grand enfant), en finalisant la mise en page en attente et en rejetant les indices hors plage. Utilisez ces valeurs pour les tailles de ligne dynamiques, la sélection et les tests de zone sensible plutôt que de réimplémenter l’espacement de la liste en Lua.
- **Limites du contenu :** lorsque le défilement des enfants est désactivé, `getContentBounds()` renvoie l’union des enfants visibles après mise en page plutôt que la seule taille déclarée, si bien qu’un `ScrollBox` englobant ne défile que lorsque l’étendue après mise en page dépasse strictement la zone d’affichage.
- **Défilement horizontal des enfants :** `childScrollingEnabled` vaut `false` par défaut (activez-le dans le panneau Détails ou via `setChildScrollingEnabled(true)`). Tout enfant visible dont la largeur locale mise à l’échelle dépasse `(size.x - 32) / columns` commence aligné à gauche, marque une pause de `1` s, défile vers la gauche à `30` pixels logiques/s jusqu’à ce que son bord droit soit visible, marque une pause de `1` s puis se réinitialise (les enfants qui tiennent dans la colonne restent centrés, en respectant l’origine et l’échelle ; la vitesse et la pause sont des constantes natives fixes).
- **Cycle de vie du défilement :** seul `update(deltaTime)` fait avancer le défilement ; masquer l’enfant, la liste ou un ancêtre le met en pause. Les changements de limites locales, d’origine, d’échelle ou de largeur de colonne redémarrent le mouvement au moment de la mesure (ou après `invalidatePositions()` et `applyPositions()`) ; la désactivation rétablit immédiatement le placement centré et le retrait d’un enfant abandonne son état de défilement.
- **Découpage et limites pendant le défilement :** tant qu’il est activé, le dessin des enfants et les zones sensibles des descendants sont découpés horizontalement à leur colonne (les surcouches surgissantes conservent leur comportement normal), les cellules de sélection d’élément restent fixes, et `getContentBounds()` rapporte la largeur déclarée horizontalement tout en conservant les hauteurs verticales après mise en page.

## WrapBox

Répète un unique modèle d’enfant déclaré (y compris tout son sous-arbre) de gauche à droite, avec retour à la ligne lorsque l’élément suivant dépasse la largeur disponible. L’instanciation native des ressources construit des instances indépendantes, sans clonage Lua.

Les propriétés déclaratives sont `size` (par défaut `[100, 100]`), `count` (par défaut `1`) et `spacing` (par défaut `[0, 0]`), avec au plus un modèle dans un Slot List vide. Les dimensions des cellules proviennent du modèle après mise en page ; un espacement négatif autorise le chevauchement tant que les pas de placement horizontal et vertical restent positifs. Une nouvelle mise en page préserve les instances et l’état existants.

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getSize` | — | `sf.Vector2f` | — |
| `setSize` | `size: sf.Vector2f` | — | — |
| `getCount` | — | `int` | — |
| `setCount` | `count: int` | — | Nombre positif ou nul ; l’augmentation ajoute des instances et la diminution ne libère que la queue supprimée. |
| `getSpacing` | — | `sf.Vector2f` | — |
| `setSpacing` | `spacing: sf.Vector2f` | — | — |
| `get` | `i: int` | `Engine.ControlBase` | Index à partir de 1 ; un index hors plage lève une erreur. |

Un `count` de `0` ou un modèle absent ne crée aucune instance. `WrapBox` possède les cycles de vie de mise à jour, d’entrées et de libération des contrôles répétés. Les Views générées exposent le `WrapBox` lui-même ; les descendants du modèle vivent à l’intérieur de la frontière de chaque instance et sont accessibles via `get(i)` et les API d’enfants de ce contrôle. L’éditeur prévisualise toutes les répétitions tandis que les modifications portent sur l’unique modèle déclaré.

## ScrollBox

**Hérite de :** `Engine.Canvas`

Zone d’affichage découpée à plusieurs enfants, prenant en charge le défilement à la molette et au toucher, avec des indicateurs de débordement issus de l’apparence de fenêtre. Les ressources déclaratives configurent `size` et `windowSkin` (un `windowSkin` vide charge l’apparence de fenêtre système active). Hérite de toutes les méthodes d’enfants de `Engine.Canvas`.

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getSize` | — | `sf.Vector2f` | Pure. |
| `resize` | `size: sf.Vector2f` | — | — |
| `setWindowSkin` | `windowSkin: sf.Image` | — | Reconstruit immédiatement les indicateurs de débordement. |
| `getScrollOffset` | — | `sf.Vector2f` | Pure. |
| `setScrollOffset` | `offset: sf.Vector2f` | — | — |
| `getMaxScrollOffset` | — | `sf.Vector2f` | Pure. |
| `getScrollingEnabled` | — | `bool` | Pure. |
| `setScrollingEnabled` | `enabled: bool` | — | — |
| `scrollDescendantIntoView` | `descendant: Engine.ControlBase` | — | Rejette les contrôles hors de ce `ScrollBox`. |

Chaque axe est dérivé des limites de contenu des enfants directs visibles et ne s’active que lorsque ces limites dépassent la zone d’affichage (sinon le décalage et le maximum sont nuls). Les décalages sont bornés après les écritures, les redimensionnements et les rétrécissements du contenu ; le rendu et les tests de zone sensible des descendants sont découpés à la zone d’affichage.

Les crans ordinaires de la molette défilent de `32` pixels logiques, tandis que les deltas précis de molette s’appliquent directement par axe. Le glissement tactile commence après le seuil d’entrée, sans inertie ; les appuis brefs sur les listes sélectionnables, l’appropriation des directions par le Config Slider et les entrées de la liste surgissante du DropBox restent inchangés.

### Indicateurs de débordement de l’apparence de fenêtre

L’apparence de fenêtre système doit contenir l’atlas complet des indicateurs `32×32` à `(144, 16)` (une apparence plus petite lève une erreur). `ScrollBox` ignore le centre `(156, 28, 8, 8)` et les quatre coins, et échantillonne ces régions au plus proche voisin :

| Direction | Rectangle source | Position dans la zone d’affichage | Visible lorsque |
|---|---|---|---|
| Haut | `(156, 16, 8, 12)` | Centré sur le bord supérieur | `offset.y > 0` |
| Bas | `(156, 36, 8, 12)` | Centré sur le bord inférieur | `offset.y < maximum.y` |
| Gauche | `(144, 28, 12, 8)` | Centré sur le bord gauche | `offset.x > 0` |
| Droite | `(164, 28, 12, 8)` | Centré sur le bord droit | `offset.x < maximum.x` |

Les indicateurs suivent l’`Scale` UI globale, utilisent un échantillonnage au plus proche voisin, se dessinent au-dessus du contenu et n’affectent ni le défilement, ni les limites, ni les tests de zone sensible.

## Rect

**Hérite de :** `Engine.SpriteBase`

Rectangle de sélection ou de surbrillance habillé par l’apparence de fenêtre, avec multiplicateur d’opacité réglable. Le rectangle de sélection utilise son fondu intégré tant que `UI/SelectionRectOpacity` est indisponible, puis applique la courbe dès la mise à jour suivante. Si une courbe personnalisée est introuvable, le jeu signale une erreur qui précise sa clé.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `setOpacityMultiplier` | `multiplier: float` | — | — |
| `resize` | `size: sf.Vector2f` | — | — |
| `setWindowSkin` | `windowSkin: sf.Image` | — | — |
| `getSize` | — | `sf.Vector2u` | Pure. |
| `update` | `deltaTime: float` | — | — |

## SolidRect

**Hérite de :** `Engine.ControlBase`

Contrôle rectangulaire de couleur unie, avec couleur de remplissage, couleur de contour et épaisseur de contour configurables.

Pour qu’un rectangle de 61 × 61 et l’[image de l’exemple](#image) aient le même centre, donnez aux deux contrôles la même position et réglez l’origine du rectangle avec `rect:setOrigin(sf.Vector2f.new(30.5, 30.5))`. Vous pouvez ensuite modifier l’échelle de chaque contrôle sans décaler ce centre.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getOrigin` | — | `sf.Vector2f` | Pure. |
| `setOrigin` | `origin: sf.Vector2f` | — | — |
| `getSize` | — | `sf.Vector2f` | Pure. |
| `setSize` | `size: sf.Vector2f` | — | — |
| `getFillColor` | — | `sf.Color` | Pure. |
| `setFillColor` | `color: sf.Color` | — | — |
| `getOutlineColor` | — | `sf.Color` | Pure. |
| `setOutlineColor` | `color: sf.Color` | — | — |
| `getOutlineThickness` | — | `float` | Pure. |
| `setOutlineThickness` | `thickness: float` | — | — |
| `getLocalBounds` | — | `sf.FloatRect` | Pure. |
| `getGlobalBounds` | — | `sf.FloatRect` | Pure. |
| `draw` | `target: sf.RenderTarget`, `states: sf.RenderStates` | — | — |

## SpriteBase

**Hérite de :** `Engine.ControlBase`

Classe de base des contrôles UI texturés, exposant la texture, le rectangle source et la couleur de teinte.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `setTexture` | `texture: sf.Texture`, `resetRect: bool` | — | — |
| `getTexture` | — | `sf.Texture` | Pure. |
| `setTextureRect` | `rect: sf.IntRect` | — | — |
| `getTextureRect` | — | `sf.IntRect` | Pure. |
| `setColour` | `colour: sf.Color` | — | — |
| `getColour` | — | `sf.Color` | Pure. |
| `getSize` | — | `sf.Vector2f` | Pure. |
| `getLocalBounds` | — | `sf.FloatRect` | Pure. |
| `getGlobalBounds` | — | `sf.FloatRect` | Pure. |
| `getRenderStates` | — | `sf.RenderStates` | Pure. |
| `draw` | `target: sf.RenderTarget`, `states: sf.RenderStates` | — | — |
