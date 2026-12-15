# Matériaux

Créez des matériaux 2D dans un graphe de nœuds visuel pour contrôler la couleur des sprites, l’alpha, l’émission locale, la réponse à l’éclairage de la scène, le blocage de la lumière, l’intensité de réflexion et le déplacement des sommets. Les acteurs, les contrôles `CharacterView`, les tuiles, les AutoTiles et les calques de tuiles référencent des ressources de matériau sous `Data/Materials`.

Chaque acteur, contrôle `CharacterView`, tuile ou AutoTile accepte un matériau personnalisé facultatif. Lorsque `material` est vide (`""`), la surface affiche sa texture d’origine sous l’éclairage de la scène, sans émission, reflet, blocage de la lumière ni déplacement des sommets. Développez **Propriétés de surface** (`surfaceProperties`) pour régler les quatre propriétés de surface intégrées ci-dessous, qui restent actives lorsque vous changez ou effacez le matériau :

| Propriété | Défaut | Plage | Effet |
|---|---|---|---|
| `hue` | `0` | `[-360, 360]` | Décale la teinte de la couleur de base finale, en degrés. |
| `opacity` | `1` | `[0, 1]` | Multiplie l’alpha final. À `0`, la surface est transparente. |
| `lightBlock` | `0` | `[0, 1]` | Détermine la part de lumière bloquée par la surface. |
| `lightingWeight` | `1` | `[0, 1]` | Dose l’éclairage de la scène, de `0` (aucun) à `1` (complet). |

## Créer et affecter

Créez un matériau partagé sous `Data/Materials` avec **Nouveau matériau** dans l’explorateur de fichiers ou le menu **Fichier**. Double-cliquez sur une ressource `.json` pour la modifier. Dans un Blueprint d’acteur, le champ de matériau vide permet aussi de créer un matériau. Lorsqu’un matériau est affecté, utilisez le bouton d’ouverture à côté du champ pour le modifier.

