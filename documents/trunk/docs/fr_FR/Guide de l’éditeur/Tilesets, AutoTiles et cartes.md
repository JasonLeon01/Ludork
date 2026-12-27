# Tilesets, AutoTiles et cartes

Créez des tilesets, des AutoTiles, des cartes ordinaires et des mondes composites, puis peignez des calques de tuiles et placez des acteurs interactifs et des lumières.

## Tilesets et AutoTiles

Ouvrez **Base de données → Données des tilesets** (`F7`) pour configurer les tilesets (onglet **Données des tilesets**) et les AutoTiles animés ou connectés (onglet **AutoTiles**). Rangez les images sources sous `Assets/Tilesets` ou `Assets/Autotiles`, et leurs définitions JSON dans le sous-répertoire `Data` correspondant.

Sélectionnez une définition, modifiez son `name` d’affichage et utilisez le bouton Parcourir à côté de **Nom du fichier** pour choisir son image source. La palette de la carte affiche `name` sur les onglets tandis que le nom du fichier JSON sert de clé interne : modifier `name` préserve les références, tandis que renommer la clé met à jour le `layerTileset` de toutes les cartes concernées (y compris celles non ouvertes), selon les [règles partagées d’enregistrement et d’annulation](<Page d’accueil, espace de travail et raccourcis.md#édition-et-enregistrement>).

![Onglet Données des tilesets montrant les propriétés de passage par tuile](../../../images/editor/tilesets-data.webp)

*En mode Passage, les ronds marquent les tuiles praticables et les croix les tuiles bloquées.*

![Onglet AutoTiles montrant la propriété de passage pour la ressource entière](../../../images/editor/auto-tile.webp)

*Les propriétés d’un AutoTile s’appliquent à la ressource entière plutôt qu’aux cellules affichées individuellement.*

### Modification des propriétés des tuiles

| Mode | Tileset ordinaire (par tuile) | AutoTile (ressource entière) |
|---|---|---|
| **Passage** | Un clic gauche bascule la praticabilité de la tuile. | Bascule la praticabilité de la ressource entière. |
| **Matériau** | Cliquez sur une tuile pour modifier ses [propriétés intégrées et son matériau facultatif](<Matériaux.md#créer-et-affecter>) avec ses surcharges de paramètres. | Un même jeu de réglages s’applique à tout l’AutoTile, y compris à chaque image de l’animation. |
| **4 dir.** | Un clic gauche bascule la praticabilité sur l’arête la plus proche du clic. | Sans objet. |

Dans la boîte de dialogue du matériau, **Effacer** retire le matériau personnalisé et ses surcharges de paramètres tout en conservant les quatre propriétés de surface intégrées ; **Tout réinitialiser** rétablit aussi leurs valeurs par défaut.

![Tuile 15 avec une opacité de 0,8, un blocage de la lumière de 0,4 et une intensité de réflexion de 0,3](../../../images/editor/tile-material.webp)

Dans un tileset ordinaire, `Shift+glisser gauche` copie les réglages de la tuile de départ sur chaque tuile traversée en une seule étape d’annulation : **Matériau** copie les quatre propriétés intégrées ainsi que la référence au matériau et ses surcharges de paramètres, **Passage** copie la praticabilité et **4 dir.** les quatre arêtes. Les AutoTiles ne prennent pas en charge ce pinceau par lot.

Devant un [miroir mural](<Matériaux.md#lacs-et-miroirs-muraux>), peignez les sols, tapis et motifs continus en tuiles, et placez sous forme d’acteurs les meubles ou éléments devant rester à l’endroit dans le reflet (armoires, statues, etc.).

> **Remarque :** modifier un tileset après la création des cartes peut changer le rendu des indices de tuiles existants. Déplacer un tileset ou modifier des chaînes de gameplay arbitraires ne réécrit pas automatiquement les chemins de chaînes codés en dur.

### Ordre des calques de la carte

Le JSON de carte exige un tableau de chaînes `layerOrder` définissant la séquence de référence pour le dessin et le traitement des acteurs, tandis que `layers` et `actors` sont des dictionnaires indexés par ces noms et maintenus synchronisés par l’éditeur. Le chargement des cartes ordinaires et des cartes enfants chargées en streaming rejette les références de calque absentes ou dupliquées, les calques absents de `layerOrder` et les groupes d’acteurs dont le calque est absent de `layerOrder`. Le chargement ne déduit jamais l’ordre des calques de l’ordre des clés JSON.

Un projet sans tileset peut créer des cartes ordinaires, des cartes enfants de monde et des calques. Un calque dont le champ `layerTileset` est vide peut accueillir des acteurs et des AutoTiles.

![Éditeur de carte avec les onglets de calque au-dessus du canevas et une palette de tuiles à droite](../../../images/editor/tile-layers.webp)

*Sélectionnez un onglet de calque au-dessus du canevas pour peindre depuis la palette de tuiles ; les icônes en forme d’œil basculent la visibilité des calques.*

## Liste des cartes et mondes composites

La **Liste des cartes** affiche les cartes ordinaires et les mondes composites. Une ligne de monde affiche le `worldName` de `_world.json` et se déplie pour lister les cartes enfants directes par leur `mapName` modifiable (`_world.json` reste masqué).

Dans la liste, sélectionnez une carte ordinaire ou une carte enfant et appuyez sur **Espace** ou **Entrée** pour ouvrir **Modifier la carte**. Sur la ligne d’un monde, ces touches ouvrent les **Propriétés de la carte du monde**.

Utilisez **Propriétés de la carte du monde** pour changer `worldName` et **Renommer la carte du monde** pour renommer le dossier et les chemins du runtime. Chaque enfant enregistre son propre **Nom de la carte** afin de rester utilisable seul ; sélectionnez un monde pour ouvrir son panneau de composition et utilisez les menus contextuels pour créer chaque type de ressource.

### Ordre, imbrication et déplacement des cartes

- **Ordre visuel (`_info.json`) :** la Liste des cartes reflète `Data/Maps/_info.json` (premier niveau) et le `_info.json` de chaque monde (enfants). L’imbrication est purement organisationnelle, sans effet sur le runtime. Faites glisser une ligne vers le bord supérieur ou inférieur d’une autre ligne pour la réordonner, ou sur son centre pour l’imbriquer dessous (les lignes imbriquées se déplacent avec leur parent). Les mondes restent au premier niveau et ne peuvent pas être imbriqués. Les cartes non listées apparaissent en dernier, par ordre de nom de fichier ; les entrées obsolètes sont supprimées. Le réordonnancement marque le projet comme modifié (hors Annuler/Rétablir).
- **Entrer dans un monde ou en sortir :** faire glisser une carte ordinaire sur un monde (ou parmi ses lignes) déplace cette carte et ses enfants imbriqués dans le dossier du monde ; faire glisser un enfant vers le premier niveau ou un autre monde l’en sort. Les cartes déplacées arrivent non placées, et quitter un monde supprime tout placement.
  - Le déplacement met à jour les références reconnues et insère une barrière d’annulation. Les déplacements sont rejetés en cas de collision de nom à destination, de conflit de tag d’acteur dans le monde de destination, ou de références actives vers une carte entrant dans un monde (les enfants non placés ne peuvent pas être des destinations du runtime).
- **Créer, copier, renommer et supprimer :** utilisez la Liste des cartes (pas l’Explorateur de fichiers, qui préserve la hiérarchie `Data/Maps`) pour créer, supprimer ou déplacer des cartes entre le premier niveau et les mondes. Copier un enfant attribue de nouveaux tags de carte d’acteur sans placer la copie.
  - Le renommage met à jour les références reconnues (voir [Paramètres du projet et organisation des ressources](<Paramètres du projet et organisation des ressources.md>)) ; les mises à jour automatiques des références, des placements et de l’ordre des calques insèrent des barrières d’annulation dans les historiques distincts du monde et des enfants. Supprimer un monde met à la corbeille l’intégralité de son répertoire enregistré (manifeste, enfants et autres fichiers) ; voir [suppression et récupération des ressources](<Page d’accueil, espace de travail et raccourcis.md#explorateur-de-fichiers-et-arbre-des-références>).

### Composition d’un monde

![Panneau de composition du monde avec les vignettes des cartes enfants et les cartes placées](../../../images/editor/world-map.webp)

*Les vignettes des cartes enfants affichent les coordonnées de placement à côté de l’aperçu du canevas combiné.*

- **Placer et retirer :** faites glisser un enfant non placé sur le canevas du monde pour le placer, faites glisser un enfant placé pour le repositionner, et appuyez sur `Delete` / `Backspace` (ou utilisez son menu contextuel) pour le retirer. Chaque modification de placement constitue une étape Annuler/Rétablir.
- **Chevauchements et limites :** les chevauchements temporaires sont permis pendant l’agencement ou le redimensionnement d’une carte enfant, mais l’enregistrement échoue tant que tous les chevauchements ne sont pas résolus. Les violations de limites et d’ordre des calques sont rejetées immédiatement pendant l’édition, et le redimensionnement ne peut pas pousser un enfant hors du monde. Retirez le placement d’un enfant et enregistrez avant de supprimer son fichier. Les tags d’acteur doivent être uniques dans tout le monde, et les fichiers ordinaires non JSON sont ignorés.
- **Priorité de clic :** le placement sélectionné se dessine au-dessus des placements frères qui le chevauchent dans chaque calque et prend la priorité de clic, ce qui permet de le dégager en le faisant glisser ; sinon, le dernier placement a la priorité. Vous pouvez aussi faire glisser un enfant occulté depuis la liste des cartes enfants vers le canevas.
- **Navigation :** faites défiler ou déplacez le canevas, et zoomez avec `Ctrl+molette` (Windows/Linux) ou `Command+molette`/pincement (macOS). Voir [Aperçus de carte et de monde](<../PreviewHost/Aperçus de carte et de monde.md>).

### Valeurs par défaut des nouvelles cartes et propriétés de la carte

La création d’une carte ordinaire ou d’un enfant de monde préremplit **Propriétés de la carte** (dimensions, lumière ambiante, BGM/BGS et filtres, paramètres de brouillard et panorama) sous forme de copies indépendantes de la carte modifiée le plus récemment, en attribuant de nouveaux noms de fichier et de carte par défaut.

Les modifications de la session en cours (y compris les modifications non enregistrées et Annuler/Rétablir) ont la priorité sur l’heure de modification des fichiers, tandis que le seul fait d’ouvrir ou d’enregistrer ne modifie pas l’ordre des modifications. Sans carte existante, les valeurs par défaut standard s’appliquent.

Réduire une carte supprime les tuiles situées hors de ses nouvelles limites. Si des acteurs se retrouvent hors limites, l’éditeur indique leur calque, leur tag et leurs coordonnées, y compris sur les calques masqués. Confirmez pour les supprimer avec leurs valeurs d’instance personnalisées, ou annulez pour conserver la carte. Une seule annulation rétablit les dimensions, les tuiles et les acteurs.

- **Lumière ambiante :** cliquez sur le bouton d’échantillon (affichant l’ARGB et un damier pour la transparence) pour choisir une couleur.
- **Audio et panorama :** cliquez sur le bouton Parcourir à côté de BGM, BGS ou **Panorama** (conventionnellement dans `Assets/Panoramas`) pour sélectionner un fichier, ou choisissez **Effacer** pour le retirer, puis confirmez. **Propriétés de la carte du monde** configure un panorama global de la même manière. Les boutons de lecture permettent d’écouter les fichiers sources BGM et BGS. Cliquez sur la miniature du panorama pour ouvrir l’image entière. Voir [Rendu du panorama](<../Scripts Lua et Blueprint/Gameplay par défaut/Ressources, audio, vidéo et effets.md#shaders-brouillard-et-transitions>).

## Brouillard

**Propriétés de la carte** et **Propriétés de la carte du monde** partagent des paramètres **Brouillard** identiques (activez le brouillard pour révéler les contrôles). Le GPU génère le motif de bruit procéduralement en coordonnées du monde, sans image de ressource requise, si bien que le déplacement et le zoom ne fixent pas le brouillard à l’écran. Les mondes peuvent combiner un brouillard global et un brouillard de région enfant sans raccord visible aux frontières des régions.

| Paramètre | Signification | Valeur par défaut standard |
|---|---|---|
| **Activé** | Indique si la carte affiche du brouillard. | Désactivé |
| **Couleur** | Teinte RGBA et alpha. | Blanc, entièrement opaque |
| **Densité** | Couverture du brouillard (`0–1`). | `0.5` |
| **Échelle** | Taille du motif en pixels de carte (des valeurs plus petites produisent des amas de nuages plus petits). | `256` |
| **Vitesse X / Y** | Vitesse de dérive en pixels de carte par seconde. | `15` / `15` |
| **Turbulence** | Variation du motif (`0–1`). | `0.5` |
| **Graine** | Entier positif ou nul choisissant un motif reproductible. | `0` |

La densité contrôle la couverture et l’alpha de la couleur contrôle l’opacité ; un brouillard noir assombrit la scène tout en préservant la variation de densité. Par exemple, la carte fournie `Map_02` utilise le noir `(0, 0, 0, 128)` avec une densité `0.5`, une échelle `128`, une vitesse `[15, 15]` et une turbulence `0.8`.

Voir [Options de la fenêtre d’affichage](<../PreviewHost/Aperçus de carte et de monde.md#options-de-la-fenêtre-daffichage>) pour les contrôles d’aperçu et [Ressources de carte et de carte du monde](<Paramètres du projet et organisation des ressources.md#ressources-de-carte-et-de-carte-du-monde>) pour le schéma JSON.

## Calques et peinture

Le mode tuile permet de créer, renommer, réordonner, copier, coller et supprimer des calques.

Les nouveaux calques utilisent le premier tileset disponible. Changer d’onglet à la souris ou au clavier permet de parcourir la palette sans modifier la carte. Pour peindre avec un autre tileset, faites un clic droit sur son onglet et choisissez **Associer au calque actif**. Si le calque contient des tuiles ordinaires, l’éditeur demande confirmation. Ces tuiles conservent leurs indices, ce qui peut modifier leur apparence et les règles de passage.

Sur un calque sans tileset, le premier tracé ou remplissage réussi de tuiles ordinaires associe le tileset du pinceau. Annuler cette opération rétablit les cellules et retire cette association. Effacer ou peindre des AutoTiles ne modifie pas l’association.

- **Visibilité :** chaque onglet de calque affiche son nom à gauche et un interrupteur de visibilité à droite. Un clic sur l’œil ne change pas le calque actif. La visibilité fait partie des données de carte enregistrées ; les calques masqués ne sont pas dessinés et sont en lecture seule. **Vue d’ensemble** affiche tous les calques visibles à pleine luminosité ; sélectionner un seul calque atténue les autres sans changer l’ordre de dessin.
- **Sélection du pinceau :** sélectionnez une tuile, une région de plusieurs tuiles ou un AutoTile dans la palette. Cliquer à nouveau sur une tuile ordinaire sélectionnée seule efface la sélection ; sans sélection, le pinceau efface. Le zoom et le déplacement ne modifient jamais les données de carte.

| Geste | Action de peinture |
|---|---|
| `Glisser gauche` | Peindre en continu (les sélections de plusieurs tuiles placent le motif complet à chaque position). |
| `Shift+glisser gauche` | Remplir le rectangle délimité, en répétant les motifs multi-tuiles depuis le coin supérieur gauche et en rognant aux limites. |
| `Shift+clic gauche` | Peindre une seule cellule. |
| `Clic droit` | Prélever la cellule cliquée. |
| `Alt+clic gauche` (`Option+clic gauche` sur macOS) | Remplir par diffusion la région 4-connexe dont les valeurs de tuile et d’AutoTile correspondent à la cellule cliquée (fonctionne avec les motifs multi-tuiles, les AutoTiles et l’effacement). |

Chaque trait de pinceau, rectangle ou remplissage par diffusion constitue une étape d’annulation. Enregistrer pendant un trait commence une nouvelle étape d’annulation pour la peinture suivante ; Annuler ou Rétablir met fin au trait actif jusqu’à ce que le bouton de la souris soit enfoncé à nouveau.

## Lumières et acteurs

En mode acteur, placez et déplacez des instances de Blueprint. Dans **Infos acteur**, choisissez l’acteur ou l’un de ses composants pour surcharger ses valeurs sur cette instance. Pour régler le rayon d’une seule torche, sélectionnez son [composant Light](<Composants d’acteur/Light.md>). Les valeurs par défaut du Blueprint restent inchangées.

![Les quatre propriétés de surface intégrées au-dessus du matériau Poison dans Infos acteur](../../../images/editor/actor-mode.webp)

*Dans **Infos acteur**, développez **Propriétés de surface** pour régler `lightBlock` sur l’instance sélectionnée. Rétablissez ce champ pour reprendre la valeur du Blueprint sans changer les autres champs.*

### Sélection et modification des acteurs

L’édition de projet prend en charge la sélection d’un ou plusieurs acteurs sur le calque actif d’une carte ordinaire ou d’un enfant de monde ouvert indépendamment (le Débogage en direct ne prend en charge que la sélection unique).

| Emplacement et geste | Comportement de sélection |
|---|---|
| **Organiseur du monde :** clic simple | Remplacer la sélection par cet acteur. |
| **Organiseur du monde :** `Ctrl+clic` (`Command+clic` sur macOS) | Basculer cet acteur. |
| **Organiseur du monde :** `Shift+clic` | Sélectionner la plage depuis l’ancre de sélection (`Ctrl/Command+Shift` ajoute la plage). |
| **Organiseur du monde :** clic sur l’acteur d’un autre calque ou sur une ligne de calque | Changer de calque et sélectionner cet acteur, ou effacer la sélection sur une ligne de calque. |
| **Carte :** clic simple sur un acteur sélectionné | Conserver la sélection groupée, prête à être glissée. |
| **Carte :** clic simple sur un acteur non sélectionné | Remplacer la sélection par cet acteur. |
| **Carte :** `Shift+clic` / `Ctrl/Command+clic` | Ajouter / basculer cet acteur. |

- **Seuils des gestes :** les clics avec modificateur sur la carte s’appliquent au relâchement ; un déplacement d’au moins `4` pixels d’écran indépendants de l’appareil sur l’un ou l’autre axe déclenche un glisser et annule le clic. Les glissers avec modificateur doivent commencer sur un acteur déjà sélectionné, sinon le geste entier est ignoré. Avec plusieurs acteurs sélectionnés, un clic simple sur un espace vide de la carte efface la sélection sans placer d’instance ; sinon, le placement normal s’applique. Changer de carte ou quitter le mode acteur efface la sélection.
- **Sélection multiple dans Infos acteur :** seules les propriétés communes à tous les acteurs sélectionnés, aux types et règles d’édition compatibles, sont affichées (y compris les enfants communs des structures, composants, listes et dictionnaires). Les valeurs reflètent les valeurs par défaut héritées et les surcharges, et affichent **Sélection multiple** là où les valeurs diffèrent. Modifier un sous-champ (comme le X d’un vecteur) ne met à jour que ce sous-champ dans tout le groupe. Les propriétés dépendantes ne sont modifiables que si leur condition est vraie pour chaque acteur sélectionné. Un composant doit avoir le même nom et le même type sur tous les acteurs sélectionnés. Pour les sprites instanciés, la liste est modifiable uniquement si `texture` et `instances` sont identiques. Pour modifier les paramètres partagés, les matériaux et les valeurs des paramètres doivent aussi être identiques.
- **Restrictions de la sélection multiple :** le tag est en lecture seule. Le champ Blueprint affiche une référence partagée avec les commandes **Ouvrir** et **Localiser**, ou la mention **Sélection multiple**. L’ajout et le retrait d’entrées ainsi que le changement de type sont désactivés dans les conteneurs. **Tout réinitialiser** est disponible si un champ modifiable commun de l’acteur ou d’un composant partagé possède une surcharge, quelle que soit la ligne sélectionnée. Chaque acteur retrouve ses propres valeurs par défaut pour les champs communs. Les autres surcharges sont conservées. Si une modification échoue, toute la sélection conserve ses valeurs précédentes.

### Déplacement et transformation des acteurs

| Geste | Effet de transformation |
|---|---|
| `Glisser gauche` sur un acteur sélectionné | Déplacer le groupe du même delta de grille ; s’arrête aux bords de la carte en préservant les décalages relatifs (rejeté si le groupe ne peut pas tenir). |
| `Ctrl+glisser gauche` (`Command+glisser gauche` sur macOS) | Ajuster `defaultTranslation` en continu en pixels de carte sans changer de cellule de grille. |
| `Alt/Option+glisser gauche` | Ajuster le `defaultOrigin` de chaque acteur en coordonnées locales (en tenant compte de la rotation et de l’échelle ; l’image se déplace à l’opposé du glisser ; indisponible si un axe d’échelle est nul). Prioritaire sur `Ctrl/Command`. |
| `Ctrl/Command+molette` ou `Command+pincement` (macOS) | Mettre `defaultScale` à l’échelle (en préservant les rapports et les signes des axes, y compris les axes nuls ; `×1.1` par cran de molette, continu au pincement). Zoome la carte s’il n’existe aucune sélection modifiable éligible ; le pincement sans modificateur zoome toujours. |
| `Alt/Option+molette` ou `Option+pincement` (macOS) | Ajuster `defaultRotation` autour de l’origine de chaque acteur (`+15°` par cran de molette, `+18°` par `0.1` de pincement ; positif/vers l’extérieur = sens horaire, négatif/vers l’intérieur = sens antihoraire). Prioritaire sur `Ctrl/Command` ; revient au comportement de la fenêtre d’affichage sans sélection éligible. |

Ces raccourcis de transformation ne s’appliquent pas en Débogage en direct. Un glisser de groupe complet, une modification par lot, une réinitialisation, une suppression ou un collage constitue une étape d’annulation ; les ajustements consécutifs à la molette ou au pincement sur la même propriété et la même sélection fusionnent en une seule étape jusqu’à ce que la sélection, la carte, le calque ou le mode change, ou que le projet soit enregistré.

### Copie et suppression des acteurs

Copiez ou supprimez la sélection depuis le menu contextuel de l’Organiseur du monde ou de la carte, ou appuyez sur `Ctrl/Command+C` et `Delete`/`Backspace`. Un clic droit sur un acteur sélectionné préserve le groupe ; un clic droit sur un acteur non sélectionné le sélectionne d’abord seul.

Collez via le menu contextuel de la carte ou `Ctrl/Command+V` sur la cellule de grille du pointeur. L’acteur principal s’ancre sur cette cellule tandis que les autres acteurs copiés conservent leurs décalages relatifs. Le collage cible le calque actif, préserve les surcharges d’instance, génère des tags uniques pour la carte ou le monde et sélectionne le groupe collé. Le collage échoue pour tout le groupe si une cellule cible est hors limites, est occupée ou reçoit deux acteurs. Les surcharges doivent aussi être compatibles avec les Blueprints actuels. Un composant supprimé, un rectangle de sprite hors de l’atlas ou une référence circulaire entre acteurs enfants bloque le collage. **Annuler** et **Rétablir** vérifient aussi ces dépendances avant de modifier la carte.

Voir [Assistance acteurs et calques](<../PreviewHost/Aperçus de carte et de monde.md#aides-pour-les-acteurs-et-les-calques>) pour les acteurs invisibles, l’atténuation des calques et les surcouches de portée des lumières.

### Décalage de la lumière et occlusion

- **Position de l’Emitter :** `LightComponent.lightOffset` est mesuré depuis le centre des limites locales de l’acteur et suit la transformation complète de l’acteur (rotation et échelle). Pour une torche murale, placez le décalage sur la flamme, côté pièce du mur, car le moteur de rendu ne déplace pas les Emitter vers les cellules praticables voisines.
- **Blocage de la lumière (`lightBlock`) :** utilise `surfaceProperties.lightBlock` sauf si un graphe de matériau fournit `Surface.LightBlock`, multiplié par l’alpha final du pixel. Sur une distance d’un `CellSize`, `0` laisse passer toute la lumière et `1` la bloque entièrement ; l’atténuation se cumule avec la distance (à `0.5`, environ `0.707`, `0.5` et `0.25` de la lumière traverse respectivement une demi-cellule, une cellule et deux cellules).
- **Auto-occlusion :** un acteur qui émet de la lumière est exclu des occludeurs dynamiques uniquement pour sa propre lumière — il occulte les autres lumières, tandis que les tuiles et les autres acteurs à la même position occultent normalement. Séparez les murs et les torches en acteurs distincts afin que l’exclusion de la torche n’exclue pas le mur.

### Tags de carte dans un monde

Créer ou coller un acteur dans un enfant de monde préfixe son tag par défaut par `<child-file-stem>.` et impose l’unicité dans l’ensemble du monde. Renommer un enfant ou un monde ne réécrit pas les tags existants ou personnalisés. Copier un enfant réécrit les tags copiés en `<new-child-stem>.<old-tag-body>` et met à jour les clés `BPClassVarChanged` correspondantes.

## Cartes cibles

Le champ de fichier `startMap` et le sélecteur du nœud Blueprint Transfer partagent la même arborescence de cartes :

- **Sélection d’un monde :** enregistre `<WorldFolder>/_world.json` avec des coordonnées en cellules du monde.
- **Sélection d’un enfant placé :** enregistre `<WorldFolder>/<ChildFile>.json` avec des coordonnées locales à l’enfant, converties en coordonnées du monde au runtime.
- **Enfants non placés :** visibles dans l’arborescence mais ne peuvent pas être sélectionnés comme destinations du runtime.

Le sélecteur Transfer et la fenêtre **Modifier l’itinéraire de déplacement** affichent les acteurs des calques visibles des cartes ordinaires et des cartes enfants. La grille, les repères de position et les itinéraires se superposent à l’aperçu.

## Débogage en direct

Avec Lancer en **Fenêtre indépendante** et le [Débogage en direct](<Exécution, débogage et empaquetage.md#débogage-en-direct>) activé, le panneau de carte suit la carte ordinaire ou l’enfant de monde où se trouve le joueur ; voir cette section pour les opérations autorisées et les limites d’enregistrement.
