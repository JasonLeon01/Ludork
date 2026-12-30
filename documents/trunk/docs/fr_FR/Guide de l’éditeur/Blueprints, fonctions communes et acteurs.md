# Blueprints, fonctions communes et acteurs

Créez des classes Blueprint réutilisables sous `Data/Blueprints`, définissez des attributs typés et des composants, placez des instances d’acteur sur les cartes et créez des graphes d’événements visuels.

Après avoir modifié un Blueprint ou une fonction commune, choisissez **Exporter** pour générer le Lua que le jeu exécutera. Pour conserver un graphe inachevé, choisissez **Enregistrer malgré tout**, puis corrigez les erreurs signalées avant l’exportation. Voir [Compilation des Blueprints](<../Scripts Lua et Blueprint/Scripts Blueprint/Flux d’exécution, événements et variables.md#compilation-des-blueprints>).

## Créer un Blueprint

Choisissez **Jeu → Nouveau Blueprint** (ou créez-en un depuis l’Explorateur de fichiers), choisissez une classe parente dérivant de `BPBase` et un chemin sous `Data/Blueprints`. Les valeurs par défaut et les événements du parent sont résolus à travers toute la chaîne d’héritage. Un nouveau Blueprint en mode graphe initialise chaque événement hérité avec une chaîne de nœuds `Event → Parent`, liaisons de paramètres comprises.

La clé d’un Blueprint est son chemin relatif à `Data/Blueprints`, à casse préservée, avec des séparateurs `/` et sans `.json` (par exemple `Actors/Guard`), ce qui correspond à la référence de classe `Data.Blueprints.Actors.Guard`. Les champs de clé acceptent un suffixe `.json` facultatif et normalisent les barres obliques inverses et les espaces en début et fin. Dans les références de classe complètes, chaque point sépare un segment de module (`Data.Blueprints.Actors.json` correspond à la clé `Actors/json`).

Dans le champ `parent` d’un Blueprint, `Data.Blueprints.Actors/Guard` et `Data.Blueprints.Actors\Guard` désignent tous deux `Data.Blueprints.Actors.Guard`. L’héritage et **Cast To** reconnaissent la même classe pour ces trois écritures.

## Valeurs de classe et d’instance

Les attributs de classe fournissent des valeurs par défaut que les instances de carte peuvent surcharger. Les champs énumérés dans `InvalidVars` restent masqués dans l’éditeur de variables.

L’éditeur de Blueprint résout les attributs et les composants sur toute la chaîne d’héritage, en donnant la priorité aux surcharges de l’enfant sur les valeurs par défaut des ancêtres (voir [Composants d’acteur](<Composants d’acteur/Vue d’ensemble.md>)). Lorsque l’`ID` d’un Blueprint sélectionne un membre des données générales, ses `attributes` s’affichent en lecture seule — modifiez ces valeurs dans les données générales.

Dans l’éditeur de Blueprint et dans **Infos acteur**, sélectionnez la racine de l’acteur dans le cadre en pointillés **Composants**. Les variables ordinaires sont regroupées selon la classe, le Mixin de script ou le Blueprint qui les a déclarées en premier. Survolez un titre pour voir la référence de classe complète. Les champs surchargés restent dans leur groupe d’origine. Sélectionnez un composant pour afficher ses membres à la place de ces groupes.

### Ajouter un attribut typé

Cliquez sur **Ajouter un attribut**, saisissez un nom, choisissez un type et définissez sa valeur initiale. Pour `enum`, choisissez un module `Enums.*` dans **kind** et sélectionnez une clé (les listes et les dictionnaires prennent aussi en charge des éléments ou des valeurs d’énumération) ; les champs de fichier peuvent restreindre le sélecteur avec un répertoire de base.

- **Stockage et héritage :** les nouveaux champs enregistrent les déclarations dans `attrDefs` et les valeurs initiales dans `attrs`. Nommer un champ hérité sans valeur locale verrouille le type sur la déclaration héritée et n’ajoute qu’une surcharge `attrs`. Les Blueprints enfants héritent à la fois du type et de la valeur par défaut et ne peuvent pas redéclarer les champs hérités ; supprimer une surcharge rétablit la valeur par défaut héritée. Supprimer un champ déclaré localement retire à la fois sa déclaration et sa valeur, et est bloqué tant qu’un descendant ou une surcharge d’acteur de carte en dépend.
- **Validation :** chaque attribut enregistré doit être déclaré dans les métadonnées, un Mixin de script actif ou les `attrDefs` hérités/locaux. Les déclarations invalides bloquent le chargement et l’enregistrement (en indiquant le Blueprint et l’attribut). Les changements de parent et les suppressions de champs ne peuvent pas rendre les descendants ou les surcharges de carte incompatibles ; **Enregistrer malgré tout** autorise les graphes inachevés mais ne contourne jamais les erreurs d’attribut. Voir [Déclarations d’attributs de Blueprint](<../Scripts Lua et Blueprint/Scripts Blueprint/Schéma des métadonnées et décorateurs.md#déclarations-dattributs-de-blueprint>).

### Aperçu des ressources

Lorsqu’une variable de Blueprint référence une ressource compatible, un aperçu s’affiche à côté du nom de fichier ou de classe. Les entrées typées non connectées des graphes de Blueprint, de fonction commune et de données générales offrent le même aperçu. Survolez le champ pour voir la référence complète et agrandir l’aperçu. Cliquez sur **…** pour changer de ressource. Si l’aperçu échoue, la référence reste disponible pour correction. Connecter l’entrée ou passer au [texte brut](#champs-de-paramètres-en-texte-brut) masque l’aperçu.

Dans **Infos acteur**, la miniature à côté du nom du Blueprint montre l’apparence de la classe. Les champs de ressources affichent les valeurs de l’instance sélectionnée. Si les acteurs sélectionnés ont des références différentes, le champ indique des valeurs multiples et masque la miniature.

- Cliquez sur la miniature d’une image pour ouvrir l’original. Le damier indique les zones transparentes. Un champ de recadrage affiche la région sélectionnée et ses coordonnées. Dans `TextureManager.load`, choisissez `filePath`, puis cliquez sur **…** à côté de `area` pour délimiter la région. Cliquez sur **×** pour effacer `area` et charger l’image entière. Si `filePath` est connecté, le chemin n’est connu qu’à l’exécution et le sélecteur de région est indisponible.
- Une entrée de classe d’acteur affiche l’apparence de l’acteur choisi lorsqu’elle est disponible. Survolez la miniature d’un [matériau](<Matériaux.md#créer-et-affecter>) pour voir l’effet animé.
- Cliquez sur le bouton de lecture à côté de l’icône audio ou de la miniature vidéo pour ouvrir le [lecteur multimédia](<Page d’accueil, espace de travail et raccourcis.md#explorateur-de-fichiers-et-arbre-des-références>). La lecture est initialement en pause.

## Placement des acteurs et Infos acteur

Sélectionnez un Blueprint d’acteur (dérivant de `Engine.Actor`) dans n’importe quel onglet de l’**Explorateur de fichiers** pour l’armer pour le placement, puis cliquez sur une cellule vide d’un calque modifiable en mode acteur pour placer une instance (double-cliquez sur le fichier pour ouvrir son éditeur). Sélectionner un seul acteur placé sur la carte arme aussi son Blueprint pour le placement. Appuyez sur `Escape` avec la carte focalisée pour annuler le placement. Voir [Aperçus des acteurs](<../PreviewHost/Aperçus UI, acteurs, particules et sous-titres.md#aperçus-dacteurs>).

- **Persistance du placement :** changer d’onglet, naviguer dans l’historique, actualiser, localiser des ressources ou sélectionner des fichiers non acteur ne change pas le Blueprint armé. Les Blueprints armés suivent les renommages, les déplacements et Annuler/Rétablir de l’éditeur ; supprimer le Blueprint ou changer sa classe en une classe non acteur annule le placement.
- **Localiser le Blueprint :** faites un clic droit sur un acteur de carte en mode acteur et sélectionnez **Localiser le Blueprint** pour mettre son fichier en évidence dans l’[Explorateur de fichiers](<Page d’accueil, espace de travail et raccourcis.md#explorateur-de-fichiers-et-arbre-des-références>) le plus récemment actif (désactivé sur un espace vide ou sur des acteurs sans Blueprint de projet).
- **Infos acteur :** affiche la référence Blueprint de l’acteur sélectionné (avec **Ouvrir** et **Localiser**), la position de grille `X`/`Y`, le tag et les champs exposés. Les modifications continues de position ou de texte avec le focus fusionnent en une étape d’annulation. Cliquez sur le bouton de réinitialisation à côté d’un champ pour effacer sa surcharge, ou sur **Tout réinitialiser** pour effacer toutes les surcharges de champs de classe et rétablir les valeurs par défaut du Blueprint. Sur les calques masqués, **Infos acteur** reste consultable (y compris la navigation vers le Blueprint) tandis que le tag, la position, les actions de réinitialisation et les champs de classe sont en lecture seule.
- **Annulation et suppression :** placer et supprimer des instances de carte utilise l’annulation de la carte. Supprimer un fichier Blueprint suit les règles de [suppression et récupération des ressources](<Page d’accueil, espace de travail et raccourcis.md#explorateur-de-fichiers-et-arbre-des-références>) : si une instance a été supprimée et enregistrée avant la suppression de son Blueprint, l’annulation de la carte ne peut pas la restaurer tant que le Blueprint est absent. Modifier les champs d’un Blueprint (y compris Annuler/Rétablir) actualise l’apparence des acteurs selon les valeurs par défaut héritées actuelles.

## Mode graphe

Activer **ScriptMixin** masque le graphe et le volet d’aperçu de droite afin que les variables occupent toute la largeur ; le désactiver restaure immédiatement le volet et les largeurs de colonnes précédentes, tout en préservant les données du graphe à travers l’héritage de mode, Annuler/Rétablir et les rechargements.

Chaque graphe commence par un nœud d’entrée **Événement** rouge — connectez sa broche d’exécution pour définir le nœud de départ (les entrées non connectées apparaissent translucides avec une indication ; les Blueprints retombent sur les implémentations héritées, tandis que les graphes de fonction commune et de données générales ne s’exécutent pas). Voir [Flux d’exécution, événements et variables](<../Scripts Lua et Blueprint/Scripts Blueprint/Flux d’exécution, événements et variables.md#événements>).

![Éditeur de Blueprint montrant les attributs de classe à gauche et le graphe d’événement On Collision à droite](../../../images/editor/blueprint-editor.webp)

### Événements, nœuds Parent et connexion par glisser-déposer

- **Ajouter des événements locaux :** cliquez sur **Nouvel événement** pour créer un graphe local (la liste présente les événements hérités sans graphe local ; les graphes locaux existants — même vides — ne peuvent pas être ajoutés une seconde fois). Lorsque la chaîne parente définit l’événement, le nouveau graphe commence par un nœud marron **Parent : Nom de l’événement** relié à l’entrée et à ses paramètres en une étape d’annulation. Le simple affichage d’un onglet d’événement hérité ne crée pas de surcharge et ne modifie pas les données enregistrées.
- **Actions sur les nœuds :** les nœuds Parent sont modifiables et disponibles uniquement dans les Blueprints de classe en mode graphe (ajoutez-les via le sélecteur de nœuds, ou déplacez, copiez et supprimez-les normalement). Faites un clic droit sur un nœud pour déconnecter toutes ses entrées/sorties, le copier ou le supprimer ; faites un clic droit sur le canevas vide pour ajouter, coller ou organiser des nœuds. Les nœuds nouveaux, collés et dupliqués apparaissent au pointeur (ou au centre de la fenêtre d’affichage si celui-ci est à l’extérieur), en préservant la disposition relative et les liaisons internes.
- **Sélecteur par glisser-connecter :** dans tout graphe modifiable de Blueprint, de fonction commune ou de données générales, faites glisser une broche de sortie d’exécution ou de paramètre vers le canevas vide pour ouvrir un sélecteur filtré par broche (les broches d’exécution listent les nœuds avec des entrées d’exécution ; les broches de paramètre listent les nœuds avec au moins une [entrée typée compatible](<../Scripts Lua et Blueprint/Scripts Blueprint/Flux d’exécution, événements et variables.md#connexions-typées>), filtrés par la broche plutôt que par la classe du Blueprint ; le sélecteur du clic droit conserve **Contextuel**).
- **Règles de connexion automatique :** sélectionner un nœud dans le sélecteur issu du glisser le crée et le relie en une étape d’annulation. Les correspondances exactes de type de paramètre ont la priorité sur les correspondances compatibles (les égalités étant départagées par l’ordre de déclaration), et les nouvelles liaisons d’exécution remplacent les précédentes depuis cette sortie. Annuler ne change rien ; déposer directement sur une broche d’entrée connecte des nœuds existants.

### Champs de paramètres en texte brut

Faites un clic droit sur un nœud modifiable dans un graphe de Blueprint, de fonction commune ou de données générales et choisissez **Convertir en champs texte brut** pour modifier tous les paramètres non connectés sous forme de zones de texte (les entrées connectées conservent leurs broches normales) ; choisissez **Rétablir les champs typés** pour revenir en arrière.

- **Conversion de type :** les entrées de chaîne et de fichier préservent le texte ; les nombres et les booléens sont analysés comme des littéraux ; les conteneurs, vecteurs et types composites utilisent la syntaxe JSON (y compris `$type`/`$value` pour les unions) ; les broches d’objet et de fonction conservent la sémantique d’expression (les paramètres littéraux n’acquièrent pas l’évaluation d’expression). Voir [Schéma des métadonnées et décorateurs](<../Scripts Lua et Blueprint/Scripts Blueprint/Schéma des métadonnées et décorateurs.md>).
- **Validation et portée :** le texte invalide reste visible comme brouillon non enregistré avec une erreur, sans écraser la dernière valeur valide, et doit être corrigé avant de rétablir les champs typés ou d’enregistrer (**Enregistrer malgré tout** ne peut pas contourner les erreurs de brouillon ; les erreurs d’enregistrement nomment le graphe et le paramètre). Le mode de saisie et les brouillons persistent lors des changements de graphe uniquement tant que la fenêtre est ouverte, s’effacent à la fermeture, ne sont jamais écrits dans les fichiers du projet ni copiés ; les nœuds nouveaux ou copiés utilisent par défaut les champs typés.

### Raccourcis du graphe

Pour les raccourcis globaux de l’éditeur et les modificateurs principaux, voir [Raccourcis globaux](<Page d’accueil, espace de travail et raccourcis.md#raccourcis-globaux>). Le [débogueur de Blueprints](<Exécution, débogage et empaquetage.md#débogueur-de-blueprints>) permet de suivre l’exécution et d’entrer dans une fonction commune ou un événement parent.

| Raccourci | Action |
|---|---|
| `Ctrl/Command+N` | Ouvrir le sélecteur de nœuds au pointeur |
| `Ctrl/Command+A` | Sélectionner tous les nœuds modifiables du graphe actif |
| `Ctrl/Command+C` | Copier les nœuds sélectionnés et leurs liaisons internes |
| `Ctrl/Command+V` | Coller au pointeur |
| `Ctrl/Command+D` | Dupliquer la sélection au pointeur |
| `Touches fléchées` | Déplacer les nœuds modifiables sélectionnés d’une unité de graphe |
| `Delete` | Supprimer les nœuds modifiables sélectionnés |
| `Ctrl+glisser` sur le canevas vide | Sélectionner par rectangle les nœuds contenus au relâchement |
| `F9` | Ajouter ou supprimer un point d’arrêt si un seul nœud d’exécution accessible est sélectionné |

Le nœud d’entrée virtuel est positionné automatiquement et exclu de la sélection globale, du déplacement par touches, de la duplication et de la suppression (les nœuds d’appel Parent sont modifiables). Les raccourcis cèdent le pas aux champs de saisie focalisés et les actions de modification sont désactivées dans les graphes en lecture seule. Les graphes des membres des données générales n’exposent que les événements du type, n’ont pas d’attributs de classe et n’autorisent pas les nœuds latents (voir [Données générales et configuration des textes](<Données générales et configuration des textes.md>)).

## Héritage

Un Blueprint enfant hérite des champs, des composants et du comportement de son parent. Changer le chemin parent enregistré peut modifier les champs hérités, les événements et la compatibilité des composants ; vérifiez donc avec soin les enfants et les instances de carte concernés. Tous les Blueprints d’une chaîne d’héritage doivent utiliser de façon cohérente soit le mode graphe, soit le mode Mixin de script ; voir [Processus de création des Mixins de script](<../Scripts Lua et Blueprint/Mixins de script/Processus de création.md>).
