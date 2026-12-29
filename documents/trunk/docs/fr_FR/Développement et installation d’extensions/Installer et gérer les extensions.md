# Installer et gérer les extensions

Créez, importez, mettez à jour ou désinstallez des extensions en code source C#, soit globalement pour tous les projets, soit à l’échelle du projet actuel. Les extensions peuvent ajouter des commandes d’éditeur, des indications de texte et des hooks d’opération via l’[API publique d’inscription](<Référence des inscriptions et des hooks.md>) ; pour étendre le runtime du jeu lui-même, utilisez le [C++ natif](<../Développement C++ natif/Compilation et organisation des modules.md>).

> **Avertissement :** les extensions de l’éditeur sont du code de confiance qui s’exécute au sein du processus avec toutes les autorisations du processus de l’éditeur, sans bac à sable. Inspectez le code source, le manifeste et l’origine de tout répertoire d’extension tierce, et n’importez que du code auquel vous faites confiance.

Chaque extension possède son code source, ses fenêtres, ses libellés, ses paramètres, ses données conservées et ses mentions de tierces parties. L’hôte de l’éditeur possède l’inscription, le cycle de vie, les contextes de commande, les passerelles hôte restreintes (carte, Blueprint et nettoyage des ressources) et le séquencement des opérations. Les tâches longues de création, d’importation, d’actualisation de l’état et de désinstallation affichent une boîte de dialogue de progression pendant laquelle les fenêtres concernées ne peuvent ni lancer une autre opération ni se fermer ; la confirmation de confiance est une étape distincte, avant l’importation.

## Créer une extension

1. Ouvrez **Extensions → Gérer les extensions...** et sélectionnez **Nouvelle extension...**.
2. Saisissez un nom d’affichage et un ID d’extension unique, puis choisissez **Avec fenêtre** (par défaut) ou **Logique seule**.
3. Choisissez **Extensions globales** ou **Extensions du projet actuel**. Lorsqu’un projet est ouvert, le choix par défaut est **Extensions du projet actuel** ; sur la page de démarrage, seules les **Extensions globales** sont disponibles.
4. Confirmez la création. L’éditeur génère et compile le modèle, valide son type d’entrée, puis l’installe et l’inscrit. En cas d’erreur, aucune extension partielle n’est laissée en place et aucun répertoire existant n’est écrasé.
5. Le répertoire source s’ouvre automatiquement. Modifiez les fichiers générés, puis redémarrez Ludork pour charger vos modifications.

