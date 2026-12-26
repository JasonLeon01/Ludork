# Données générales et configuration des textes

Créez des bases de données de projet structurées sous `Data/General`, déclarez des variables du jeu partagées au runtime et configurez des styles de texte enrichi réutilisables dans la configuration de texte.

Les données générales conviennent aux ennemis, objets, équipements, préréglages de joueur, états et autres enregistrements partagés entre cartes et Blueprints. Chaque fichier JSON définit un schéma de type et ses membres nommés ; les fenêtres Formulaire, Tableau et graphes de capacité des membres partagent un seul document et un seul historique Annuler/Rétablir.

## Structure des types

| Clé | Rôle |
|---|---|
| `params` | Définitions de champs ordonnées avec `type`, `defaultValue`, un `comment` facultatif et des schémas récursifs pour les énumérations et les conteneurs. |
| `members` | Enregistrements nommés stockant des valeurs pour chaque champ du schéma. |
| `events` | Noms d’événements ordonnés facultatifs ; chaque membre peut définir un graphe indépendant par événement. |

### Types et énumérations pris en charge

Les types pris en charge comprennent les chaînes, booléens, entiers, flottants, fichiers, listes, dictionnaires, `sf.Vector2f/i/u`, `sf.Vector3f/i/u`, `sf.Color`, `sf.IntRect` et `any` (préserve les types littéraux JSON hétérogènes sans évaluer les chaînes). La composition des énumérations, tuples et unions suit [Schéma de métadonnées et décorateurs](<../Scripts Lua et Blueprint/Scripts Blueprint/Schéma des métadonnées et décorateurs.md>) ; choisissez une branche d’union avant de saisir sa valeur.

Les champs nouveaux et modifiés écrivent des objets `type` récursifs complets — tels que `{ "list": "int" }` ou `{ "dict": "int", "key": { "enum": "Enums.GeneralData.Item", "valueType": "string" } }` — tandis que les anciens `"type": "list"` + `itemType` et `"type": "dict"` + `valueType` restent lisibles.

- **Ajout ou modification de champs d’énumération :** dans **Ajouter un champ** / **Modifier le champ**, choisissez `enum`, sélectionnez son module dans **kind**, choisissez un type de valeur scalaire inféré ou explicite (les énumérations de projet gérées utilisent `string` ; les énumérations sources vides exigent un type scalaire explicite) et définissez une valeur par défaut. Les dictionnaires sélectionnent les types de clé et de valeur indépendamment. Les sélecteurs écrivent directement dans `type` sans enregistrer de champs `kind` ou `reference` distincts.
- **Énumérations gérées intégrées :** référencez les clés Item avec `{ "enum": "Enums.GeneralData.Item", "valueType": "string" }`, les clés de type avec `Enums.GeneralDataKey`, les animations avec `Enums.Animation` et les particules avec `Enums.Particle` (y compris dans les listes, les clés et valeurs de dictionnaires, les tuples et les unions). Les sélecteurs reflètent les ajouts, renommages et suppressions non enregistrés.
- **Règles des énumérations :** les sélecteurs d’énumération de chaînes incluent **— Aucun —** (`""`), conservent les valeurs non vides inconnues (la validation vérifie le type scalaire plutôt que l’appartenance aux options), préservent les espaces et guillemets littéraux dans les ID, et autorisent les collections gérées vides. Les lignes de dictionnaire à clé d’énumération restent en attente jusqu’à la sélection d’une clé non vide et unique, afin qu’aucune clé provisoire ne soit enregistrée. Les déclarations d’énumération comptent comme dépendances même si aucun membre ne les utilise.
- **Schémas hérités et invalides rejetés :** le chargement échoue en cas de sous-types manquants, de champs de membre manquants ou inconnus ne commençant pas par un tiret bas, de types incompatibles, de `linkedType`, de l’ancien décorateur `GeneralDataVars` et de l’ancien protocole `reference`.
- **Commentaires de champs :** saisissez dans **Commentaire** des info-bulles facultatives en anglais simple (omis quand ils sont vides ; affichés au survol des étiquettes du Formulaire et des en-têtes du Tableau ; ce ne sont ni des clés de localisation ni des données de membre).

### Renommage des types et des ID de membres

