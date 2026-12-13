# Processus de création d’un Mixin de script

Utilisez un Mixin de script pour implémenter le comportement des événements d’une classe Blueprint dans une table Lua plutôt que dans un graphe visuel.

Le mode graphe et le mode Mixin de script s’excluent mutuellement au sein d’une même chaîne d’héritage de Blueprint. Le premier Blueprint à Mixin de script de la chaîne fournit le script ; les descendants peuvent en hériter ou fournir un autre mixin compatible, mais ils ne peuvent pas revenir au mode graphe.

Un Blueprint à Mixin de script peut omettre `graph` ; s’il est présent, sa structure doit rester valide. La [Compilation des Blueprints](<../Scripts Blueprint/Flux d’exécution, événements et variables.md#compilation-des-blueprints>) génère la classe et ses métadonnées tout en conservant le chemin du script et les surcharges de propriétés, le script Lua attaché fournissant toutes les méthodes du Mixin. Les Blueprints en mode graphe doivent toujours stocker un objet `graph`.

## Créer et attacher un Mixin de script

1. Créez ou ouvrez un Blueprint dont le parent fournit les événements de cycle de vie et les membres natifs dont le mixin a besoin.
2. Activez **ScriptMixin** sur le premier Blueprint de la chaîne.
3. Avec **Script Path** vide et modifiable, cliquez sur **+** à côté de **...**, choisissez un répertoire sous `Scripts/Mixins` et saisissez un nom de fichier (tel que `Doors/KeyDoor.lua`). L’éditeur ajoute `.lua` s’il est omis.
4. Enregistrez pour générer le script et son fichier compagnon `_meta.lua` du même nom. L’éditeur sélectionne automatiquement le nouveau script et masque **+**. Pour attacher plutôt un script existant, cliquez sur **...**. Les chemins stockés sont relatifs à `Scripts/Mixins`.
5. Implémentez les méthodes d’événement générées et ajoutez les valeurs par défaut modifiables et les champs de métadonnées souhaités, puis actualisez ou rouvrez le Blueprint et enregistrez.

- **Nommage et sécurité des fichiers :** les noms de script doivent commencer par une lettre ASCII ou un tiret bas, ne contenir que des lettres ASCII, des chiffres et des tirets bas, et éviter les mots-clés Lua. La création n’écrase jamais de fichiers existants, et annuler/rétablir restaure la sélection sans supprimer les fichiers créés.
- **Modèle généré :** le script généré inclut chaque événement déclaré sur le type d’acteur résolu (y compris les événements hérités avec leur signature la plus dérivée), en transmettant les paramètres à `super()` et en retournant ses résultats. Les méthodes ordinaires et `init` sont omis. Le fichier de métadonnées compagnon ne déclare que le type correspondant, avec une table `attrs` vide.

## Paire de fichiers

`scriptPath` pointe vers un fichier `.lua` existant, relatif à `Scripts/Mixins`, avec des barres obliques. Les segments vides, `.`, `..`, les préfixes de lecteur, les racines absolues et les suffixes `_meta.lua` sont invalides.

```text
Scripts/
└── Mixins/
    └── Doors/
        ├── KeyDoor.lua
        └── KeyDoor_meta.lua
```

Le fichier de métadonnées déclare les champs modifiables pour l’éditeur et ne fournit jamais de méthodes runtime. Le script runtime possède le comportement et ne doit pas charger son compagnon de métadonnées.

Vous pouvez aussi créer les deux fichiers manuellement en suivant les [Règles de la table](<Contrat du runtime.md#règles-de-la-table>) et les [Métadonnées de Mixin de script](<Métadonnées.md>). Une table `attrs` vide est valide.

## Scripts hérités

Un Blueprint enfant peut omettre `scriptPath` pour hériter du mixin de son parent, ou fournir un autre chemin pour superposer un mixin enfant compatible aux membres hérités. Avant de remplacer un script, vérifiez que les natures des champs et des fonctions correspondent à la classe héritée et retirez les attributs enregistrés obsolètes qui n’appartiennent plus au schéma résolu.
