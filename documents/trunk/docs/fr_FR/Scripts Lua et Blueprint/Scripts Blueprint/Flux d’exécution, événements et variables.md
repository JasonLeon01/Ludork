# Flux d’exécution, événements et variables

Les Blueprints définissent les valeurs par défaut des classes et des graphes d’événements visuels dans `Data/Blueprints`, tandis que les fonctions communes fournissent des graphes réutilisables partagés entre Blueprints. Voir [Blueprints, fonctions communes et acteurs](<../../Guide de l’éditeur/Blueprints, fonctions communes et acteurs.md>) pour l’utilisation dans l’éditeur. Les Blueprints Mixin de script définissent leurs événements en [Lua](<../Mixins de script/Processus de création.md>) et n’exécutent pas de graphes.

## Compilation des Blueprints

**Exporter** traduit chaque événement dont l’entrée est connectée en méthode ou en fonction Lua — par exemple, un branchement dont seule la sortie vraie est reliée devient une condition Lua protégeant l’appel suivant. À la première utilisation, le jeu charge le code Lua généré et ses métadonnées, puis appelle directement ces méthodes sans parcourir les connexions enregistrées.

L’exportation écrit `compiledContent` à la racine de chaque fichier JSON de Blueprint ou de fonction commune, ainsi que dans chaque objet `members.<ID>._graph` existant des données générales. Cet objet contient exactement deux champs : `lua` contient la classe ou les fonctions générées, et `meta` contient le code renvoyant une table `_METADATA` de données pures. Le jeu choisit son mode de chargement selon le type des champs ; les deux doivent être des tableaux de lignes de code source ou des chaînes de bytecode encodé en Base64.

Dans un projet modifiable, chaque champ est un tableau ordonné et non vide de chaînes de caractères commençant par un commentaire de génération automatique. Chaque élément stocke une ligne de code Lua sans saut de ligne final (les lignes vides sont représentées par `""`), et l’exportation coupe les lignes trop longues lors de la génération. Avant de transmettre le code à `luac` ou de le charger, l’éditeur et le runtime réunissent les éléments dans l’ordre avec un seul saut de ligne LF (`\n`) entre eux.

