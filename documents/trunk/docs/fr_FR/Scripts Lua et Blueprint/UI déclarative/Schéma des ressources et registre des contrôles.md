# Schéma des ressources UI

Les ressources de l’UI déclarative sont des documents JSON sous `Data/UI` qui définissent les hiérarchies de contrôles, les Slots de disposition, les chronologies d’animation et les propriétés statiques. Cette page précise le schéma des ressources, les règles des clés de ressources et le contrat de sérialisation JSON propre à chaque contrôle.

## Clé et structure d’une ressource

Une ressource UI déclare `type = "uiAsset"` sans champ de version de schéma ; les champs inconnus sont rejetés. Son unique identité est son chemin à casse exacte relatif à `Data/UI`, avec des barres obliques et sans extension (par exemple, `Title.json` a pour clé `Title`, et `Parts/Shared/WindowChrome.json` a pour clé `Parts/Shared/WindowChrome`).

- **Restrictions sur les clés** : les clés ne peuvent pas être absolues ni contenir de barres obliques inverses, de segments vides, de `.`, de `..`, d’extensions de fichier ou de préfixes répétés (`Assets/`, `UI/`, `Data/UI/`). Chaque segment de chemin doit être dépourvu de points afin que le module Lua généré dispose d’un chemin `require` sans ambiguïté. Les espaces, les traits d’union et les noms Unicode sont pris en charge.
- **Champs de premier niveau** : le document racine contient `designSize`, `palette` et un unique nœud `root`, avec un tableau `animations` optionnel. Ni les ressources ni les nœuds ne stockent d’UUID.
- **Identifiants des contrôles système** : les contrôles système utilisent le chemin runtime canonique de la classe liée (comme `Engine.Canvas` ou `Engine.FunctionalPlainText`) ; toute autre valeur est rejetée comme contrôle inconnu.
- **Ressources de projet imbriquées** : les ressources imbriquées se comportent comme des boîtes noires — le nœud parent ne déclare que le `controlId` de projet, le `name` et le `slot` parent, sans surcharge interne ni `children`. La ressource référencée doit définir `palette.exposed = true`, et les cycles d’imbrication directs ou indirects sont invalides.

Chaque nœud suit le schéma suivant :

| Champ | Contrat |
|---|---|
| `name` | Identité de nœud propre à la ressource, clé de référence générée et nom de recherche natif ; unique au sein de la ressource. L’identité complète est `(assetKey, name)`. |
| `controlId` | Chemin canonique de la classe native depuis la racine du module pour un contrôle système, ou `Project:<relative-key>`. |
| `properties` | Valeurs statiques appartenant au schéma du contrôle. |
| `slot` | Propriétés de disposition appartenant au parent ; omis sur le nœud racine. |
| `editor` | Valeurs réservées à la conception, comme `previewText`. |
| `children` | Nœuds enfants ordonnés ; l’ordre de la liste départage les nœuds dont les ordres d’empilement sont égaux. |

## Chronologies d’animation

Une ressource peut inclure un tableau `animations` définissant des chronologies d’images clés linéaires :

