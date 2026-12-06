# Flux d’exécution, événements et variables

Les Blueprints définissent les valeurs par défaut des classes et des graphes d’événements visuels dans `Data/Blueprints`, tandis que les fonctions communes fournissent des graphes réutilisables partagés entre Blueprints. Voir [Blueprints, fonctions communes et acteurs](<../../Guide de l’éditeur/Blueprints, fonctions communes et acteurs.md>) pour l’utilisation dans l’éditeur. Les Blueprints Mixin de script définissent leurs événements en [Lua](<../Mixins de script/Processus de création.md>) et n’exécutent pas de graphes.

## Événements

Un événement se déclare avec `type = "event"`. Son nœud d’entrée Event expose des sorties de paramètres ordonnées et une unique sortie d’exécution.

- **Exécution locale et repli** : La connexion d’exécution sélectionne le premier nœud à exécuter. Si elle n’est pas connectée, le graphe local ne s’exécute pas ; un Blueprint de classe recherche alors une implémentation dans sa chaîne de parents, en ignorant les graphes d’ancêtres vides. Les fonctions communes et les graphes de données générales n’ont pas de repli sur les événements hérités.
- **Graphes membres des données générales** : Les graphes de données générales s’exécutent comme des capacités synchrones, et non comme des événements de Blueprint hérités. `Source.Gameplay.GeneralDataGraphAbility` active le graphe sélectionné avec `GameplayEventData` comme propriétaire. Un nœud de départ `null` renvoie `NoGraph`. Les nœuds latents sont invalides dans les graphes de données générales, et les erreurs d’exécution se propagent à l’appelant.

## Appels d’événements parents

Les nouveaux Blueprints en mode graphe et les graphes d’événements locaux nouvellement ajoutés s’initialisent avec une connexion `Event → Parent` dès qu’un ancêtre déclare le même événement, avec des connexions de données initiales qui transmettent chaque paramètre d’événement à l’entrée Parent correspondante. Un événement personnalisé d’un Blueprint parent sans signature de métadonnées n’a aucune entrée de paramètre. Les graphes existants ne sont pas remplis automatiquement, et les graphes de Mixin de script sont inactifs.

Un nœud Parent possède une entrée d’exécution, une sortie d’exécution, des entrées de données typées correspondant aux paramètres de l’événement, et aucune broche de receveur ni de données de retour. Il résout l’implémentation de l’événement au-dessus de la classe qui possède le graphe courant.

- **Résolution des arguments** : Chaque entrée fournit sa valeur connectée ou, lorsqu’elle n’est pas connectée, sa valeur par défaut. Le tableau d’arguments suit les règles de longueur et de repli de `SUPER` : les arguments manquants ou `nil` peuvent reprendre le contexte d’événement de l’appelant.
- **Trous `nil` et remplacements** : Une entrée `nil` n’efface pas l’argument d’événement d’origine, et les valeurs situées après un trou `nil` sont soumises à la même limite de longueur de tableau. Les arguments non `nil` à l’intérieur de cette limite — y compris `false` — remplacent les valeurs d’événement correspondantes.