Conservez le fichier JSON complet sous gestion de versions : modifiez le graphe, les attributs ou le script du Mixin, puis lancez **Exporter** pour régénérer les deux tableaux au lieu de modifier le code généré à la main. Si un projet existant utilise encore un ancien format, relancez **Exporter** avant le lancement ou l’empaquetage. Pour les options de bytecode, voir [Empaquetage du code Blueprint](<../../Guide de l’éditeur/Exécution, débogage et empaquetage.md#empaquetage-du-code-blueprint>).

L’exportation écrit aussi le code Lua du [débogueur de Blueprints](<../../Guide de l’éditeur/Exécution, débogage et empaquetage.md#débogueur-de-blueprints>) dans `EditorCache/BlueprintDebug.json`. Le lancement ordinaire et l’empaquetage utilisent le code intégré sans appel au débogueur à chaque nœud et ne dépendent pas du cache.

L’éditeur enregistre séparément les [points d’arrêt et les espions](<../../Guide de l’éditeur/Exécution, débogage et empaquetage.md#paramètres-du-débogueur>) dans `EditorCache/BlueprintDebuggerSettings.json`. L’exportation ne remplace pas ces réglages.

Le débogage en direct vérifie le cache avant le lancement. Si le cache manque ou est endommagé, relancez **Exporter**. Au premier chargement d’un graphe, les sources `lua` et `meta` lues par le jeu doivent correspondre à l’exportation qui a produit le code de débogage. En cas de différence, le jeu refuse de charger ce graphe. Vérifiez si [un fichier du répertoire de données utilisateur remplace la ressource du projet](<../../Guide de l’éditeur/Paramètres du projet et organisation des ressources.md#résolution-des-ressources-au-runtime>), puis exportez à nouveau le projet et relancez le jeu.

- **Invalidation à l’enregistrement** : Enregistrer une modification du comportement d’un graphe ou d’une définition de classe efface la sortie obsolète de cette ressource ; un simple déplacement de nœuds la conserve.
- **Exportation incrémentale** : L’exportation vérifie les classes parentes, les chemins des Mixins, les métadonnées, les énumérations, les déclarations de types, le générateur et le contenu généré existant ; elle régénère les sorties absentes ou modifiées tout en laissant les fichiers inchangés intacts. Modifier uniquement le corps d’une méthode Lua manuscrite suit les règles habituelles de rechargement à chaud.
- **Validation et erreurs** : L’exportation vérifie les deux blocs intégrés et le code de débogage avec `luac -p` avant d’écrire le lot de fichiers. En cas d’erreur de compilation, corrigez la ressource, l’événement ou le nœud signalé puis relancez l’exportation. Charger un contenu généré absent ou invalide au runtime lève une erreur ; reconstruisez le paquet après avoir corrigé le projet.

## Événements

Un événement se déclare avec `type = "event"`. Son nœud d’entrée Event expose des sorties de paramètres ordonnées et une unique sortie d’exécution.

- **Exécution locale et repli** : La connexion d’exécution sélectionne le premier nœud à exécuter. Si elle n’est pas connectée, le graphe local ne s’exécute pas ; un Blueprint de classe recherche alors une implémentation dans sa chaîne de parents, en ignorant les graphes d’ancêtres vides. Les fonctions communes et les graphes de données générales n’ont pas de repli sur les événements hérités.
- **Graphes membres des données générales** : Les graphes de données générales s’exécutent comme des capacités synchrones, et non comme des événements de Blueprint hérités. `Source.Gameplay.GeneralDataGraphAbility` active le graphe sélectionné avec `GameplayEventData` comme propriétaire. Un nœud de départ `null` renvoie `NoGraph`. Les nœuds latents sont invalides dans les graphes de données générales, et les erreurs d’exécution se propagent à l’appelant.

Pour une capacité de membre personnalisée, chargez le module `Global.Blueprint` sous le nom `Blueprint`. L’expression `Blueprint.Functions(member._graph, generalType, memberID)[eventName]` sélectionne la fonction générée. Passez séparément la clé du type et l’identifiant du membre, sans les modifier. Les événements d’un même membre partagent la table de fonctions mise en cache. Par exemple, `Blueprint.Functions(member._graph, "Item", "BreakWall").onUse` sélectionne l’événement d’utilisation de l’objet qui brise les murs dans le modèle Tour magique.

## Appels d’événements parents

Les nouveaux Blueprints en mode graphe et les graphes d’événements locaux nouvellement ajoutés s’initialisent avec une connexion `Event → Parent` dès qu’un ancêtre déclare le même événement, avec des connexions de données initiales qui transmettent chaque paramètre d’événement à l’entrée Parent correspondante. Un événement personnalisé d’un Blueprint parent sans signature de métadonnées n’a aucune entrée de paramètre. Les graphes existants ne sont pas remplis automatiquement, et les graphes de Mixin de script sont inactifs.

Un nœud Parent possède une entrée d’exécution, une sortie d’exécution, des entrées de données typées correspondant aux paramètres de l’événement, et aucune broche de receveur ni de données de retour. Il résout l’implémentation de l’événement au-dessus de la classe qui possède le graphe courant.

- **Résolution des arguments** : Chaque entrée fournit sa valeur connectée ou, lorsqu’elle n’est pas connectée, sa valeur par défaut. Le tableau d’arguments suit les règles de longueur et de repli de `SUPER` : les arguments manquants ou `nil` peuvent reprendre le contexte d’événement de l’appelant.
- **Trous `nil` et remplacements** : Une entrée `nil` n’efface pas l’argument d’événement d’origine, et les valeurs situées après un trou `nil` sont soumises à la même limite de longueur de tableau. Les arguments non `nil` à l’intérieur de cette limite — y compris `false` — remplacent les valeurs d’événement correspondantes.

[GlobalFunctions.Utils.SUPER](<../Fonctions de nœud/Utils.md>) invoque un événement parent depuis Lua ou les Blueprints via `SUPER(obj, params)`. Les méthodes d’instance ordinaires utilisent l’entrée `self` décrite dans [Receveurs des méthodes d’instance](#receveurs-des-méthodes-dinstance).

## Fonctions communes

`Global.Data.GetCommonFunction(name)` résout une fonction commune compilée par son chemin relatif à `Data/CommonFunctions` sans extension, et lève une erreur si la ressource ou l’entrée est absente. Appeler la fonction renvoyée retourne directement les valeurs du dernier nœud, tandis que `GlobalFunctions.Utils.RunCommonFunction(name)` l’invoque et rassemble tous ses résultats dans une table dont le champ `n` compte chaque position de retour (y compris les `nil` intermédiaires et finaux ; utilisez `table.unpack(results, 1, results.n)` pour les récupérer). Les appels imbriqués partagent les variables locales et le propriétaire de l’appelant, dont `SELF` et le receveur par défaut des méthodes d’instance.

## Sémantique d’exécution

Les métadonnées des nœuds et les connexions du graphe régissent la manière dont l’exécution circule dans un graphe :

- **`Pure = true`** : Supprime les broches d’entrée et de sortie d’exécution. Avoir des valeurs de retour n’implique pas la pureté.
- **`ExecSplit`** : Fait correspondre des sorties d’exécution nommées aux valeurs de retour du runtime.
- **`Latent`** : Renvoie une `Engine.AsyncOperation`. Lorsqu’un état signalé correspond à plusieurs sorties, leurs branches s’exécutent dans l’ordre déclaré dans `LatentStates`. Une boucle contenant du travail asynchrone attend la fin de chaque itération avant de passer à la suivante.
- **Suppression des réentrées** : En mode graphe, une instance ignore tout nouveau déclenchement du même événement pendant son exécution ou tant que des opérations latentes restent en attente. Les autres instances et événements s’exécutent indépendamment.
- **`LoopNode`** : Déclare des sorties d’exécution de corps de boucle et de fin de boucle. Voir [`ForEach`](<../Fonctions de nœud/Container.md#container>) pour la longueur des tableaux, les positions vides et l’ordre d’itération.
- **Cardinalité des broches** : Les connexions de données relient des broches typées compatibles, et les connexions d’exécution relient des broches de flux. Chaque sortie d’exécution accepte une connexion ; les entrées d’exécution en acceptent plusieurs. Les sorties de données acceptent plusieurs connexions ; chaque entrée de données en accepte une.

### Annulation de l’exécution latente

Appelez `operation:cancel()` ou `Engine.latentManager:cancel(operation)` pour annuler une opération en cours et interrompre toutes les exécutions qui l’attendent (annuler une opération déjà terminée reste sans effet). Si une branche annule l’opération en cours ou détruit l’acteur propriétaire, cette exécution ignore les nœuds suivants, les autres branches correspondantes, les itérations restantes et les callbacks de fin.

Si une branche lève une erreur, seule l’exécution en échec cesse de recevoir les notifications ; les autres exécutions qui attendent la même opération restent abonnées. Voir [AsyncOperation](<../Modules globaux et Core/Core Modules/Engine/Événements et racine du module.md#asyncoperation>) pour le contrat d’opération commun à Lua et aux Blueprints.

Si votre code Lua suspend une coroutine dans un événement de Blueprint, cet événement reste verrouillé sur l’instance jusqu’à la fin de l’exécution. Utilisez `asyncio.cancel_task(task)` pour annuler une [tâche planifiée](<../../Premiers pas/Ludork Lua avancé.md#tâches-coopératives-et-lots-de-fichiers>). Pour une coroutine gérée directement, appelez `coroutine.close(thread)`. Abandonner la dernière référence ne garantit pas la libération immédiate du verrou de l’événement.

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

**Cast To** vérifie si un objet appartient à une classe native, à une classe Lua ou à un Blueprint du projet. Ce nœud pur possède une entrée de données `value` et une sortie `result` du type choisi. Il renvoie le même objet si celui-ci appartient à la classe cible ou à une sous-classe. Si l’entrée est vide ou incompatible, il renvoie `nil`. Vérifiez le résultat avec **Is Valid Value** et utilisez **IF** avant d’appeler une méthode sur cet objet. Les services marqués `StaticOnly`, comme `GlobalCore.Display`, proposent des fonctions utilisables dans les graphes, mais ne peuvent pas servir de cibles à **Cast To**.

Par exemple, reliez une sortie `Actor` à **Cast To Character**, puis utilisez la broche `Character` obtenue pour appeler des méthodes qui exigent un receveur `Character`. Pour un Blueprint du projet, vérifiez le chemin complet dans le titre du nœud (par exemple `Cast To Actors/Guard`). Deux Blueprints partageant le même parent restent des classes distinctes : un Cast de l’un vers l’autre renvoie `nil`. Si la classe cible est introuvable, corrigez le nœud avant l’exportation.

> **Remarque :** Les connexions incompatibles apparaissent en rouge après le chargement ou le collage d’un graphe, avec une infobulle qui explique l’incompatibilité. Corrigez-les avant d’effectuer un enregistrement normal.

## Valeurs par défaut et références

Les nouvelles entrées commencent avec leur valeur par défaut déclarée ou un littéral valide pour leur type ; les entrées d’objet et de fonction qui n’ont ni l’un ni l’autre restent non définies. Les littéraux enregistrés doivent correspondre au type déclaré, même lorsque la broche est connectée. Les littéraux invalides apparaissent comme des erreurs et bloquent l’enregistrement normal, et les valeurs connectées sont vérifiées au runtime. Voir [Fonctions et événements](<Schéma des métadonnées et décorateurs.md#fonctions-et-événements>) pour les déclarations de valeurs par défaut et de retours des métadonnées.

Chaque fois qu’un nœud utilise un conteneur ou une autre valeur modifiable provenant d’une entrée non connectée, il en reçoit une copie indépendante. L’expression d’entrée est évaluée une seule fois au chargement du code généré ; les copies conservent les références aux acteurs, composants et ressources, tandis que les entrées reliées à une même sortie partagent son résultat.

Un sélecteur d’énumération affiche les clés et enregistre la valeur scalaire sous-jacente ; il relit le fichier d’énumération chaque fois que le sélecteur s’ouvre ou retrouve le focus. Une valeur enregistrée inconnue est conservée avec un message d’information, tandis qu’une valeur d’un mauvais type scalaire est invalide. Les champs texte brut attendent la valeur scalaire, et non la clé affichée. Voir [Schémas d’énumération](<Schéma des métadonnées et décorateurs.md#schémas-dénumération>) pour des exemples de module et de métadonnées.

## Attributs de classe

Un Blueprint stocke les valeurs d’attributs dans `attrs` et déclare les variables nouvellement introduites dans l’objet `attrDefs` situé au même niveau, avec un `type` explicite ; **Ajouter un attribut** écrit les deux. Les champs hérités des métadonnées, des Mixins de script et des Blueprints ancêtres portent déjà leurs déclarations : un Blueprint enfant ne remplace donc que la valeur dans `attrs`. Les nœuds d’accès aux champs et Infos acteur utilisent ce type hérité, y compris l’identité d’énumération et les types de conteneurs imbriqués.

Les Blueprints d’acteur déclarent [les composants nommés](<Schéma des métadonnées et décorateurs.md#composants-nommés-des-acteurs>) dans `components`. Les surcharges de leurs membres sont indexées par nom dans `componentOverrides`. Exportez les modifications et redémarrez le jeu pour utiliser la classe mise à jour.

> **Important :** Les déclarations manquantes, les valeurs incompatibles et les déclarations en double font échouer le chargement, aussi bien dans l’éditeur qu’au runtime. Ni l’enregistrement global ni **Enregistrer malgré tout** ne contournent la validation du schéma de classe.

Les valeurs remplacées des acteurs de carte sont validées selon le même schéma de classe résolu. Voir [Déclarations d’attributs de Blueprint](<Schéma des métadonnées et décorateurs.md#déclarations-dattributs-de-blueprint>) pour des exemples JSON.

## Définitions de classes et durée de vie de session

Les instances de `ClassDict` d’une même machine virtuelle Lua partagent les classes résolues et les tables de définition, et la VM met également en cache les fonctions générées. Après modification des définitions de Blueprints ou des graphes, exportez le projet et redémarrez le jeu ; le [rechargement à chaud de Lua](<../Runtime Lua et modules.md#rechargement-à-chaud-de-lua>) n’actualise que les fonctions manuscrites compatibles.

Sur les plateformes natives, le Gameplay par défaut peut pré-décoder des définitions de Blueprints à partir des fichiers déjà lus pendant le chargement initial (jusqu’à 64 Kio par fichier et 512 Kio au total), les autres définitions restant décodées à la demande. En cas d’échec, le chargeur conserve les octets d’origine afin de signaler l’erreur lorsque la classe est demandée.

`Global.Blueprint.PrepareClass(content, path)` reçoit la table `compiledContent` exportée et le chemin complet de la classe, puis prépare les blocs Lua et de métadonnées sans les exécuter ni charger la classe parente. Elle ne renvoie aucune valeur, lève une erreur sur une entrée mal formée et est ignorée lorsque le débogueur de Blueprints est connecté. Un appel ultérieur à `Global.Blueprint.LoadClass(content, path)` ne réutilise ces blocs que si la table, le chemin, l’encodage et les sources correspondent.

`ClassDict:getData(path)` — également exposé sous le nom `Global.Data.GetClassData(path)` dans le Gameplay par défaut — emprunte le même chemin de résolution que `get` et renvoie la table de définition JSON du résolveur. Les chemins inconnus lèvent une erreur, et les classes de modules Lua sans définition JSON renvoient `nil`. Des lectures répétées au sein d’une même VM renvoient la même table : utilisez `copy` ou `deepcopy` lorsque vous avez besoin d’une copie indépendante.

Modifier la table renvoyée affecte les lectures suivantes de la définition, mais les nouvelles instances et les requêtes d’événements continuent d’utiliser la classe chargée, ses valeurs par défaut d’instance et ses méthodes générées.