Aucun des deux modèles n’inscrit de commandes ni n’ouvre de fenêtre automatiquement ; consultez [Modèle généré](<Manifeste et extension minimale.md#modèle-généré>) pour les fichiers générés et la classe d’entrée.

## Importer une extension tierce

1. Fermez tout travail sensible qui ne doit pas être exposé à du code non vérifié, et inspectez le code source, le manifeste `plugin.json` et l’origine de l’extension.
2. Sélectionnez **Extensions → Importer une extension...** ou **Importer une extension...** dans le **Gestionnaire d’extensions**. Lorsqu’un projet est ouvert, choisissez **Extensions globales** ou **Extensions du projet actuel** (par défaut : le projet actuel ; la page de démarrage importe toujours globalement), sélectionnez le répertoire source complet et confirmez l’invite de confiance.
3. Examinez le résultat de l’importation et corrigez les éventuelles erreurs de manifeste ou de compilation avant de continuer.
4. Redémarrez Ludork (le code source importé n’est jamais chargé à chaud).
5. Ouvrez **Extensions → Gérer les extensions...** et vérifiez que l’extension affiche l’état **Chargée** dans sa portée (ouvrez d’abord le projet cible pour une extension de projet).

![Sélection du répertoire source lors de l’importation d’une extension](../../../images/plugins/import-plugin.webp)

*Sélectionnez le répertoire contenant `plugin.json`, et non un fichier source isolé ou une sortie de compilation.*

### Règles de validation à l’importation

- **Nom du répertoire et collisions :** le répertoire importé conserve son nom. Les manifestes invalides, les échecs de compilation, les ID en double au sein de l’ensemble effectif des extensions globales et du projet actuel, ainsi que les répertoires cibles existants bloquent l’installation. `__ProjectPlugins` est réservé au stockage des extensions de projet et ne peut pas être importé comme répertoire d’extension.
- **Fichiers requis et rejetés :** le répertoire doit contenir `plugin.json` et au moins un fichier `.cs` participant à la compilation. Les chemins inaccessibles, les liens symboliques ou rompus, les points d’analyse, les `.data` imbriqués, les DLL partagées avec l’hôte, les projets F# ou VB et les fichiers XAML Avalonia isolés sont rejetés avant l’installation.
- **Fichiers de compilation et d’IDE ignorés :** un fichier `.csproj` peut rester pour les diagnostics de l’IDE, mais le compilateur d’extensions ne l’exécute jamais. Les sources sous `bin`, `obj`, `.git` et `.vs` sont ignorées.

## Stockage global et par projet

Sous Windows et macOS, les extensions globales nouvellement créées ou importées s’installent dans `~/Ludork/Plugins`, avec leurs inscriptions dans `~/Ludork/plugins.json` (`~` est le répertoire personnel de l’utilisateur, généralement `C:\Users\<user>` sous Windows). Les données d’extension conservées et accessibles en écriture se trouvent toujours sous ce répertoire utilisateur.

### Découverte et priorité

- **Répertoire de travail et répertoire utilisateur :** au démarrage, l’éditeur lit à la fois le `plugins.json` du répertoire de travail (et le répertoire `Plugins` voisin) et l’installation utilisateur. Les versions de développement lancées depuis un autre répertoire sans registre se rabattent sur le dépôt identifié par leur marqueur de développement.
- **Résolution des conflits :** dans chaque portée, les inscriptions du répertoire de travail sont prioritaires : un ID d’extension présent des deux côtés ne se charge que depuis le répertoire de travail, tandis que les ID uniques à l’un ou l’autre emplacement se chargent normalement. Les échecs de chargement de la copie sélectionnée sont signalés sans substituer l’autre copie. Un registre absent n’apporte aucune extension ; un registre invalide produit un diagnostic pendant que l’autre emplacement se charge. Les répertoires doivent être inscrits explicitement — l’analyse n’inscrit jamais automatiquement de répertoires.
- **Routage du gestionnaire :** le **Gestionnaire d’extensions** affiche la source active de chaque extension et achemine la désinscription ou la suppression vers le registre et le répertoire de cette source. Importer un enfant direct non inscrit de la racine des extensions du répertoire de travail l’inscrit sur place ; toutes les autres importations et les nouvelles extensions vont dans le répertoire utilisateur. Retirer une inscription du répertoire de travail active une copie utilisateur restante au prochain redémarrage.
- **Dépôt et paquets portables :** les extensions officielles se chargent directement depuis une copie de travail du dépôt. Les archives de développement Windows livrent `Plugins` et `plugins.json` à côté de `Ludork.exe` (qui définit le répertoire de travail sur la racine de l’archive), ce qui charge les extensions fournies sans copie vers le répertoire utilisateur. Les paquets Windows des versions publiées conservent `BuildTools/OfficialPlugins` comme entrée d’installation et n’écrasent jamais les extensions utilisateur au démarrage. Consultez [Répertoire de données utilisateur](<../Guide de l’éditeur/Page d’accueil, espace de travail et raccourcis.md#répertoire-de-données-utilisateur>) pour les autres données de l’éditeur et la migration manuelle.

### Disposition des extensions de projet

Les extensions de projet suivent cette disposition sous l’une ou l’autre des racines analysées, avec la même priorité au répertoire de travail, tandis que le `.data` accessible en écriture reste sous la racine utilisateur :

```text
Plugins/__ProjectPlugins/<project-key>/
├── plugins.json
├── .data/<plugin-id>/
└── <plugin-directory>/
    ├── plugin.json
    └── Plugin.cs
```

`<project-key>` identifie chaque projet par son chemin absolu, si bien que des projets partageant un nom de répertoire à des chemins différents restent indépendants. Les répertoires d’extension nouvellement créés utilisent `<plugin-id>`, tandis que les répertoires importés conservent leur nom d’origine.

Chaque portée de projet possède son propre registre et ses propres données, et le **Gestionnaire d’extensions** sépare **Extensions globales** et **Extensions du projet actuel** avec leurs états et diagnostics respectifs. Les extensions de projet ne s’appliquent qu’aux menus, menus contextuels de carte, indications de texte et hooks d’opération de ce projet. Déplacer ou renommer un répertoire de projet crée une nouvelle portée sans migration automatique ; réimportez ses extensions dans la nouvelle portée.

## Extensions officielles des versions publiées

Les [extensions officielles](<Extensions officielles/Vue d’ensemble.md#extensions-incluses>) sont livrées comme extensions globales avec un `plugins.json` généré. Une fois installées, elles se chargent au prochain démarrage de l’éditeur sans la boîte de dialogue de confiance des extensions tierces. Les distributions officielles n’incluent aucune extension de projet.

> **Avertissement :** quittez Ludork et sauvegardez tout ce dont vous avez besoin avant d’installer les extensions officielles. L’installation remplace l’intégralité du répertoire `~/Ludork/Plugins` et du fichier `~/Ludork/plugins.json` — elle ne les fusionne pas. Le code source tiers existant, les inscriptions, `Plugins/.data` ainsi que toutes les extensions de projet, tous les registres et toutes les données sous `Plugins/__ProjectPlugins` sont définitivement supprimés. Les autres paramètres de l’éditeur et les caches de modèles sont préservés.

Un échec d’installation ordinaire effectue un retour arrière vers l’installation précédente ; si le retour arrière ne peut pas aboutir, suivez les instructions de récupération affichées. Un remplacement réussi supprime la sauvegarde temporaire et signale séparément un échec de nettoyage si elle ne peut pas être supprimée.

### Installateurs Windows (EXE et MSI)

- **Désactivation :** les deux installateurs Windows installent par défaut les extensions officielles pour l’utilisateur qui a lancé le programme d’installation. Décochez **Install Official Plug-ins** dans l’assistant EXE ou passez `INSTALL_OFFICIAL_PLUGINS=0` au MSI pour ignorer cette étape sans modifier les extensions existantes.
- **Identité de l’utilisateur :** lancez le programme d’installation normalement avec votre propre compte afin que les extensions s’installent dans votre profil, même lorsqu’un autre administrateur fournit les identifiants UAC. Lancer explicitement le programme d’installation en tant qu’un autre utilisateur cible cet utilisateur à la place ; les installations par compte de service doivent ignorer les extensions utilisateur.
- **Réparation, mise à niveau et désinstallation :** la réparation préserve les extensions utilisateur, tandis qu’une mise à niveau qui installe les extensions officielles les remplace à nouveau. La désinstallation de l’éditeur supprime par défaut les données utilisateur (y compris les extensions) ; décochez **Delete user data** pour les conserver. Consultez [Répertoire de données utilisateur](<../Guide de l’éditeur/Page d’accueil, espace de travail et raccourcis.md#répertoire-de-données-utilisateur>) pour l’étendue de la suppression, les règles d’identité et les options silencieuses.

### DMG macOS

Le DMG macOS conserve les extensions en dehors de `Ludork.app` : le Finder affiche `Ludork.app`, un lien `Applications` et **Install Official Plugins** (son extension `.command` et la charge utile des extensions sont masquées).

1. Faites glisser `Ludork.app` vers `Applications` — ne faites pas glisser les fichiers d’extension vers `Applications`.
2. Vérifiez que Ludork est fermé, puis double-cliquez sur **Install Official Plugins**.
3. Lisez l’avertissement de remplacement et sélectionnez **Replace and Install** pour valider la charge utile masquée et remplacer de façon transactionnelle `~/Ludork/Plugins` et `~/Ludork/plugins.json`.

### Installation depuis le dépôt et version portable

Les copies de travail du dépôt chargent directement les extensions inscrites. Pour installer une copie utilisateur distincte en dehors de la copie de travail, compilez Toolchain, quittez Ludork et exécutez :

```sh
.tools/Toolchain/ludork-toolchain editor editor-official-plugins prepare Plugins obj/official-plugins
.tools/Toolchain/ludork-toolchain editor editor-official-plugins install-current-user obj/official-plugins
```

Sous Windows, utilisez `.tools\Toolchain\ludork-toolchain.exe`. Pour réessayer une installation échouée depuis le répertoire d’installation d’une version Windows publiée de l’éditeur :

```bat
BuildTools\Toolchain\ludork-toolchain.exe editor editor-official-plugins install-current-user BuildTools\OfficialPlugins
```

Exécutez ces commandes en tant qu’utilisateur normal, sans **Exécuter en tant qu’administrateur** ni `sudo` ; les mêmes règles de remplacement intégral s’appliquent. Les opérations de l’installateur Windows et `install-current-user` écrivent leur dernier journal dans `~/Ludork/Log/OfficialPluginInstall.log` lorsqu’il est accessible en écriture. Si un programme d’installation EXE signale que l’installation des extensions a échoué, l’éditeur lui-même reste installé — examinez le journal et la sortie de l’installateur (ou la sortie de l’installateur seule si la résolution d’identité a échoué avant de résoudre le répertoire utilisateur) avant de réessayer. L’installateur du DMG macOS affiche ses propres détails d’état et de récupération.

## Redémarrage et état

La création et l’importation compilent le code source avant l’inscription. Les extensions globales sont compilées et chargées au démarrage de l’éditeur. Les extensions de chaque projet sont compilées et chargées une seule fois avant l’ouverture de sa première fenêtre de projet dans la session (affiché dans la boîte de dialogue de progression d’ouverture du projet), et ce résultat est réutilisé lors du changement ou de la réouverture de projets.

Après avoir créé, importé, désinstallé ou modifié une extension, choisissez **Quitter Ludork** et relancez l’éditeur. Fermer toutes les fenêtres peut laisser l’éditeur et ses extensions actifs selon la [préférence d’exécution en arrière-plan](<../Guide de l’éditeur/Page d’accueil, espace de travail et raccourcis.md#page-daccueil>). Les extensions n’ont pas d’interrupteur d’activation ou de désactivation à chaud. **Chargée** identifie une extension active dans la session actuelle.

Ouvrez **Extensions → Gérer les extensions...** pour examiner les diagnostics et les états des extensions (**Chargée**, **Manifeste invalide**, **Échec de la compilation**, **Échec de l’initialisation**, **En attente de redémarrage**, **Désenregistrée ; active jusqu’au redémarrage** et **En attente de suppression**) avant de remplacer ou de supprimer le code source installé.

## Données et désinstallation

- **Données d’extension accessibles en écriture :** les extensions globales stockent leur état modifiable dans `~/Ludork/Plugins/.data/<plugin-id>` (fourni via `PluginDataDirectory` ; par exemple, `~/Ludork/Plugins/.data/Ludork.OfficialBlueprintAI`). Les extensions de projet utilisent `~/Ludork/Plugins/__ProjectPlugins/<project-key>/.data/<plugin-id>`, ce qui isole le même ID d’extension par projet. Écrivez toujours les paramètres et l’historique sous `PluginDataDirectory` plutôt que dans le répertoire source en lecture seule de l’extension.
- **Désinstallation :** désinstaller via le **Gestionnaire d’extensions** désinscrit l’extension et planifie éventuellement la suppression sûre de ses fichiers source installés (le répertoire d’un assembly chargé peut subsister jusqu’au prochain redémarrage). La désinscription sans suppression vous permet de réinscrire plus tard le même répertoire enfant direct sous la racine des extensions de cette portée. Les deux modes préservent les données de l’extension, qui doivent être supprimées par une action explicite distincte. Ne modifiez jamais `plugins.json` à la main pendant que l’éditeur est en cours d’exécution.
- **Listes de conservation propres au projet :** l’extension officielle Resource Cleanup stocke les ajouts à la liste de conservation spécifiques au projet dans `EditorCache/ResourceCleanupKeep.list` via sa passerelle hôte, séparément du code source de l’extension et de `PluginDataDirectory`.

## Références de compilation

La compilation des extensions source peut référencer le runtime .NET, `Ludork.Plugin.Abstractions`, `Ludork.Plugin.Avalonia` et les assemblies Avalonia partagés de l’éditeur. Les extensions ne peuvent pas référencer les assemblies d’implémentation internes de l’éditeur.