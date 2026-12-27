# Aperçus de carte et de monde

La fenêtre d’affichage de carte, le canevas de composition du monde et les miniatures des cartes enfants partagent le moteur de rendu de jeu natif de Ludork : l’éclairage, les matériaux, le brouillard, le panorama et les particules correspondent ainsi au runtime. Utilisez les **Options de la fenêtre d’affichage** et les superpositions de l’éditeur pour inspecter les cartes pendant la création.

## Vue de carte native

Les cartes ordinaires, le canevas de composition du monde et les miniatures des cartes enfants partagent le moteur de rendu du jeu, y compris les tuiles et acteurs animés, les composants Emitter, les matériaux de tuiles, d’AutoTiles et d’acteurs, l’éclairage, le brouillard et le panorama. L’aperçu résout les données actuelles en mémoire de la carte, des Blueprints, des matériaux, des particules et des courbes — y compris les modifications non enregistrées et les surcharges d’instance — dans les limites de la [frontière aperçu/gameplay](<Vue d’ensemble.md#aperçu-et-gameplay>).

Ouvrez une carte ou un monde depuis la **Liste des cartes** pour en afficher l’aperçu. La peinture, la sélection, les transformations d’acteurs, Annuler et le placement dans le monde sont décrits dans [Tilesets, AutoTiles et cartes](<../Guide de l’éditeur/Tilesets, AutoTiles et cartes.md>) ; pour la préparation du runtime et les messages d’hôte indisponible, voir [Compilation, publication et dépannage](<Compilation, publication et dépannage.md>).

Le [composant Emitter](<../Guide de l’éditeur/Composants d’acteur/Emitter.md#configuration>) configuré d’un acteur suit sa transformation et ses limites locales (y compris pour les acteurs sans texture), avec un ancrage, un décalage, une rotation, une échelle et un ordre de dessin avant/après identiques. Sa [distorsion](<../Guide de l’éditeur/Particules communes.md#distorsion>) agit sur la vue de la carte, modulée par l’aide de visibilité de l’acteur et l’atténuation des calques non courants. L’aperçu de la carte affiche les rubans avec l’acteur et garde les pistes sonores des particules muettes. Chaque émetteur nommé a son propre état de lecture. Les émetteurs du même côté de l’acteur se dessinent dans l’ordre des composants.

Le déplacement d’un acteur, le défilement, le zoom et les actualisations ordinaires de la scène préservent la lecture des particules. La modification d’une ressource de particules ou d’une courbe référencée ne redémarre que les effets concernés, et Annuler/Rétablir met à jour l’aperçu ; des ressources manquantes ou invalides produisent une erreur d’aperçu.

## Options de la fenêtre d’affichage

Le menu déroulant toujours visible en haut à gauche du canevas de carte ordinaire ou de monde ouvre les **Options de la fenêtre d’affichage** :

| Option | Par défaut | Comportement |
|---|---|---|
| Mode d’affichage | Sans éclairage | **Sans éclairage** utilise un éclairage neutre ; **Éclairé** affiche la lumière ambiante, les lumières des acteurs et l’occlusion. |
| Temps réel | Activé | Fait avancer le temps pour l’animation, les particules et le brouillard. Le désactiver fige le temps de l’aperçu tandis que les modifications actualisent l’image. |
| Afficher le brouillard | Activé | Affiche le brouillard configuré de la carte dans les deux modes d’affichage. |
| Afficher le panorama | Activé | Affiche le panorama configuré dans les deux modes d’affichage. |
| Afficher les limites des lumières | Désactivé | Affiche les aides de portée des lumières en mode **Sans éclairage** ; désactivé en mode **Éclairé** sans effacer le choix enregistré. |
| Afficher les origines des acteurs | Activé | Affiche les aides d’origine des acteurs. |

**Sans éclairage** désactive la teinte de la lumière ambiante, les lumières ponctuelles et les ombres, tout en préservant l’alpha des textures, les effets de couleur des matériaux, l’émission locale et les reflets. **Éclairé** affiche l’illumination réelle sans cercles de portée de lumière supplémentaires.

Le brouillard utilise l’éclairage de la scène en mode **Éclairé** et sa propre couleur sous l’éclairage neutre du mode **Sans éclairage**. Les bascules de brouillard et de panorama ne créent pas d’effets que la carte n’a pas configurés ; voir les [paramètres du brouillard](<../Guide de l’éditeur/Tilesets, AutoTiles et cartes.md#brouillard>) et la [création du panorama](<../Guide de l’éditeur/Tilesets, AutoTiles et cartes.md#liste-des-cartes-et-mondes-composites>).

Les six options sont partagées à l’échelle du projet et enregistrées immédiatement dans `Main.proj` sous `editor.mapViewport`. Changer de carte les préserve, et rouvrir le projet les restaure ; elles ne modifient pas les données de la carte et ne créent pas d’étapes Annuler. Les projets sans options enregistrées utilisent les valeurs par défaut ci-dessus.

La lecture des Emitter repart du temps `0` à l’ouverture d’une autre carte ou d’un autre monde. Elle se met en pause lorsque **Temps réel** est désactivé ou que la fenêtre d’affichage est masquée, puis reprend sans rattraper le temps écoulé pendant la pause ; déplacer un acteur pendant la pause ne déclenche pas d’émission basée sur la distance à la reprise.

## Aides pour les acteurs et les calques

En mode Acteur sur une carte ordinaire ou sur une carte enfant de monde ouverte indépendamment, chaque acteur sélectionné (sélection simple ou multiple) affiche un contour jaune sur fond noir au-dessus du rendu de la carte. Le contour suit la translation, la rotation et l’échelle ; les acteurs dont la texture est manquante ou dont les dimensions sont dégénérées affichent un marqueur de cellule de grille.

Les marqueurs de sélection restent visibles lorsque **Afficher les origines des acteurs** est désactivé. Voir [Sélection et modification des acteurs](<../Guide de l’éditeur/Tilesets, AutoTiles et cartes.md#sélection-et-modification-des-acteurs>) pour les gestes de sélection et de modification par lot.

**Afficher les limites des lumières** dessine des portées en lecture seule avec un contour noir, des tirets blancs, un remplissage léger de la couleur de la lumière et un marqueur central contrasté, sans affecter la sélection des acteurs ni les gestes de modification. Les lumières des acteurs sans texture sont également affichées dans l’aperçu.

La mise à l’échelle d’un acteur déplace la position de l’émetteur, tandis que la portée circulaire utilise `lightRadius` en pixels de carte et ne change d’échelle qu’avec le zoom de l’éditeur. Configurez les émetteurs et l’occlusion via le [composant Light](<../Guide de l’éditeur/Composants d’acteur/Light.md>) et [Lumières et acteurs](<../Guide de l’éditeur/Tilesets, AutoTiles et cartes.md#lumières-et-acteurs>).

Lorsque la propriété `visible` résolue d’un acteur (y compris les valeurs par défaut héritées et les surcharges d’instance) vaut `false`, les aperçus de carte ordinaire et de monde le dessinent à 25 % d’opacité comme aide d’édition :

- **Opacité et superpositions :** l’alpha du graphe (celui de la texture par défaut), la propriété `surfaceProperties.opacity` de l’acteur et, sur une carte ordinaire, l’atténuation de 50 % des calques non courants multiplient cette opacité. Les contours de sélection et les marqueurs d’erreur restent entièrement opaques, et l’acteur reste sélectionnable et déplaçable.
- **Éclairage et calques :** les acteurs invisibles ne contribuent ni à l’éclairage ni à l’occlusion de la lumière. Les calques masqués ne sont pas dessinés, tandis que les fantômes de placement et les substituts de texture manquante conservent leur apparence normale. À l’exécution, les acteurs invisibles sont masqués.
- **Emitters :** les effets Emitter reçoivent l’aide de visibilité à 25 % de leur acteur propriétaire et l’atténuation des calques non courants. Contrairement à la lecture à l’exécution d’un acteur invisible, les Emitter d’aperçu jouent leurs effets lorsque **Temps réel** est activé ; les calques masqués n’affichent pas leurs effets.

L’atténuation des calques préserve l’ordre des calques tel que créé, sans réduire l’intensité réelle de la lumière ou de l’occlusion. Les marqueurs de sélection, les origines d’acteurs et les portées de lumière sont des superpositions de l’éditeur et n’apparaissent jamais dans les miniatures.

## Mondes et miniatures

Le canevas du monde et les miniatures des cartes enfants se remplissent au fur et à mesure du chargement des cartes enfants ; une carte enfant manquante ou illisible n’empêche pas les autres d’apparaître. Modifier des cartes ou changer des images actualise les aperçus concernés.

Si l’éditeur ne peut pas lire la texture d’un acteur pendant qu’un autre programme l’enregistre, l’aperçu de la carte et les miniatures continuent d’afficher le reste de la carte sans cette texture. Dès que l’éditeur détecte une image lisible au même emplacement, il actualise automatiquement l’aperçu, même si l’option **Temps réel** est désactivée.

Seules les cartes enfants nécessaires à la zone visible et à son éclairage sont chargées pour le canevas ; les effets Emitter des cartes enfants non chargées ne sont donc pas prévisualisés. Le rendu du monde dessine à travers les régions pour chaque calque et évalue l’éclairage et l’occlusion entre cartes, en donnant la priorité au placement sélectionné au sein de chaque calque.

Les miniatures des cartes enfants rendent une scène à région unique au temps `0`, en suivant **Mode d’affichage**, **Afficher le brouillard** et **Afficher le panorama**. Les effets Emitter restent à leur état initial au lieu de jouer en continu ou d’avancer. Voir [Planification et propriété des images](<Architecture et flux de données.md#planification-et-propriété-des-images>) pour la mise en cache et la planification en arrière-plan.

Le brouillard du monde et le brouillard des régions partagent les coordonnées et le temps du monde : le brouillard global est composé en premier, suivi du brouillard des régions dans un ordre de placement stable, afin que des régions adjacentes aux paramètres identiques forment un motif continu. Un monde utilise son panorama global, tandis qu’une carte enfant ouverte indépendamment utilise son propre panorama. La mise à l’échelle de couverture et le défilement de la caméra s’appliquent aux aperçus de panorama.

## Actualisation et Débogage en direct

La fenêtre d’affichage native s’actualise jusqu’à 30 FPS pendant le glissement sans réduire la résolution de sortie, et affiche l’état final après le relâchement. Les vues masquées cessent de s’actualiser. Voir [Planification et propriété des images](<Architecture et flux de données.md#planification-et-propriété-des-images>) pour le traitement des requêtes et la publication des images.

Lors d’une exécution en **Fenêtre indépendante** avec le **Débogage en direct**, la fenêtre d’affichage native reflète l’apparence, les transformations, les matériaux et les lumières des acteurs en direct, ainsi que le brouillard, le panorama et la lumière ambiante de la carte (les cartes enfants du monde utilisent les coordonnées du monde pour ces effets), à l’exclusion des effets Emitter.

Les **Options de la fenêtre d’affichage** n’affectent que l’image de l’éditeur, sans altérer le jeu en cours d’exécution ni accorder de permissions de modification ; les acteurs masqués suivent les règles d’aide de visibilité ci-dessus. Voir [Débogage en direct](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md#débogage-en-direct>) pour les opérations disponibles et la limite d’enregistrement.

L’exécution du jeu intégrée masque le menu d’aperçu, car cette fenêtre d’affichage affiche directement le jeu en cours d’exécution.