- **Champs d’une entrée** : chaque animation spécifie un `name` non vide (unique par cible), un `target` obligatoire (`null` pour une animation Global, ou un nom de nœud propre à la ressource), une `duration` positive, un `pivot` normalisé optionnel (par défaut `[0.5, 0.5]`) et un objet `tracks`. Une cible peut référencer le nœud d’une ressource imbriquée directe, jamais un nœud à l’intérieur de cette ressource imbriquée.
- **Pistes et images clés** : `tracks` accepte `translation`, `rotation`, `scale` et `colour`. Chaque piste présente est un tableau non vide d’images clés en losange `{ "time": number, "value": ... }` aux temps finis et strictement croissants dans `0..duration`. Les vecteurs utilisent deux nombres finis (`scale` doit être positif ou nul), et `colour` utilise quatre canaux RGBA entiers dans `0..255` interpolés indépendamment. Les pistes absentes utilisent l’identité ; les pistes à une seule clé restent constantes ; les temps hors de la plage couverte par les clés conservent la première ou la dernière valeur ; l’interpolation est linéaire.
- **Pivot de l’image.** Pour un contrôle `Image`, le `pivot` est relatif à la région de texture sélectionnée ou à la texture entière si `textureRect` est absent. Conservez `[0.5, 0.5]` pour animer l’image autour de son centre quelle que soit l’échelle d’affichage. L’[origine](<../Modules globaux et Core/Core Modules/Engine/Contrôles de mise en page et d’image.md#image>) du contrôle (`origin`) s’exprime en pixels logiques locaux.
- **Composition des transformations** : `translation` ajoute un décalage local après la disposition, `rotation` ajoute un incrément d’angle local, `scale` multiplie l’échelle déclarée ou issue de la disposition, et `colour` multiplie les canaux RGBA déclarés du sous-arbre. Les transformations se composent autour des limites locales et du pivot de la cible sans modifier la position, la rotation, l’échelle et l’origine de la disposition, ni les données de Slot, ce qui empêche l’accumulation de décalages lors du recalcul de disposition. Le rendu, les limites absolues et le test de clic partagent cette transformation composée, et `Canvas` applique la couleur du sous-arbre une seule fois à sa limite de composition.
- **Imbrication et maintenance dans l’éditeur** : une ressource imbriquée n’exporte que ses animations Global ; une animation parente de même nom ciblant ce nœud imbriqué surcharge cette instance (voir [Lecture des animations](<Contrat du runtime.md#lecture-des-animations>)). Dans l’éditeur, renommer un nœud met à jour ses cibles d’animation, supprimer un nœud retire les animations ciblant son sous-arbre, et dupliquer un nœud copie et recible ses animations.

## Slots et clés de ressources

L’adaptateur du parent détermine la politique des enfants et le type de Slot : un parent Canvas fournit les ancres, les décalages, l’alignement, la taille automatique et l’ordre d’empilement, tandis qu’un parent List fournit le placement en liste et rejette les champs de Slot Canvas.

- **Limites des Slots Canvas et alignement du texte** : les Slots Canvas positionnent les limites locales d’un contrôle, y compris tout décalage non nul des limites locales. Le `lineAlignment` du texte aligne les lignes à l’intérieur des limites du texte, tandis que l’`alignment` du Slot positionne ces limites dans le parent — ce qui permet à un texte aligné à droite, dans un Slot aligné à droite et à taille automatique, de s’étendre vers la gauche sans déplacer son bord droit.
- **`Engine.ScrollBox`** : un contrôle de disposition à enfants multiples utilisant des Slots List avec `size` et `windowSkin` sérialisés. Le contrôle natif gère le défilement, les indicateurs et la découpe.
- **`Engine.WrapBox`** : un contrôle de disposition à modèle unique utilisant des Slots List avec les champs sérialisés `size` (limites de disposition disponibles), `count` (entier positif ou nul, par défaut `1`) et `spacing` (vecteur de deux nombres, par défaut `[0, 0]`). Son unique enfant utilise `slot: {}` et peut posséder un sous-arbre. Les instances s’écoulent de gauche à droite et passent à la ligne selon la largeur ; un espacement négatif n’est valide que si les pas de placement restent positifs. Un modèle vide ou `count = 0` ne produit aucun contrôle répété. Les noms de nœuds restent propres à la ressource et uniques, tandis que les références de la View générée s’arrêtent à la limite du WrapBox — accédez aux instances du runtime via son API `get(i)` indexée à partir de 1.

Les références de ressources suivent des formats canoniques stricts :

- **Fichiers de ressources** : chemins logiques à casse exacte commençant par `/Game/Assets/`, avec des barres obliques et les extensions de fichier.
- **`textConfig`** : chemin sans extension relatif à `Data/TextConfigs`, sans préfixe de répertoire.
- **`opacityCurve` et `gradientCurve`** : clés sans extension relatives à `Data/Curves`. L’opacité exige une courbe scalaire `curve` ; le dégradé de texte exige une courbe à quatre composantes `vector4Curve`, et `gradientCurve` ne peut pas être vide lorsque `gradientEnabled` vaut `true`.
- **`shader`** : lorsqu’un contrôle déclare cette propriété, toute valeur non vide doit désigner un fichier existant sous `/Game/Assets/Shaders/`.
- **Formes rejetées** : les chemins absolus natifs, `Assets/...`, les chemins relatifs à une catégorie, les barres obliques inverses, les segments de remontée et les préfixes d’alias sont invalides.

Les contrôles de texte brut stockent la police, la taille des caractères, le style, l’espacement, l’alignement, le contour, la lueur et le dégradé directement sur le nœud. `textConfig` est optionnel pour les styles de texte partagés ou spécialisés ; lorsqu’il n’est pas vide, l’éditeur désactive les champs de style intégrés et le runtime utilise le TextConfig. Le texte enrichi peut aussi référencer un TextConfig pour des styles de balises nommés.

## Contrat de sérialisation des contrôles

Cette section définit le contrat des champs JSON et les types runtime requis pour les contrôles spécialisés. Pour le rôle général des contrôles, les politiques des enfants et l’ensemble complet des propriétés du panneau Détails, voir [Contrôles UI dans la palette](<../../Guide de l’éditeur/Contrôles UI de la palette.md>). Seules les ressources avec `palette.exposed = true` apparaissent comme contrôles de projet.

| Contrôle | Champs sérialisés et valeurs par défaut | Notes et API runtime |
|---|---|---|
| `Engine.ListView` | `childScrollingEnabled` (booléen, par défaut `false`). | Également assignable au runtime. Voir [ListView](<../Modules globaux et Core/Core Modules/Engine/Contrôles de mise en page et d’image.md#listview>). |
| `Engine.Window` | `size`, `windowSkin`, `repeated`, `colour` (RGBA, par défaut `[255, 255, 255, 255]`). | Réduisez l’alpha de `colour` dans le JSON pour des cadres translucides. |
| `Engine.Image`, `Engine.FunctionalImage` | `drawAs` : `"Image"` (par défaut) ou `"Tile"`. | Les setters du runtime exigent `Engine.ImageDrawAs`. Voir [Image](<../Modules globaux et Core/Core Modules/Engine/Contrôles de mise en page et d’image.md#image>). |
| `Engine.EmitterView` | `particle` (clé sans extension sous `Data/Particles`, par défaut `""`), `size` (`[100, 100]`), `anchor` (`[0.5, 0.5]`), `autoPlay` (`true`). | N’accepte aucun enfant ; utilise le Slot, l’ordre et la découpe du parent. Les particules GPU s’exécutent dans le domaine logique du Canvas englobant ; `getEmitter()` expose la lecture. Les Views masquées ou non montées se figent, la libération met fin à la lecture et changer de Canvas réinitialise le domaine de coordonnées. Voir [Particules communes](<../../Guide de l’éditeur/Particules communes.md>). |
| `Engine.Button` | `texture`, `textureRect` optionnel, `colour`, `hoverColour`, `pressedColour`, `gamepadButton` (nom logique comme `"X"`, par défaut `""`), `gamepadLongPress` (`false`). | Voir [Button](<../Modules globaux et Core/Core Modules/Engine/Valeurs du runtime et contrôles fonctionnels.md#button>). |
| `Engine.ProgressBar` | `size`, `progress`, `backgroundColor`, `fillColor`, `backgroundTexture` (`""`), `fillTexture` (`""`), `backgroundTextureRect` et `fillTextureRect` optionnels. | Une texture vide dessine une couleur unie ; les valeurs non vides utilisent des chemins `/Game/Assets/...`. Les rectangles optionnels utilisent `[x, y, width, height]` en pixels source (`null`/omis utilise l’image entière). L’arrière-plan remplit le contrôle ; la progression rogne le remplissage de gauche à droite. Les couleurs teintent leur calque (`[255, 255, 255, 255]` préserve les couleurs de l’image). Voir [ProgressBar](<../Modules globaux et Core/Core Modules/Engine/Contrôles UI interactifs et déclaratifs.md#progressbar>). |
| `Engine.TextBox` | `size`, `windowSkin`, `text`, les propriétés standard de texte brut et `previewText` réservé à l’éditeur. | N’accepte aucun enfant. Voir [TextBox](<../Modules globaux et Core/Core Modules/Engine/Contrôles UI interactifs et déclaratifs.md#textbox>). |
| `Engine.TabView` | `size`, `windowSkin`, `items: string[]` non vide réservé à la construction, et styles de texte intégrés ou `textConfig` optionnel. | N’a ni enfants ni Slot. Avant la première image visible, le Controller fournit les libellés localisés et lie la sélection (voir [TabView](<../Modules globaux et Core/Core Modules/Engine/Contrôles UI interactifs et déclaratifs.md#tabview>)). `selectedIndex` et les tables d’indications de touches sont réservés au runtime ; `tabCount` est rejeté. |
| `Engine.CharacterView` | `size`, `texture`, `textureRect` optionnel, `characterScale`, `animatable`, `switchInterval`, `surfaceProperties` (objet facultatif, par exemple `"surfaceProperties": { "opacity": 0.7 }`), `material` (`""` ou `Data/Materials/...json`), `materialParameters` (dictionnaire de données pures indexé par des chaînes), `colour`. | N’accepte aucun enfant. Prend en charge le recadrage, l’animation, l’ajustement à l’échelle de l’acteur, le dessin du matériau et des limites fixes. Voir [CharacterView](<../Modules globaux et Core/Core Modules/Engine/Contrôles de mise en page et d’image.md#characterview>). |

La validation complète vérifie chaque surcharge de `materialParameters` du contrôle `Engine.CharacterView` par rapport aux paramètres déclarés du matériau référencé, en contrôlant l’identifiant, le type, le nombre de composantes (par exemple, deux nombres pour un `vec2`) et les bornes numériques. Toute surcharge de texture non vide doit désigner un fichier existant sous `/Game/Assets/` à la casse exacte ; le matériau par défaut (`material = ""`) n’accepte aucune surcharge, omettez donc `materialParameters` ou indiquez `{}`.

L’éditeur s’appuie sur la déclaration actuelle du matériau (modifications non enregistrées comprises), la validation en ligne de commande lit les fichiers sur disque, et la validation limitée à la structure ignore ces contrôles. Dans un projet modifiable, la validation complète exige les fichiers source `.json` des matériaux, particules, courbes et configurations de texte référencés : les fichiers chiffrés `.ldc` produits lors de l’empaquetage ne peuvent pas les remplacer.