- **Renommage de types :** met à jour les chemins de modules reconnus dans les JSON modifiables (y compris les auto-références et les modules réaffectés en cas de collision d’identifiants). Les dépendances de métadonnées Lua apparaissent dans l’arbre de références mais doivent être mises à jour manuellement. Retirez et enregistrez toutes les dépendances avant de supprimer un type référencé.
- **Renommage des ID de membres** (**Modifier l’ID**) : met à jour les références de membres typées dans les valeurs par défaut, les champs de Blueprint et de carte, les paramètres de graphe et les conteneurs (y compris les clés de dictionnaire). Les valeurs héritées sont mises à jour à leur définition déclarante sans créer de surcharges enfants ou de carte. Les renommages d’animations et de particules mettent à jour de la même façon les références scalaires typées. Une collision de clés de dictionnaire rejette le renommage entier. Annuler/Rétablir suit [Édition et enregistrement](<Page d’accueil, espace de travail et raccourcis.md#édition-et-enregistrement>) ; mettez à jour manuellement les chaînes arbitraires et les sources Lua/C++.

## Workflow de création

1. Ouvrez **Base de données → Données générales** (`F10`).
2. Sélectionnez un type, ou faites un clic droit sur la bande d’onglets de types pour en créer un.
3. Définissez les champs avant de créer de nombreux membres (faites un clic droit sur le nom d’un champ du Formulaire pour modifier sa définition).
4. Ajoutez des membres et saisissez leurs valeurs. Faites un clic droit sur un membre dans la liste ou le Tableau pour modifier son ID, le dupliquer, le supprimer ou ouvrir son graphe de capacité.
5. Gérez les événements depuis le menu contextuel de l’onglet du type, puis ouvrez les graphes des membres via **Éditer le graphe de capacité**. Renommer ou supprimer un événement met à jour tous les graphes des membres.
6. Inspectez les références avant de renommer ou de supprimer des types ou des membres, puis enregistrez.

- Les **champs de fichier** affichent les miniatures des images et des vidéos ou les boutons de lecture audio dans le Formulaire et le Tableau. Dans le Tableau, cliquez sur **Édition** pour changer la référence dans le Formulaire. Les listes et dictionnaires du Formulaire affichent aussi un aperçu de chaque fichier.
- **Modules Lua générés :** **Enregistrer** écrit les modifications dans les fichiers JSON source. **Exporter** lit les données générales, les animations et les particules enregistrées et génère `Enums.GeneralDataKey`, chaque `Enums.GeneralData.<TypeName>` (par exemple `require("Enums.GeneralData.Item")` expose `Item.EnemyBook`), `Enums.Animation`, `Enums.Particle` et `Source.Configs.GeneralDataTypes` (avec sa déclaration LuaLS). Conservez les sources JSON dans Git, qui ignore les fichiers Lua générés. Après le renommage ou la suppression d’un type, l’exportation suivante supprime uniquement les modules obsolètes marqués comme générés. Utilisez `GeneralDataTypes.Create(typeName, memberID, memberData)` pour restaurer un enregistrement de membre typé.
- **Modifications de schéma :** renommer un champ préserve les valeurs des membres ; changer uniquement la valeur par défaut laisse les membres existants inchangés. Changer le type d’un champ ou le type d’élément, de clé ou de valeur d’un conteneur demande confirmation et réinitialise le champ de chaque membre existant à la nouvelle valeur par défaut. Retirer un champ ne met pas à jour automatiquement les scripts qui le lisent.
- **Graphes de membres :** ne prennent en charge que les événements déclarés du type et les nœuds synchrones, sans héritage ni nœud Parent ou `self` ; utilisez les nœuds globaux et `GameplayEventData`. Le code du runtime active explicitement les graphes de membres (voir [Exécution des événements des données générales](<../Scripts Lua et Blueprint/Scripts Blueprint/Flux d’exécution, événements et variables.md#événements>)).
- **Examiner un graphe de membre :** avec le [débogueur de Blueprints](<Exécution, débogage et empaquetage.md#débogueur-de-blueprints>), sélectionnez un membre puis **Ouvrir le graphe de capacité**. Le propriétaire du graphe est `GameplayEventData`. Si son champ `target` désigne un acteur, le débogueur utilise celui-ci pour filtrer les instances.

Pour générer en masse les Blueprints d’acteur manquants d’un type de données générales déclaré, utilisez l’extension officielle [General Data Blueprint Export](<../Développement et installation d’extensions/Extensions officielles/General Data Blueprint Export.md>).

## Recherche et vues

La recherche filtre sans distinction de casse sur les ID de membres et les champs scalaires directs (chaînes, nombres, booléens), en excluant les conteneurs et les graphes. Chaque type mémorise sa requête de recherche, sa sélection et son mode Formulaire/Tableau tant que la fenêtre reste ouverte.

- **Vue Formulaire :** modifie un membre en entier.
- **Vue Tableau :** liste les ID et les champs dans l’ordre de déclaration, avec défilement horizontal et édition en ligne des booléens, nombres et chaînes ; cliquez sur **Édition** dans les cellules structurées pour passer à la vue Formulaire. L’édition suit les [règles communes d’Annuler](<Page d’accueil, espace de travail et raccourcis.md#édition-et-enregistrement>).

![Éditeur de données générales](../../../images/editor/general-data.webp)

## Gestionnaire de variables du jeu

Ouvrez **Base de données → Variables du jeu** (`F9`) pour déclarer des variables modifiables au runtime, partagées entre les Blueprints et l’instance de jeu active. Filtrez les noms sans distinction de casse avec le champ de recherche, cliquez sur **Nouvelle variable** pour ajouter une déclaration, sélectionnez une entrée pour modifier son type, sa valeur initiale et sa remarque réservée à l’éditeur, ou cliquez sur **Supprimer la variable** pour la retirer après confirmation. Gardez des noms de variables stables une fois qu’ils sont référencés par des graphes, des cartes ou des scripts.

![Gestionnaire de variables du jeu avec une variable entière sélectionnée](../../../images/editor/game-variables.webp)

| Type du gestionnaire | Type de métadonnées écrit | Notes |
|---|---|---|
| `bool`, `int`, `float`, `string` | `bool`, `int`, `float`, `string` | Valeurs scalaires par défaut |
| `list` | `any[]` | Table Lua ordinaire (pas la `list` native de Standard) |
| `dict` | `Dict[string, any]` | Table Lua ordinaire (pas le `dict` natif de Standard) |

Changer le type d’une variable existante efface sa valeur initiale et la réinitialise à la valeur par défaut vide du nouveau type. Le gestionnaire enregistre les valeurs initiales dans `Scripts/Source/Configs/GameVariables.lua` et leurs déclarations dans `GameVariables_meta.lua`. Conservez ces deux fichiers ensemble sous contrôle de version et modifiez-les via le gestionnaire. La simple ouverture du gestionnaire laisse les deux fichiers intacts.

Les champs de Blueprint et les broches de nœud marqués `InstVar` affichent un sélecteur de variable avec recherche (les sélecteurs filtrés par type, comme les portes conditionnelles du projet Game, n’affichent que les variables compatibles), et les champs `InstVarValue` associés adaptent automatiquement leur éditeur au type de la variable sélectionnée.

> **Important :** les modifications de schémas et de variables du jeu ne peuvent pas réparer automatiquement les scripts, les graphes, les fichiers de sauvegarde ni les références de chaînes codées en dur. Les données générales et les déclarations de variables générées sont des données de définition du projet, et non des espaces de stockage pour l’état mutable d’une session de jeu.

## Configuration de texte

Mettez en forme le texte UI ordinaire directement sur son nœud UI ; utilisez **Jeu → Nouvelle configuration de texte** pour des styles partagés réutilisables ou des balises de texte enrichi nommées.

![Éditeur de configuration de texte](../../../images/editor/text-config.webp)

Les clés d’affichage localisées telles que `{ITEM_NAME}` sont résolues au moment de la présentation et non du chargement ; voir [Workflow de localisation du jeu](<../Développement et installation d’extensions/Extensions officielles/Processus de localisation du jeu.md>). Pour les schémas de base de données intégrés du projet Game, voir [Référence des données générales](<../Modèles de jeu/Tour magique/Référence des données générales/Vue d’ensemble.md>).