Dans les [champs de ressources des Blueprints](<Blueprints, fonctions communes et acteurs.md#aperçu-des-ressources>), dans **Infos acteur** et dans les propriétés UI, la miniature affiche la première image de l’effet avec la texture d’exemple et l’éclairage par défaut de l’éditeur de matériaux, ainsi que les valeurs par défaut des paramètres du matériau. Le sélecteur de matériaux s’ouvre sur **Aperçu** pour comparer les effets avant de confirmer. L’onglet **JSON** affiche la définition actuelle, y compris les modifications non enregistrées. Pour voir l’effet sur la texture de l’acteur avec ses surcharges d’instance, ouvrez l’onglet **Aperçu** du Blueprint de l’acteur.

L’éditeur de matériaux s’ouvre sur l’onglet **Aperçu**, avec la liste des paramètres à gauche, les détails du paramètre sélectionné en dessous et les onglets **Aperçu** / **Graphe de nœuds** à droite (faites glisser les séparateurs pour redimensionner). Changer d’onglet conserve les sélections, le zoom et le panoramique du graphe, les paramètres d’aperçu et le temps de lecture. Modifier la valeur par défaut d’un paramètre met à jour toutes les instances qui ne surchargent pas ce paramètre.

- **Chemins d’affectation :** renseignez `material` avec un chemin complet `Data/Materials/...json`. Les références de matériau et de texture reconnues participent aux vérifications de références, aux renommages et aux protections de suppression selon les [règles communes d’enregistrement et d’annulation](<Page d’accueil, espace de travail et raccourcis.md#édition-et-enregistrement>) ; les chemins construits dynamiquement par script restent à maintenir manuellement.
- **Héritage :** un Blueprint enfant hérite séparément du `material` et de chaque champ de `surfaceProperties` de son parent, tout comme une instance de carte avec son Blueprint. Si vous surchargez uniquement `opacity`, les changements ultérieurs de `hue` du parent continuent de s’appliquer ; rétablir un champ reprend sa valeur héritée sans modifier les autres surcharges (dans une sélection multiple, chaque acteur retrouve sa propre valeur héritée). Choisissez **Effacer** pour ramener un matériau hérité à `""`, ou supprimez la surcharge du matériau pour retrouver celui du parent ; l’aperçu reflète les réglages effectifs.
- **Surcharges de paramètres (`materialParameters`) :** cochez un paramètre exposé pour le surcharger dans `materialParameters`, ou décochez-le pour reprendre la valeur par défaut de la ressource. Changer de matériau efface les surcharges du graphe précédent dans la même opération tout en conservant les quatre propriétés de surface intégrées. Un Blueprint enfant qui change de matériau enregistre un dictionnaire vide afin de bloquer les surcharges héritées de l’ancien graphe ; réinitialiser toute l’instance rétablit l’héritage.
- **Tuiles, AutoTiles et calques :** [modifiez une tuile ou un AutoTile](<Tilesets, AutoTiles et cartes.md#modification-des-propriétés-des-tuiles>) pour appliquer les mêmes réglages à toutes ses occurrences. Sur un calque de tuiles, le moteur de rendu exécute d’abord le graphe de la tuile ou de l’AutoTile, puis celui du calque ; les acteurs présents sur ce calque utilisent uniquement leurs propres réglages.

## Paramètres exposés

La liste des paramètres à gauche affiche les noms d’affichage et les types ; les info-bulles indiquent les ID stables et les groupes. Faites un clic droit sur une entrée ou sur le fond et choisissez **Ajouter un paramètre**, puis fournissez un ID stable non vide et unique ainsi qu’un type (`float`, `vec2`, `vec3`, `vec4`, `color`, `bool` ou `texture`). Supprimez les entrées depuis le menu contextuel ou avec `Delete` (la création et la suppression prennent en charge Annuler/Rétablir).

Modifiez sous la liste la valeur par défaut, le nom d’affichage, le groupe et la plage numérique facultative du paramètre sélectionné :

- **Les ID et les types** sont en lecture seule après la création ; modifier le nom d’affichage conserve l’ID référencé par les nœuds du graphe et les surcharges enregistrées.
- **Valeurs et bornes :** les vecteurs utilisent des tableaux numériques (les plages numériques s’appliquent par composante avec `min ≤ max`) ; les couleurs utilisent quatre canaux dans `[0, 1]` ; les textures utilisent des chemins canoniques `/Game/Assets/...` et acceptent PNG (`.png`) et JPEG (`.jpg`, `.jpeg`).
- **Références supprimées :** supprimer un paramètre utilisé dans le graphe produit un diagnostic jusqu’à ce que les nœuds Parameter concernés soient reconnectés ou retirés. Les panneaux d’instance permettent de supprimer les surcharges dont les ID n’existent plus.

## Modifier le graphe

Ouvrez **Graphe de nœuds** et faites un clic droit sur le fond du canevas pour ouvrir **Ajouter un nœud**, choisissez une catégorie et un type de nœud, faites glisser les en-têtes pour déplacer les nœuds et faites glisser entre les ports pour connecter les valeurs. Les réglages globaux du matériau, dont le déplacement maximal des sommets, se trouvent dans la section **Rendu**, initialement repliée, sous le panneau des paramètres.

![Graphe de Reflection avec trois paramètres exposés et deux sorties de réflexion reliées](../../../images/editor/material-editor-nodegraph.webp)

*Cliquez sur **Afficher le shader généré** au-dessus du canevas pour inspecter le GLSL de sommets et de fragments compilé.*

### Modification et navigation

- **Entrées et constantes :** modifiez les entrées littérales non connectées directement sous leurs broches et les propriétés de nœud à l’intérieur du nœud (les entrées connectées masquent les contrôles de valeur). Les valeurs par défaut déclarées s’affichent sans écrire de surcharge ; les entrées implicites et héritées affichent **Entrée par défaut** ou **Transmission directe**. Faites un clic droit sur une broche d’entrée non connectée pour **Définir une constante** ou **Réinitialiser l’entrée**.
- **Déconnexion des liens :** faites un clic droit sur une broche d’entrée pour déconnecter son lien, ou sur une broche de sortie pour déconnecter tous les liens sortants. Le menu contextuel d’un nœud propose aussi **Déconnecter toutes les entrées** et **Déconnecter toutes les sorties** (chaque action groupée compte pour une seule étape d’annulation ; les actions indisponibles sont désactivées). Les entrées déconnectées retrouvent leur comportement par défaut ou de transmission directe, sans conserver les constantes définies avant la connexion.
- **Sélection, copie et panoramique :** faites un clic droit sur un nœud pour le supprimer (un clic droit sur un nœud d’une sélection multiple conserve le groupe ; un clic droit sur un autre nœud le sélectionne d’abord). La sortie `Surface` ne peut pas être supprimée. Un glissement avec le bouton droit fait un panoramique du canevas sans ouvrir de menu au relâchement. Copier/Coller attribue de nouveaux ID de nœud tout en conservant les liens internes ; les commandes Annuler/Rétablir habituelles et la saisie dans le contrôle focalisé s’appliquent.
- **Trackpad macOS et zoom :** le défilement à deux doigts fait un panoramique horizontal et vertical ; le pincement ou `Command+molette` zoome autour du pointeur (`10%–1000%`). Défiler au-dessus du contrôle de valeur d’un nœud ajuste ce contrôle.
- **Propriétés de nœud contraintes :** les sélecteurs de paramètres affichent les noms tout en enregistrant les ID stables ; les nœuds numériques proposent les dimensions scalaires/vectorielles prises en charge ; Compose propose `2`, `3` ou `4` composantes ; Swizzle propose un sélecteur de longueur de sortie et des listes déroulantes de composantes (`X/R`, `Y/G`, `Z/B`, `W/A`). Le compilateur vérifie que les canaux sélectionnés existent dans l’entrée et signale les valeurs enregistrées non valides jusqu’à leur correction. Les champs numériques appliquent les bornes déclarées sans ajouter de limites artificielles aux valeurs non restreintes.

### Canaux Surface et flux de données

Les graphes de matériau sont des graphes de flux de données purs, avec une seule sortie `Surface` protégée, sans événements de gameplay ni exécution de Blueprint.

Le registre de nœuds du runtime natif fournit les nœuds disponibles (entrées de surface, paramètres exposés, temps, positions, échantillonnage de sprite/texture, arithmétique, composition de vecteurs, swizzles et `HueShift` en degrés). Pour réduire de moitié le blocage de la lumière, multipliez `SurfaceInput.LightBlock` par `0.5` et reliez le résultat à `Surface.LightBlock`.

| Entrée Surface | Signification |
|---|---|
| `BaseColor`, `Alpha` | Couleur RGB et transparence. |
| `Emission` | Émission RGB locale indépendante de l’éclairage de la scène (utilisez un composant Light pour éclairer les objets environnants). |
| `LightingWeight` | Mélange entre la couleur non éclairée et l’éclairage de la scène. |
| `LightBlock` | Opacité à la lumière par `CellSize` de pénétration ; voir [occlusion de la lumière](<Tilesets, AutoTiles et cartes.md#lumières-et-acteurs>). |
| `ReflectionStrength` | Intensité du reflet dans `[0, 1]` (`0` par défaut, sans reflet). |
| `ReflectionUpwards` | `false` renvoie vers le bas la scène située au-dessus ; `true` renvoie vers le haut la scène située en dessous. |
| `VertexOffset` | Déplacement local supplémentaire des sommets, en pixels. |

Au départ, `SurfaceInput` reçoit le RVB et l’alpha du sprite ainsi que `lightBlock` et `lightingWeight`. Les canaux non connectés passent tels quels, tandis que les sorties connectées remplacent les valeurs reçues. Après l’exécution des deux graphes, `hue` décale une seule fois la teinte de `BaseColor` avant l’éclairage et les reflets, et `opacity` multiplie l’`Alpha` du graphe en plus de l’alpha de la teinte. Un pixel totalement transparent ne bloque aucune lumière et ne reçoit aucun reflet.

Un `VertexOffset` non connecté n’ajoute aucun déplacement. Réglez `rendering.maxVertexOffset` sur des bornes `[x, y]` non négatives englobant tous les déplacements possibles (y compris les plages de paramètres), pour le culling et le cadrage de l’aperçu. L’échantillonnage de texture est réservé au stade fragment. Les connexions non valides entre stades produisent des diagnostics du compilateur.

## Lacs et miroirs muraux

Affectez `Data/Materials/Reflection.json` à toute surface devant afficher un reflet (les objets reflétés peuvent laisser `material` vide). Réglez `reflectionStrength` dans `[0, 1]` (`0.5` par défaut) et choisissez le sens via `reflectUpwards`. Les valeurs `LightBlock` et `LightingWeight` de la surface réfléchissante ne modifient pas l’intensité du reflet.

| Sens | Axe de réflexion | Rendu |
|---|---|---|
| Du haut vers le bas (`false`, par défaut) | Bord supérieur | Les lacs inversent verticalement la scène située au-dessus dans l’ordre de dessin habituel. |
| Du bas vers le haut (`true`) | Bord inférieur | Les miroirs muraux reflètent la scène située en dessous : les tuiles et les AutoTiles s’inversent verticalement, tandis que les acteurs restent à l’endroit. |

- **Axe de réflexion :** un acteur réfléchissant utilise le bord de son rectangle englobant transformé en coordonnées du monde. Sur un calque de tuiles, chaque segment vertical de cases adjacentes réfléchissant dans le même sens partage un axe (une tuile et une AutoTile sur la même case ne comptent qu’une fois si leur sens concorde, tandis que des sens opposés forment des segments distincts) ; une interruption, comme une île dans un lac, scinde le segment. Les segments traversent les blocs de rendu et les régions voisines déjà chargées, et le déplacement de la caméra ne modifie pas l’axe.
- **Placement et empilement dans un miroir mural :** le miroir reflète le bord inférieur du rectangle englobant de chaque acteur à la même distance au-dessus de l’axe que l’original se trouve en dessous, gardant alignés les pieds d’acteurs de tailles différentes. Les miroirs dessinent les calques selon `layerOrder` et les régions par `priority` croissante ; à priorité égale, les tuiles et les AutoTiles sont rendues en premier, puis les acteurs par coordonnée Y décroissante de leurs pieds dans le monde (en conservant l’ordre initial en cas d’égalité), afin que les acteurs plus proches masquent les plus éloignés tandis que les toits sur des calques supérieurs peuvent toujours les recouvrir.
- **Orientation des personnages :** pour `Character` et ses sous-classes, le miroir mural échange la première ligne (bas) et la quatrième (haut) d’une planche de marche RMXP uniquement si la hauteur de l’image est strictement positive et si la texture contient au moins quatre lignes complètes de cette hauteur ; une planche plus courte conserve son image d’origine. Les orientations gauche et droite ainsi que la colonne d’animation courante restent inchangées.
- **Masques et découpage par silhouette :** l’alpha de l’image courante de la surface découpe le reflet selon sa silhouette. Pour préserver un cadre de miroir, affectez une texture en niveaux de gris à `reflectionMask`, qui multiplie `reflectionStrength` par la composante rouge et l’alpha du masque (`R × A`) : le noir ou le transparent conserve la couleur du cadre, le gris superpose texture du verre ou éclats de lumière sur le reflet, et le blanc opaque applique toute l’intensité choisie (un masque vide équivaut à du blanc opaque). Pour un atlas, reprenez la disposition de l’image source.
- **Éclairage et exclusions :** vérifiez les reflets dans l’[aperçu de la carte](<../PreviewHost/Aperçus de carte et de monde.md>). En mode **Éclairé**, chaque point reflété utilise l’éclairage à sa position d’origine dans le monde ainsi que le `LightingWeight` de l’objet reflété ; les objets déjà chargés restent visibles dans le reflet hors écran avec la lumière ambiante de leur région d’origine (ou celle de la scène si aucune surcharge n’est définie), tandis que les lumières ponctuelles ne s’appliquent que dans le champ de la caméra principale. Le mode **Sans éclairage** préserve la couleur du matériau sans éclairage de scène, et l’émission locale reste visible dans les deux modes. Les reflets excluent les autres reflets, les particules, les effets de calque, les surcouches de composants, le brouillard et le panorama, et ne déclenchent aucun chargement de région supplémentaire.

## Aperçu et diagnostic

Dans **Aperçu**, choisissez une **Texture d’aperçu** et définissez les bornes entières du rectangle de l’image (`X`, `Y ≥ 0` ; `Width`, `Height ≥ 1`), puis réglez la lumière ambiante et la lumière ponctuelle facultative pour inspecter l’éclairage et l’émission. Ces paramètres d’aperçu sont temporaires. L’aperçu — comme les aperçus d’acteur, de carte et d’UI — lit directement les instantanés de matériau non enregistrés. La miniature du fichier montre la texture personnalisée entière. Celle des coordonnées montre la zone avant application du matériau. Les paramètres de texture et les entrées de texture non connectées du graphe affichent aussi leur image source.

![Aperçu de Crystallize sans paramètres exposés, avec les réglages du cadre et de l’éclairage](../../../images/editor/material-editor-preview.webp)

*Réglez le rectangle de l’image d’aperçu, la lumière ambiante et la lumière ponctuelle facultative dans **Paramètres d’aperçu**.*

Les diagnostics de compilation apparaissent sous les onglets de droite et mettent en évidence le nœud fautif lorsqu’il est identifiable ; cliquez sur une erreur pour passer à **Graphe de nœuds** et le cibler. **Afficher le shader généré** affiche le GLSL de sommets et de fragments généré. Les graphes sont compilés en GLSL par le compilateur natif et n’acceptent pas de code source de shader brut ; les cartes de normales, l’héritage de graphe et les sous-graphes ne sont pas pris en charge.

## Combinaisons de matériaux

Les combinaisons tuile + calque des cartes sont découvertes automatiquement pendant l’initialisation du jeu. N’ouvrez **Jeu → Combinaisons de matériaux** que pour enregistrer des combinaisons supplémentaires utilisées dynamiquement par des scripts (par exemple pour affecter des matériaux de calque ou construire des cartes à l’exécution). Changer le matériau individuel d’un acteur ou d’un contrôle UI, ou modifier les propriétés intégrées ou les valeurs de paramètres, ne nécessite aucune entrée supplémentaire.

| Liste | Contenu |
|---|---|
| **Matériau** | Tous les matériaux sous `Data/Materials`, avec **Matériau par défaut** en premier (évalué avant le calque). |
| **Calque** | Les mêmes matériaux, sans entrée vide/par défaut. |
| **Combinaisons existantes** | Uniquement les combinaisons supplémentaires enregistrées (`Material + Layer`) ; les combinaisons de carte détectées automatiquement sont omises. |

Les listes affichent les chemins relatifs à `Data/Materials`, en conservant les sous-répertoires et en omettant l’extension `.json`. Le matériau de réflexion apparaît sous le nom `Reflection`. Sélectionnez une entrée dans **Matériau** et dans **Calque**, puis cliquez sur **Ajouter**. Le bouton reste désactivé si une entrée manque ou si la paire ordonnée existe déjà. `A + B` et `B + A` sont deux paires distinctes. Un matériau peut se combiner avec lui-même. Sélectionnez une entrée enregistrée pour activer **Supprimer**. Survolez une miniature pour voir le matériau en mouvement. Chaque paire enregistrée affiche côte à côte les miniatures du matériau de base et du matériau du calque pour examiner chaque effet séparément.

Chaque ajout ou suppression est enregistré immédiatement (ouvrir la fenêtre ou sélectionner n’écrit rien ; un échec d’enregistrement affiche une erreur et conserve la liste). Les références enregistrées manquantes sont signalées et restent supprimables ; la préparation à l’exécution signale les références manquantes avec leur emplacement source.

L’éditeur gère `Data/MaterialCombinations.json` automatiquement (ne le modifiez pas à la main) : il le crée au premier ajout et le supprime quand il est vide. Chaque élément de `additionalCombinations` enregistre des chemins complets `Data/Materials/...json` dans `material` (chaîne vide pour le matériau par défaut) et `layer`. Les modèles et les paquets de jeu incluent ce fichier ; les modifications prennent effet à la prochaine préparation du cache de matériaux.

## Génération à l’exécution

Enregistrez les modifications de matériau avant d’exécuter le jeu. Pendant `SceneInit`, le compilateur de matériaux natif génère les shaders GLSL et les métadonnées sous `<user-data>/Assets/Shaders/MaterialGenerated` (indépendamment de **Exporter** dans l’éditeur). Les aperçus sur ordinateur compilent les instantanés non enregistrés en mémoire avec le même compilateur, sans écrire le cache d’exécution.

- **Programmes découverts :** la préparation compile chaque matériau individuel (plus le matériau intégré par défaut) ainsi que l’union dédupliquée et triée par chemin des [combinaisons supplémentaires](#combinaisons-de-matériaux) et de l’utilisation dans les cartes. La lecture des sources suit la [priorité des ressources du répertoire utilisateur](<Paramètres du projet et organisation des ressources.md#résolution-des-ressources-au-runtime>).
- **Analyse des cartes :** la préparation parcourt récursivement toutes les cartes ordinaires sous `Data/Maps` (y compris les cartes enfants de la carte du monde), quelle que soit la carte de démarrage ou leur visibilité. Chaque calque doté d’un matériau est associé aux matériaux de base des tuiles et AutoTiles posés sur ce calque (les tuiles sans matériau utilisent le matériau par défaut ; les entrées de tileset inutilisées sont ignorées). Les scripts ne sont ni analysés ni exécutés.
- **Structure du cache :** `Data/Materials/Reflection.json` correspond à `Assets/Shaders/MaterialGenerated/Materials/Reflection/`, et le matériau intégré par défaut à `Assets/Shaders/MaterialGenerated/Builtin/Default/`.

| Entrée | Contenu |
|---|---|
| `resource.json` | Déclarations de paramètres, valeurs par défaut et `maxVertexOffset`. |
| `single/` | Matériau de base sans calque. |
| `layers/<chemin relatif sans .json>/` | Matériau de base combiné au matériau de calque indiqué. |

Chaque répertoire de programme contient `vertex.vert`, `color.frag`, `transmission.frag`, `source.frag` et les métadonnées `program.json` (les correspondances de sortie en conflit sont rejetées). Les noms de fichiers logiques correspondent à des suffixes de shader chiffrés et à des métadonnées `.ldc` lorsque les [paramètres de chiffrement de l’empaquetage](<Exécution, débogage et empaquetage.md#empaquetage>) les activent.

- **Validation du cache :** le cache n’est réutilisé que si le contenu d’entrée, la version du générateur, les paramètres de chiffrement et les hachages des fichiers générés correspondent ; les fichiers modifiés, manquants ou endommagés sont régénérés. Les remplacements sont construits et vérifiés de façon atomique avant publication (aucune sortie partielle en cas d’échec ou d’annulation) ; en cas de succès, les combinaisons obsolètes et les formes en clair/chiffrées sont purgées.
- **Stockage du cache :** toujours stocké sous forme de fichiers non archivés (même avec `.ldpak`), exclu des modèles et des paquets, et supprimable sans risque lorsque le jeu est arrêté (recréé au prochain lancement).
- **Ordre d’initialisation :** la [scène d’initialisation](<../Scripts Lua et Blueprint/Gameplay par défaut/Vue d’ensemble du modèle par défaut.md#entrée-et-modules>) par défaut termine la préparation des matériaux avant de créer des shaders ou des éléments UI/graphiques dépendant des matériaux ; les scènes d’initialisation personnalisées doivent faire de même. Voir [Préparation du cache de matériaux](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Cartes et matériaux.md#préparation-du-cache-de-matériaux>). Lors du dessin, les fichiers d’exécution préparés et les paramètres sont liés directement.

## Format de fichier

Le JSON de matériau est fixé à la version `1` :

```json
{
  "type": "material",
  "version": 1,
  "parameters": [],
  "graph": {
    "nodes": [{"id": "surface", "type": "Surface", "inputs": {}, "properties": {}}],
    "output": "surface"
  },
  "rendering": {"maxVertexOffset": [0, 0]},
  "editor": {"positions": {"surface": [400, 200]}}
}
```

Les entrées de nœud contiennent soit des littéraux, soit des liens (`{"node": "tint", "port": "Value"}`). Les positions des nœuds et `editor.view` (zoom et décalage ; un panoramique/zoom continu partage une seule étape d’annulation) sont enregistrés comme données d’éditeur.

Les entrées de paramètre enregistrent `id`, `type`, `default` et, facultativement, `displayName`, `group`, `min` et `max` ; les dictionnaires d’instance n’enregistrent que les surcharges ID vers valeur. Les matériaux et les textures référencées sont inclus dans l’empaquetage normal (y compris Data chiffré et `.ldpak`).
