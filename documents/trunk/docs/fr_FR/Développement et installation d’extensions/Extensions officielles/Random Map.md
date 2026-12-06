# Extension officielle Random Map

L’extension officielle Random Map (`Plugins/OfficialRandomMap`) génère un terrain procédural dans une région de carte sélectionnée et enregistre un calque sous protection par révision. Elle sert aussi d’implémentation de référence pour une commande de menu contextuel d’élément de carte dotée d’une fenêtre Avalonia appartenant à l’extension.

## Prérequis

- Installez les [extensions officielles de la version publiée](<../Installer et gérer les extensions.md#extensions-officielles-des-versions-publiées>) et vérifiez que l’extension officielle Random Map indique **Chargée**.
- Ouvrez un projet comportant au moins une carte, un calque et un tileset valide.
- Enregistrez toute modification non enregistrée de la carte cible, ou acceptez qu’une écriture réussie de l’extension les inclue dans son enregistrement direct de cette carte.

## Contrat d’enregistrement

`OfficialRandomMapPlugin` enregistre une `PluginMapContextMenuCommand` affichée lors d’un clic droit sur un élément de carte. Son gestionnaire reçoit `PluginMapContextMenuContext`, transtype `UserInterface` en `IAvaloniaPluginUserInterface` et ouvre `RandomMapWindow` avec la fenêtre propriétaire fournie par l’hôte. La fenêtre interagit uniquement via `IMapEditorHost` — jamais avec les view models, les contrôles ou le JSON modifiable de l’éditeur.

## Processus

1. Faites un clic droit sur un élément de carte et sélectionnez **Concepteur de carte aléatoire**.
2. Choisissez la carte et le calque cibles (lus depuis les objets immuables `PluginMapSnapshot` et `PluginTilesetSnapshot`).
3. Choisissez une tuile de mur. L’aperçu porte par défaut sur la carte entière ; sélectionnez **Sélectionner une région** et faites glisser entre deux cellules pour obtenir un rectangle (les deux extrémités incluses, borné aux limites de la carte, origine à zéro), ou sélectionnez **Carte entière** pour réinitialiser.
4. Sélectionnez **Suivant**, choisissez un mode de disposition et une densité de murs cible, et passez éventuellement à **Placer des marqueurs** pour basculer les cellules qui doivent rester libres dans la région. Les marqueurs sont temporaires et ne sont jamais enregistrés ; réduire la région supprime les marqueurs qui en sortent, changer de calque préserve la région et les marqueurs, et changer de carte réinitialise à la carte entière.
5. Sélectionnez **Générer et enregistrer** pour écraser les tuiles et effacer les AutoTiles dans le rectangle sélectionné sur ce calque. Les cellules hors du rectangle, les autres calques et tous les Actors restent inchangés ; la génération locale n’inspecte pas le terrain hors du rectangle et ne s’y connecte pas.
6. Inspectez le résultat (la densité signalée couvre la région sélectionnée). Sélectionnez **Générer à nouveau** pour tirer une autre disposition pour la même région. Les commandes se verrouillent avec une animation d’état pendant la génération ; un conflit de révision recharge la carte et réinitialise le processus.

## Aperçu des acteurs

L’aperçu affiche les [instantanés d’acteurs](<../Référence des inscriptions et des hooks.md#commandes-de-menu-contextuel-des-éléments-de-carte>) résolus, combinant les classes Blueprint/script et les surcharges d’instance, en montrant des substituts pour les ressources manquantes et en suivant les règles de référence de transformation, d’opacité et de mise à l’échelle `CellSize`.

Les positions des acteurs ne sont que des repères visuels — placez un marqueur sur toute cellule d’Actor qui doit rester libre. Les sprites de personnage affichent la première image de leur direction résolue, et les aperçus de matériaux natifs évaluent les entrées de graphe dépendant du temps et le déplacement des sommets sans exécuter le gameplay de l’Actor.

## Dispositions et densité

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

Les calques générés sont soumis via `PluginMapLayerWriteRequest`, qui rejette les modifications concurrentes et n’applique jamais d’écriture partielle en cas d’échec. Consultez [Commandes du menu contextuel des éléments de carte](<../Référence des inscriptions et des hooks.md#commandes-de-menu-contextuel-des-éléments-de-carte>) pour la sémantique complète d’enregistrement et d’annulation.

> **Remarque :** `IMapEditorHost` ne peut pas créer de cartes, redimensionner des cartes, injecter de l’UI dans l’éditeur ni contourner les vérifications de révision. L’extension officielle Random Map ne modifie que le terrain (utilisez [l’extension officielle Mota Map Fill](<Mota Map Fill.md>) pour peupler les Actors) et n’a aucune responsabilité d’empaquetage ; elle n’enregistre donc jamais de hook d’empaquetage.