# Extension officielle Random Map

Faites un clic droit sur une carte existante et choisissez **Concepteur de carte aléatoire**. Les modes **Treillis** et **Salles** génèrent le terrain sur un seul calque. La **Génération par IA** (bêta) utilise MapML sur votre ordinateur pour prévisualiser une zone de Tour magique avec ses murs, ses ennemis, ses portes et ses objets avant de l’enregistrer. Pour peupler une carte en conservant le terrain existant, utilisez [Mota Map Fill](<Mota Map Fill.md>).

## Prérequis

- Installez les [extensions officielles de la version publiée](<../Installer et gérer les extensions.md#extensions-officielles-des-versions-publiées>) et vérifiez que l’extension officielle Random Map indique **Chargée**.
- Ouvrez un projet comportant au moins une carte, un calque et un tileset valide.
- Enregistrez toute modification non enregistrée de la carte cible, ou acceptez qu’une écriture réussie de l’extension les inclue dans son enregistrement direct de cette carte.

## Contrat d’enregistrement

`OfficialRandomMapPlugin` enregistre une `PluginMapContextMenuCommand` affichée lors d’un clic droit sur un élément de carte. Son gestionnaire reçoit `PluginMapContextMenuContext`, transtype `UserInterface` en `IAvaloniaPluginUserInterface` et ouvre `RandomMapWindow` avec la fenêtre propriétaire fournie par l’hôte. L’extension utilise `IMapEditorHost` pour obtenir les instantanés de carte, prévisualiser les Blueprints, exécuter le script d’évaluation du projet et enregistrer après vérification de la révision.

## Générer le terrain seul

1. Ouvrez le **Concepteur de carte aléatoire**. Les outils de terrain fonctionnent sans Python ni modèle à télécharger.
2. Choisissez la carte et le calque cibles (lus depuis les objets immuables `PluginMapSnapshot` et `PluginTilesetSnapshot`).
3. Choisissez une tuile de mur. L’aperçu porte par défaut sur la carte entière ; sélectionnez **Sélectionner une région** et faites glisser entre deux cellules pour obtenir un rectangle (les deux extrémités incluses, borné aux limites de la carte, origine à zéro), ou sélectionnez **Carte entière** pour réinitialiser.
4. Sélectionnez **Suivant**, choisissez un mode de disposition et une densité de murs cible, et passez éventuellement à **Placer des marqueurs** pour basculer les cellules qui doivent rester libres dans la région. Les marqueurs sont temporaires et ne sont jamais enregistrés ; réduire la région supprime les marqueurs qui en sortent, changer de calque préserve la région et les marqueurs, et changer de carte réinitialise à la carte entière.
5. Sélectionnez **Générer et enregistrer** pour écraser les tuiles et effacer les AutoTiles dans le rectangle sélectionné sur ce calque. Les cellules hors du rectangle, les autres calques et tous les Actors restent inchangés ; la génération locale n’inspecte pas le terrain hors du rectangle et ne s’y connecte pas.
6. Inspectez le résultat (la densité signalée couvre la région sélectionnée). Sélectionnez **Générer à nouveau** pour tirer une autre disposition pour la même région. Les commandes se verrouillent avec une animation d’état pendant la génération ; un conflit de révision recharge la carte et réinitialise le processus.

## Génération par IA (bêta)

Le bouton IA au-dessus de la liste des cartes permet de changer de mode dans la même fenêtre. Le projet doit prendre en charge le joueur, les règles de combat et les Blueprints d’acteurs du modèle [Tour magique](<../../Modèles de jeu/Tour magique/Vue d’ensemble.md>). L’extension lance localement l’exécutable du jeu pour évaluer les acteurs. Enregistrez au préalable les modifications des Blueprints, des scripts et des autres données hors carte. Les projets C++ Source exigent aussi une compilation à jour via **Compiler**.

### Configuration et utilisation hors ligne

À la première ouverture, une fenêtre présente les prérequis. Cliquez sur **?** pour la relire. L’installation des dépendances et le téléchargement des modèles demandent chacun une autorisation distincte.

- **Python.** Si la détection automatique échoue, choisissez un interpréteur local. L’extension vérifie que PyTorch (`torch`) et NumPy (`numpy`) permettent d’exécuter le modèle sur le processeur. Elle n’impose ni version précise de Python ni processeur graphique. Si des dépendances manquent, vous pouvez autoriser la création d’un environnement virtuel dans le dossier de données de l’extension. Les paquets y sont téléchargés sans modifier l’installation Python sélectionnée. Vous pouvez aussi choisir un environnement déjà configuré. La génération utilise au maximum quatre threads du processeur en 11 × 11 et six en 13 × 13. Si PyTorch fixe une limite inférieure, elle est conservée.
- **Modèles.** À chaque ouverture du mode IA, l’extension recherche sur [Hugging Face](https://huggingface.co/JasonLeon/Ludork-MapML) la version de Ludork MapML ayant le numéro de correctif le plus élevé de la série `v0.1.x`, à partir de `v0.1.0`. Ainsi, `v0.1.10` est plus récente que `v0.1.9`. Avec votre accord, l’extension télécharge les quatre jeux de poids d’une même révision, vérifie leurs sommes SHA-256 et teste chaque modèle avant d’activer la nouvelle version. Les poids dépourvus de statistiques de style échouent à la vérification.
- **Hors ligne.** La fenêtre indique la version active. Si vous refusez la mise à jour ou si la recherche, le téléchargement ou la vérification échoue, la dernière version valide reste disponible. Un interpréteur fonctionnel et un cache vérifié permettent de travailler hors ligne. Si l’un des deux manque, relancez la configuration ou revenez aux outils de terrain. Le [dossier de données de l’extension](<../Installer et gérer les extensions.md#données-et-désinstallation>) conserve séparément pour chaque portée d’installation le choix de l’interpréteur, l’état de la première ouverture et le cache.

### Choisir la zone et les accès

Sélectionnez la carte, un calque de terrain visible, un calque d’acteurs visible et une tuile de mur infranchissable. Cliquez ou faites glisser le pointeur dans l’aperçu pour positionner la sélection carrée. La taille par défaut est de **13 × 13** cases. L’extension choisit **11 × 11** si la carte est plus petite ou si vous aviez déjà sélectionné cette taille. Dans les deux modes, le carré doit tenir en entier sur la carte.

Les calques visibles au-dessus du terrain peuvent imposer le passage sur certaines cases. Par exemple, la lave de la carte de départ du modèle Tour magique reste infranchissable. Les tuiles franchissables de ces calques peuvent recevoir des acteurs.

Choisissez le type d’accès et cliquez sur une case de la zone. Un mur imposé par un autre calque ne peut pas servir d’accès. Cliquez à nouveau pour retirer le marqueur ou changez de type avant de cliquer pour le remplacer. Déplacer la sélection supprime les marqueurs qui en sortent. Changer de carte ou de type de carte supprime tous les marqueurs.

| Type de carte | Placement manuel | Placement automatique |
|---|---|---|
| Étage classique | Marquez un ou plusieurs escaliers montants ou descendants. L’extension place les Blueprints correspondants. | L’extension ajoute un escalier pour chaque direction manquante. |
| Grande carte | Placez un ou plusieurs points de téléportation où vous voulez dans la zone. Chaque case reste libre et accessible. | Sans marqueur, l’extension choisit au hasard une case sur chacun de deux bords distincts, en évitant les coins. |

Ces points réservent uniquement des cases. Ils ne créent ni téléporteur, ni destination, ni point d’arrivée. La vérification des chemins se limite à la sélection. Sur une carte plus grande, il peut rester à raccorder ses bords au terrain voisin. Si la zone comprend la position de départ du projet, cette case reste libre, sauf si vous y marquez explicitement un accès.

### Utiliser les acteurs du projet

Choisissez un joueur de référence. L’extension applique les règles de combat du projet pour déterminer quels ennemis il peut vaincre et combien de PV chaque combat lui coûte.

| Source | Attributs de combat |
|---|---|
| Joueur initial (par défaut) | Le Blueprint du joueur de départ et son équipement initial déterminent les attributs. |
| Sauvegarde | Ouvrez un fichier local `.json` ou `.ldc` et choisissez un joueur. Le premier est sélectionné par défaut. L’équipement, les capacités des objets et les états sont restaurés. Les modifications de carte enregistrées dans la sauvegarde sont ignorées. |
| Saisie manuelle | Saisissez des entiers avec HP strictement positif et ATK et DEF supérieurs ou égaux à zéro. Un joueur temporaire sans équipement initial utilise ces valeurs. Le Blueprint du joueur et la sauvegarde restent intacts. |

Cliquez sur **…** à côté de **Dossier des Blueprints d’ennemis** pour choisir un sous-dossier de `Data/Blueprints` dans le projet. Par défaut, l’extension utilise `Enemies` et tous ses sous-dossiers. Pour limiter les ennemis à une zone, choisissez par exemple `Enemies/Area1`. Ses sous-dossiers sont également inclus. Les liens symboliques ne sont pas pris en charge. Annuler conserve le dossier actuel. Changer de dossier efface l’aperçu.

Le dossier des objets par défaut est `Items` sous `Data/Blueprints`. Le choix `Items` inclut aussi les gemmes d’attaque et de défense et les potions de soin de `Consumables`. Les portes proviennent de `Doors` et les escaliers de `Teleportations`. Chaque porte jaune, bleue ou rouge demande une seule clé de la même couleur (`KEY_Y`, `KEY_B` ou `KEY_R`). L’extension classe les ennemis selon les dégâts infligés et les objets selon leur effet. Si un palier manque, elle choisit le plus proche de la même catégorie.

L’option de blocage temporaire place un seul ennemi que le joueur de référence ne peut pas encore vaincre. Un passage doit rester accessible malgré cet obstacle. Il faut au moins un ennemi que le joueur peut vaincre, un ennemi capable de bloquer le passage si l’option est active et un Blueprint adapté à chaque rôle demandé.

### Prévisualiser et appliquer

Cliquez sur **Créer un aperçu** pour voir la graine, le nombre de propositions ayant passé les contrôles et le nombre d’acteurs à retirer et à placer. Le bouton **Nouvel aperçu** utilise une autre graine. La prévisualisation et l’annulation laissent la carte intacte.

MapML vérifie les chemins, les portes, les clés, les récompenses, les concentrations excessives d’objets ou d’ennemis et les grands espaces vides. Il classe les propositions selon le placement des acteurs et les statistiques de disposition incluses dans les poids. Il ne télécharge pas les cartes d’entraînement et ne recherche pas de doublons dans ce jeu de données. L’évaluation de chaque combat séparément ne garantit pas que le joueur pourra terminer l’étage.

> **Risque d’écrasement** — L’application de l’aperçu remplace les tuiles et efface les AutoTiles de la zone sur le calque de terrain. Elle supprime aussi **tous les acteurs** de la même zone sur le calque d’acteurs, y compris les événements narratifs, les PNJ, les boutiques, les escaliers et les téléporteurs. Leurs étiquettes et surcharges d’instance sont perdues. Les acteurs générés prennent leur place. Les autres calques et les cases hors de la zone restent intacts.

Vérifiez la sélection et les acteurs concernés avant de choisir **Enregistrer** et de confirmer. Un conflit de révision, des règles de passage incompatibles entre les calques ou une case de placement occupée empêchent l’écriture. Une application réussie enregistre toute la carte cible, y compris les modifications en attente. Une seule annulation restaure l’état précédent en mémoire. Enregistrez à nouveau pour mettre à jour le fichier sur disque.

### Générer une carte via MCP

Configurez d’abord Python et les modèles dans la fenêtre de l’extension. Les outils utilisent le cache local. [Autorisez l’extension](<../../Guide de l’éditeur/Connecter des outils d’IA avec MCP.md#choisir-les-permissions>) avec `--allow-plugin Ludork.OfficialRandomMap`. L’aperçu exige la permission `run` et l’application exige `edit`.

1. Appelez `ludork_plugin_ludork_officialrandommap_ai_preview` avec la clé de carte `key`, les calques visibles `terrainLayer` et `actorLayer`, l’indice de tuile de mur infranchissable `wall` et la taille `size` (11 ou 13). Les coordonnées `x` et `y` de l’origine de la zone sur la carte valent 0 par défaut. Les coordonnées de `up`, `down` et `portals` sont relatives à cette origine. Avec `player: "save"`, indiquez uniquement le nom du fichier dans le dossier des sauvegardes du projet. Le paramètre `enemies` accepte le chemin du dossier relatif à `Data/Blueprints`, par exemple `Enemies/Area1`.
2. Interrogez `ludork_task_status` avec le `taskId` reçu. Une fois la tâche réussie, vérifiez `output.replacement` et le nombre d’acteurs à retirer. Seul le dernier aperçu du projet reste applicable, à condition que le projet n’ait pas changé.
3. Transmettez `output.previewId` comme `previewId` et la `revision` actuelle à `ludork_plugin_ludork_officialrandommap_ai_apply`. Vous obtenez une seule modification **non enregistrée**. [Vérifiez et enregistrez les modifications](<../../Guide de l’éditeur/Connecter des outils d’IA avec MCP.md#vérifier-et-enregistrer-les-modifications>) séparément.

## Aperçu des acteurs

L’aperçu affiche les [instantanés d’acteurs](<../Référence des inscriptions et des hooks.md#commandes-de-menu-contextuel-des-éléments-de-carte>) résolus, combinant les classes Blueprint/script et les surcharges d’instance, en montrant des substituts pour les ressources manquantes et en suivant les règles de référence de transformation, d’opacité et de mise à l’échelle `CellSize`.

Pour la génération du terrain seul, les positions des acteurs sont des repères visuels. Placez un marqueur sur chaque case d’acteur qui doit rester libre. Les sprites de personnage affichent la première image de leur direction résolue, et les aperçus de matériaux natifs évaluent les entrées de graphe dépendant du temps et le déplacement des sommets sans exécuter le gameplay de l’Actor.

## Dispositions et densité du terrain

Les deux algorithmes de disposition maintiennent toutes les cellules vides connectées dans les quatre directions, laissent les marqueurs libres et interdisent les blocs de murs pleins de 2 × 2. Les cellules les plus extérieures de la région restent ouvertes aux chemins et aux salles — la génération n’impose pas d’anneau périmétrique fermé.

- **Treillis :** disperse des murs d’une cellule et des segments droits de 2 à 3 cellules, avec des positions, des orientations et des espacements variés, de sorte que des composantes de murs distinctes ne se touchent jamais orthogonalement. Réserve des passages d’une cellule (murs sur deux côtés opposés, cellules libres devant et derrière) pour les portes ou les Actors bloquants, en protégeant leurs cellules de support tout en remplissant jusqu’à la densité cible. Les passages bloquent les trajets locaux, mais des itinéraires alternatifs peuvent encore les contourner. Le treillis ne creuse jamais de salles ni d’anneaux de salle et refuse les zones vides de 4 × 4. Taille minimale de la région : **7 × 7 cellules**.
- **Salles :** combine de petites salles (intérieurs jusqu’à 9 cellules, comme 2 × 2, 2 × 3, 2 × 4 et 3 × 3 ; des salles adjacentes peuvent partager un mur d’une cellule), des passages de porte d’une cellule et des corridors ramifiés. Une région de 11 × 11 produit 4 à 7 salles et 1 à 2 boucles d’itinéraires alternatifs, davantage dans les régions plus grandes. Au moins la moitié des salles ont une entrée unique dont le blocage isole la salle de l’itinéraire principal ; les intérieurs de salles larges et les corridors plus larges ne comptent pas comme itinéraires alternatifs. Taille minimale de la région : **côté court ≥ 7 cellules et aire ≥ 81 cellules**.

Des rectangles plus petits peuvent être sélectionnés dans l’UI, mais aucune génération n’est possible.

| Disposition | Densité de murs cible | Par défaut |
|---|---|---|
| Treillis | 20–35 % | 30 % |
| Salles | 30–45 % | 36 % |

Changer de disposition met à jour les bornes du curseur et restaure la valeur par défaut de cette disposition. Le nombre de murs cible est égal au nombre de cellules de la région multiplié par le pourcentage (arrondi à la cellule entière la plus proche), avec une tolérance de 2 % des cellules de la région arrondie à l’entier supérieur (minimum 1 cellule). La densité guide la génération de la disposition et le résultat enregistré indique le pourcentage de murs atteint.

Si la densité cible, les marqueurs et les contraintes de disposition ne peuvent pas être satisfaits ensemble, la génération échoue sans rien enregistrer. Des dimensions, des marqueurs, un mode de disposition, une densité cible et une graine identiques reproduisent exactement la même disposition. `RandomMapGenerator.GetDensityProfile(mode)` renvoie les valeurs de densité minimale, maximale et par défaut, et la surcharge de `Generate` qui omet la densité utilise la valeur par défaut du mode.

## Contrat d’enregistrement

Le terrain seul est soumis via `PluginMapLayerWriteRequest`. La génération par IA utilise `PluginMapRegionWriteRequest` pour valider ensemble le terrain et les acteurs avant un enregistrement unique avec contrôle de révision. Dans les deux cas, un conflit empêche toute écriture partielle. Consultez [Commandes du menu contextuel des éléments de carte](<../Référence des inscriptions et des hooks.md#commandes-de-menu-contextuel-des-éléments-de-carte>) pour les règles d’enregistrement et d’annulation.

`IMapEditorHost` ne peut pas créer ou redimensionner des cartes, injecter une interface dans l’éditeur ou contourner le contrôle de révision. Random Map n’enregistre aucun hook d’empaquetage. Les cartes générées utilisent le format habituel du projet. Le jeu fonctionne sans Python ni poids de modèle.
