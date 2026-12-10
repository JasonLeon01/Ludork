# Extension officielle Mota Map Fill

L’extension officielle Mota Map Fill (`Plugins/OfficialMotaMapFill`) remplit une région de carte existante avec des portes, des ennemis et des récompenses en analysant la connectivité actuelle du terrain et en classant les dégâts de combat des ennemis par rapport à l’état d’un joueur sauvegardé. Installez-la via [Extensions officielles de la version publiée](<../Installer et gérer les extensions.md#extensions-officielles-des-versions-publiées>).

Le projet doit conserver les contrats `Player`, `Enemy`, `DoorBase`, `Teleporter` et `MotaBattleAbility` du modèle [Tour magique](<../../Modèles de jeu/Tour magique/Vue d’ensemble.md>). L’extension lance l’exécutable du jeu du projet pour restaurer le joueur, prépare automatiquement le cache de matériaux utilisateur du projet (en signalant toute erreur dans la zone d’état) et calcule les dégâts de combat. Enregistrez les Blueprints, les scripts et les autres modifications hors carte avant d’ouvrir une sauvegarde de référence — les projets C++ Source exigent en outre une compilation à jour via **Compiler**. L’extension n’enregistre pas ces documents.

## Choisir la région et le joueur de référence

1. Faites un clic droit sur une carte dans la liste des cartes et sélectionnez **Remplissage d’acteurs Mota**.
2. Choisissez un calque visible, puis faites glisser sur l’aperçu de la carte pour sélectionner un rectangle, ou choisissez **Carte entière**. Les coordonnées sont basées sur zéro et incluent les deux cellules d’extrémité du glissement.
3. Choisissez une sauvegarde de jeu `.json` ou `.ldc`. Le sélecteur de fichiers s’ouvre dans le répertoire précédemment choisi ou, initialement, dans le répertoire de sauvegardes utilisateur du projet `~/<APP_NAME>/Save` (avec repli sur le parent existant le plus proche, sans créer de répertoires ; les erreurs de résolution d’`APP_NAME` depuis `Scripts/Entry.lua` apparaissent dans la zone d’état).
4. Choisissez un joueur dans la liste déroulante **Joueur de référence** (listés dans l’ordre de `playerKeys`, le premier joueur par défaut). Les HP, ATK et DEF affichés incluent l’équipement restauré, les capacités des objets et les états. Changer de joueur recalcule les dégâts des ennemis ; **Recharger** relit la sauvegarde et les définitions du projet.

La sauvegarde de référence ne fournit que l’état du joueur — le terrain provient toujours de la carte actuellement ouverte dans l’éditeur, et les modifications de carte stockées dans la sauvegarde sont ignorées.

## Choisir les Blueprints d’Actor

Sélectionnez **Suivant**, puis **Choisir des Blueprints…** pour choisir un ou plusieurs fichiers Blueprint `.json` sous `Data/Blueprints`. La liste est vide au départ ; les choix suivants ajoutent de nouvelles entrées sans doublons, et l’annulation laisse la liste inchangée. Si un fichier du lot est invalide ou utilise un type d’Actor non pris en charge, le lot entier est refusé et la sélection précédente reste intacte.

Les onglets **Portes**, **Ennemis** et **Objets** n’affichent que les Blueprints sélectionnés, avec un aperçu en dessous lors de la sélection ou du survol d’une entrée. Faites un clic droit sur une entrée et sélectionnez **Retirer**, ou mettez-la en surbrillance et appuyez sur **Delete** ou **Backspace**, pour l’exclure. L’évaluation des dégâts couvre à la fois les Blueprints sélectionnés et les références d’Actor existantes sur la carte :

- **Portes :** affichent leur ID de clé hérité et le nombre requis. Les portes jaunes (`KEY_Y`) et les portes bleues (`KEY_B`) sont prises en charge ; les autres types de portes ne sont pas placés.
- **Ennemis :** affichent les dégâts d’un seul combat calculés par le `MotaBattleAbility` du projet (y compris les capacités spéciales de combat). Les ennemis qui ne peuvent pas être vaincus ou qui coûtent plus de la moitié des HP actuels du joueur de référence sont marqués pour le rôle de gardien de la plus grande salle. Un ennemi qui n’inflige aucun dégât peut légitimement afficher `0`, tandis qu’un ennemi invincible reste marqué comme invincible même lorsque son champ de dégâts vaut `0`.
- **Objets :** incluent les Blueprints Item et Equip, les consommables (comme les gemmes et les bouteilles) et les autres Blueprints d’Actor qui ne sont ni des joueurs, ni des portes, ni des ennemis, ni des téléporteurs. Ne sélectionnez que les éléments à ramasser destinés à servir de récompenses ; les téléporteurs et leurs sous-classes sont exclus.

## Règles de placement

### Analyse du terrain et des salles

L’extension lit la praticabilité du terrain sur les calques visibles, y compris les AutoTiles et les indicateurs de mouvement directionnel. Elle analyse la carte entière afin que les bords de la sélection n’agissent pas comme des murs artificiels, tout en limitant strictement le placement au calque et à la région choisis. Les Actors existants sur d’autres calques et les téléporteurs préservés réservent leurs cellules.

Les intérieurs de salles larges sont constitués des cellules appartenant à au moins un bloc 2 × 2 entièrement praticable, regroupées par connexions praticables dans les quatre directions. Les passages droits d’une seule cellule, les virages et les jonctions ne comptent pas dans l’aire des salles larges.

### Gardiens de salle et portes

- **Un ennemi par salle :** avec des ennemis appropriés et des cellules libres, chaque salle reçoit un ennemi réparti entre son intérieur et ses entrées directes (de préférence sur une cellule intérieure proche d’une entrée). Un ennemi qui garde déjà une entrée partagée couvre les deux salles adjacentes sans ajout d’un second ennemi, tandis que les corridors principaux indépendants situés au-delà de ces entrées peuvent recevoir leurs propres gardiens. Les salles sans passage de porte utilisable peuvent tout de même recevoir un ennemi ordinaire sur une cellule intérieure libre.
- **Portes indépendantes :** les portes sont placées aux entrées utilisables de manière indépendante et ne comptent pas dans la limite d’un ennemi par salle.
- **Taille des salles et niveaux d’ennemis :** les grandes salles (au moins 9 cellules intérieures) privilégient les portes bleues et les ennemis plus forts ; les salles plus petites privilégient les portes jaunes et les ennemis plus faibles. Parmi les ennemis qui peuvent être vaincus et qui coûtent au plus la moitié des HP du joueur, la moitié inférieure triée par dégâts (arrondie à l’entier supérieur) fournit les gardiens faibles et la moitié supérieure fournit les gardiens forts. Lorsqu’un seul ennemi éligible est sélectionné, il remplit les deux rôles.

### Gardien à haut risque

Au plus un ennemi à haut risque est placé par génération ; il garde l’une des grandes salles les plus vastes entièrement situées dans la sélection et dotées d’une entrée utilisable (les égalités sont départagées aléatoirement). Les candidats à haut risque incluent les ennemis qui coûtent plus de la moitié des HP du joueur, les ennemis invincibles et les ennemis dont la contre-attaque serait mortelle. Les ennemis à haut risque ne sont jamais placés dans les salles ordinaires, les poches ni les corridors non gardés.

### Poches terminales

- **Définition :** une poche terminale contient 1 à 8 cellules séparées de l’itinéraire principal par une seule entrée étroite (les intérieurs en L et en T sont pris en charge), ne contient ni salle large ni téléporteur, et se connecte à l’extérieur à une salle large, un téléporteur ou une jonction. Les poches ne contribuent pas à l’aire des grandes salles.
- **Gardiens, portes et récompenses :** les poches suivent la même règle d’un seul ennemi entre intérieur et entrée, en réutilisant un gardien d’entrée existant le cas échéant. Avec assez d’espace intérieur libre, une poche privilégie un ennemi plus faible à l’intérieur ainsi qu’une récompense, et peut placer une porte jaune à son entrée. Lorsqu’une seule cellule intérieure est disponible pour une récompense, son gardien peut se tenir à l’entrée. Les corridors ordinaires ne reçoivent aucun objet.

### Récompenses et solutions de repli

- **Nombre minimal et cible :** les salles et les poches privilégient au moins une récompense chaque fois qu’il existe des candidats objets et une cellule légale (un objet conservé satisfait ce minimum ; sinon, une cellule de récompense est réservée avant de placer les gardiens, la première récompense d’une poche privilégiant les cellules intérieures plus profondes). Les nouvelles récompenses visent 40 % des cellules intérieures libres restantes, arrondi à l’entier supérieur.
- **Répartition spatiale :** le placement privilégie une parité de damier choisie aléatoirement (comme `1010` / `0101`) et refuse toute série horizontale ou verticale de trois cellules d’objets consécutives (en comptant les récompenses conservées et déjà réservées), ce qui peut réduire le nombre final.
- **Candidats manquants et rapport :** les catégories de candidats manquantes sont ignorées indépendamment (par exemple, l’absence de portes bleues permet tout de même des gardiens forts). La génération signale les salles ou poches qui n’ont pas pu recevoir d’ennemi, de gardien ou de récompense sans enfreindre les cellules occupées, les limites de la sélection ou les règles à haut risque. Les résultats indiquent les nombres placés, le nombre combiné de salles et de poches et la graine aléatoire ; **Générer à nouveau** produit une nouvelle disposition avec les mêmes sélections.

## Remplacer et enregistrer

> **Avertissement :** **Générer et enregistrer** supprime tous les Actors existants dans le calque et la région sélectionnés, à l’exception des instances de `Source.MapActors.Teleporter` et de leurs sous-classes — y compris les événements, les décorations, les portes, les ennemis et les objets — ainsi que leurs surcharges d’instance. Les téléporteurs préservés conservent leurs étiquettes et leurs surcharges ; les tuiles, les AutoTiles, les autres calques et les Actors situés hors du rectangle restent intacts. Si aucun placement ne peut être généré, la carte n’est ni vidée ni enregistrée.

L’enregistrement effectue un enregistrement direct de la carte avec vérification de révision et ajoute une étape d’annulation (y compris les modifications non enregistrées déjà présentes sur cette carte). Une modification concurrente, une classe d’Actor non résolue ou un échec d’enregistrement laisse la carte intacte ; un conflit de révision recharge la carte et exige de recharger la sauvegarde de référence. Consultez [Commandes du menu contextuel des éléments de carte](<../Référence des inscriptions et des hooks.md#commandes-de-menu-contextuel-des-éléments-de-carte>) pour les règles complètes d’écriture et d’annulation.

> **Remarque :** les valeurs de dégâts sont des estimations pour un seul combat à l’état de sauvegarde choisi. La génération ne simule ni la collecte des récompenses, ni la consommation des clés, ni l’usure sur plusieurs combats, ni les dégâts de déplacement spatial (comme Domain et Flank), et ne garantit pas que la carte puisse être résolue.