[GlobalFunctions.Utils.SUPER](<../Fonctions de nœud/Utils.md>) invoque un événement parent depuis Lua ou les Blueprints via `SUPER(obj, params)`. Les méthodes d’instance ordinaires utilisent l’entrée `self` décrite dans [Receveurs des méthodes d’instance](#receveurs-des-méthodes-dinstance).

## Fonctions communes

Les fonctions communes partagent le contexte local et le propriétaire de graphe de l’appelant, y compris au travers d’appels imbriqués. `SELF` et les receveurs d’instance par défaut désignent donc ce même propriétaire.

## Sémantique d’exécution

Les métadonnées des nœuds et les connexions du graphe régissent la manière dont l’exécution circule dans un graphe :

- **`Pure = true`** : Supprime les broches d’entrée et de sortie d’exécution. Avoir des valeurs de retour n’implique pas la pureté.
- **`ExecSplit`** : Fait correspondre des sorties d’exécution nommées aux valeurs de retour du runtime.
- **`Latent`** : Renvoie une `Engine.AsyncOperation`, suspend le graphe et le reprend le long des sorties d’état déclarées.
- **Suppression des réentrées** : Chaque événement de Blueprint ignore les déclenchements répétés pour la même instance de graphe et la même clé d’événement tant que des nœuds latents de l’exécution en cours sont en attente. Une fois tout le travail latent résolu, les nouveaux déclenchements sont acceptés. Des instances de graphe et des clés d’événement différentes s’exécutent indépendamment.
- **`LoopNode`** : Déclare des sorties d’exécution de corps de boucle et de fin de boucle.
- **Cardinalité des broches** : Les connexions de données relient des broches typées compatibles, et les connexions d’exécution relient des broches de flux. Chaque sortie d’exécution accepte une connexion ; les entrées d’exécution en acceptent plusieurs. Les sorties de données acceptent plusieurs connexions ; chaque entrée de données en accepte une.

Les interrogations d’événements et l’exécution au runtime opèrent sur les userdata natifs `Engine.Graph`. `GraphData` brut ne permet que l’inspection des événements au moment de la définition, et les contextes d’exécution locaux contiennent l’état propre à chaque invocation plutôt que des graphes exécutables. Pour construire un graphe sans classe parente, passez la chaîne en lecture seule `Engine.Graph.NO_PARENT_CLASS` (`"NOT_WRITTEN"`) comme `parentClassName` de `Graph.new` ; le paramètre `parent` fournit indépendamment le propriétaire du graphe.

### Annulation de l’exécution latente

Appelez `operation:cancel()` ou `Engine.latentManager:cancel(operation)` pour annuler les exécutions d’événements en attente — y compris les nœuds et les boucles en attente — sans exécuter les sorties en aval ni les callbacks de fin. Voir [AsyncOperation](<../Modules globaux et Core/Core Modules/Engine/Événements et racine du module.md#asyncoperation>) pour le contrat d’opération commun à Lua et aux Blueprints.

## Receveurs des méthodes d’instance

Chaque nœud de méthode d’instance expose une entrée `self` typée, y compris pour les méthodes héritées par le Blueprint courant. Une connexion explicite ou une valeur saisie sélectionne le receveur ; si ni l’une ni l’autre n’est définie, la valeur par défaut déclarée `"self"` se résout vers le propriétaire du graphe. Les valeurs `nil` connectées, les receveurs incompatibles et les propriétaires manquants lèvent une erreur avant l’exécution de la méthode.

- **Disposition des paramètres** : Les noms de méthode courts, `self.method` et les chemins complets partagent un même ordre de paramètres et transmettent le receveur une seule fois. Les `params` enregistrés placent le receveur à l’indice `0` : un `"self"` stocké sélectionne le propriétaire, tandis qu’une entrée non définie utilise la valeur par défaut déclarée. Les connexions de paramètres utilisent les mêmes indices à partir de zéro. Les fonctions statiques et les charges utiles d’événements n’ont pas d’emplacement de receveur.
- **Graphes de données générales** : Dans les graphes de données générales, le propriétaire est `GameplayEventData`. Connectez son `target` (ou un autre objet) à `self` pour appeler une méthode d’acteur.

## Connexions typées

Le validateur de graphe vérifie les connexions des broches de données par rapport aux types déclarés :

- **Unions** : Une valeur se connecte à une union lorsqu’au moins une branche accepte son type. Une sortie d’union ne se connecte que lorsque la cible accepte toutes les branches.
- **Conteneurs** : Les listes, les dictionnaires et les tuples appliquent les règles de compatibilité récursivement.
- **Héritage** : Les types dérivés se connectent à leurs bases déclarées.
- **Nombres et vecteurs** : `int` se connecte à `float`, tandis que `float` vers `int` et les conversions entre types de vecteurs SFML distincts sont rejetées.
- **`any`** : Autorise des connexions dynamiques dont les valeurs réelles au runtime sont vérifiées à l’invocation.
- **Énumérations** : Les broches d’énumération conservent leur schéma d’énumération, mais vérifient la compatibilité à l’aide du type sous-jacent du module : `string`, `bool`, `int` ou `float`. Elles se connectent aux broches scalaires compatibles et à d’autres énumérations compatibles, y compris à l’intérieur de conteneurs et d’unions. Les énumérations d’entiers se connectent aux entrées `float` ; les énumérations `float` ne peuvent pas se connecter aux entrées `int`. Les valeurs n’ont pas besoin de correspondre à un choix nommé actuel.

> **Remarque :** Les connexions incompatibles apparaissent en rouge après le chargement ou le collage d’un graphe, avec une infobulle qui explique l’incompatibilité. Corrigez-les avant d’effectuer un enregistrement normal.

## Valeurs par défaut et références

Les nouvelles entrées commencent avec leur valeur par défaut déclarée ou un littéral valide pour leur type ; les entrées d’objet et de fonction qui n’ont ni l’un ni l’autre restent non définies. Les littéraux enregistrés doivent correspondre au type déclaré, même lorsque la broche est connectée. Les littéraux invalides apparaissent comme des erreurs et bloquent l’enregistrement normal, et les valeurs connectées sont vérifiées au runtime. Voir [Fonctions et événements](<Schéma des métadonnées et décorateurs.md#fonctions-et-événements>) pour les déclarations de valeurs par défaut et de retours des métadonnées.

Un sélecteur d’énumération affiche les clés et enregistre la valeur scalaire sous-jacente ; il relit le fichier d’énumération chaque fois que le sélecteur s’ouvre ou retrouve le focus. Une valeur enregistrée inconnue est conservée avec un message d’information, tandis qu’une valeur d’un mauvais type scalaire est invalide. Les champs texte brut attendent la valeur scalaire, et non la clé affichée. Voir [Schémas d’énumération](<Schéma des métadonnées et décorateurs.md#schémas-dénumération>) pour des exemples de module et de métadonnées.

## Attributs de classe

Un Blueprint stocke les valeurs d’attributs dans `attrs` et déclare les variables nouvellement introduites dans l’objet `attrDefs` situé au même niveau, avec un `type` explicite ; **Ajouter un attribut** écrit les deux. Les champs hérités des métadonnées, des Mixins de script et des Blueprints ancêtres portent déjà leurs déclarations : un Blueprint enfant ne remplace donc que la valeur dans `attrs`. Les nœuds d’accès aux champs et Infos acteur utilisent ce type hérité, y compris l’identité d’énumération et les types de conteneurs imbriqués.

> **Important :** Les déclarations manquantes, les valeurs incompatibles et les déclarations en double font échouer le chargement, aussi bien dans l’éditeur qu’au runtime. Ni l’enregistrement global ni **Enregistrer malgré tout** ne contournent la validation du schéma de classe.

Les valeurs remplacées des acteurs de carte sont validées selon le même schéma de classe résolu. Voir [Déclarations d’attributs de Blueprint](<Schéma des métadonnées et décorateurs.md#déclarations-dattributs-de-blueprint>) pour des exemples JSON.

## Définitions de classes et durée de vie de session

Les instances de `ClassDict` au sein d’une même VM Lua partagent les classes résolues, les tables de définition et les modèles de graphe compilés. Toute modification des définitions de classes JSON ou des modèles de graphe exige un redémarrage ; le [rechargement à chaud de Lua](<../Runtime Lua et modules.md#rechargement-à-chaud-de-lua>) ne met à jour que les fonctions de script compatibles.

`ClassDict:getData(path)` — également exposé sous le nom `Global.Data.GetClassData(path)` dans le Gameplay par défaut — emprunte le même chemin de résolution que `get` et renvoie la table de définition JSON du résolveur. Les chemins inconnus lèvent une erreur, et les classes de modules Lua sans définition JSON renvoient `nil`. Des lectures répétées au sein d’une même VM renvoient la même table : utilisez `copy` ou `deepcopy` lorsque vous avez besoin d’une copie indépendante.

Modifier cette table renvoyée affecte les lectures de définition suivantes, mais ne reconstruit ni les classes générées, ni les enregistrements de valeurs par défaut d’instance, ni les modèles compilés ; les nouvelles instances et les interrogations d’événements exécutables utilisent les résultats générés précédemment.