# Processus de localisation du jeu

Rédigez les chaînes du runtime du jeu dans `Data/Locale/Locale.xlsx` et les libellés des Blueprints, matériaux et configurations réservés à l’éditeur dans `Data/Locale/NodeLocale.xlsx` et `Data/Locale/LabelLocale.xlsx`, puis utilisez l’extension officielle Locale Tools pour exporter les catalogues Lua du runtime et les catalogues JSON de l’éditeur.

## Processus

Assurez-vous que votre projet contient `Scripts/Source/Locale/Core.lua` et l’initialisation standard de la localisation dans `Scripts/Entry.lua`, et utilisez une application de tableur qui préserve les valeurs de formules mises en cache si vos classeurs utilisent des formules.

1. Installez l’extension officielle Locale Tools via [Extensions officielles de la version publiée](<../Installer et gérer les extensions.md#extensions-officielles-des-versions-publiées>).
2. Saisissez les chaînes du runtime dans `Data/Locale/Locale.xlsx`, les noms des nœuds et catégories dans `Data/Locale/NodeLocale.xlsx` et les libellés des champs, ports et options dans `Data/Locale/LabelLocale.xlsx`.
3. Sélectionnez **Exporter** pour actualiser les libellés de l’éditeur, et exécutez-le systématiquement avant de lancer ou d’empaqueter le projet.
4. Formatez les chaînes du runtime dans les scripts et les données avec `LOC("ID")` ou `{ID}`.

## Classeurs

Les trois classeurs sous `Data/Locale/` partagent les mêmes règles de structure de feuilles de calcul :

| Classeur | Clé (`ID`) | Rôle |
|---|---|---|
| `Data/Locale/Locale.xlsx` | ID arbitraire de chaîne du runtime (tel que `TITLE_START`) | Textes en jeu et indications d’éditeur `{ID}` |
| `Data/Locale/NodeLocale.xlsx` | Noms de membres Blueprint, types de nœuds de matériau et catégories (par exemple `AddItem` ou `TextureUV`) | Titres des nœuds et entrées du sélecteur dans l’éditeur |
| `Data/Locale/LabelLocale.xlsx` | Noms de variables Blueprint, ID de paramètres de matériau, noms de ports et libellés d’options booléennes (par exemple `playerHp`, `reflectUpwards`, `ReflectionUpwards` ou `Top to Bottom`) | Libellés d’affichage de l’éditeur uniquement (les clés et valeurs enregistrées restent inchangées) |

Pour traduire un champ de la **Configuration système** (`F4`), ajoutez `Configs/<chemin>.<champ>` dans `LabelLocale.xlsx`, où `<chemin>` est relatif à `Data/Configs` sans `.json`. Par exemple, `Configs/System.title` traduit le champ du titre du jeu sans modifier les autres libellés nommés `title` ; en l’absence de traduction, l’éditeur affiche le nom brut du champ.

- **En-têtes :** chaque feuille de calcul utilise la ligne 1 comme ligne d’en-tête. La colonne A doit être `ID` (insensible à la casse), et les colonnes à partir de B nomment les langues cibles, comme `en_GB` et `zh_CN`. L’extension supprime les espaces en début et en fin d’en-tête de langue et ignore les en-têtes vides ; chaque feuille doit comporter au moins une colonne de langue.
- **Lignes et fusion :** les lignes dont l’ID est vide sont ignorées. Les espaces en début et en fin d’ID sont supprimés, et les ID sont sensibles à la casse. Plusieurs feuilles de calcul d’un même classeur fusionnent dans le catalogue de ce classeur : les ID en double sont signalés avec les coordonnées de la première cellule et de la cellule en double, et une valeur ultérieure non vide écrase la valeur précédente pour cette langue.
- **Formules et signes égal initiaux :** les cellules de formule exportent leur valeur mise en cache lorsqu’elle est présente ; sans valeur en cache, le texte exporté est la formule sans son `=` initial. Saisissez `'=` ou `'==` pour exporter un `=` ou un `==` littéral.
- **Fusion des modèles de jeu :** lors de la création d’un projet à partir d’un modèle de jeu (tel que Tour magique), Locale Tools fusionne les classeurs `Data/Locale/*.xlsx` correspondants entre la base Vide et le modèle de jeu via `RegisterTemplateMergeHook`, en prenant l’union des colonnes de langues, en remplaçant les ID communs par les valeurs non vides du modèle de jeu et en ajoutant les nouveaux ID afin que les modèles de jeu ne stockent que des lignes incrémentales.

## Export

Lors de l’opération **Exporter** unifiée de l’éditeur, l’extension officielle Locale Tools exporte `Locale.xlsx` en une table Lua UTF-8 par langue dans `Scripts/Source/Locale/<language>.lua` :

```lua
return {
    ["TITLE_START"] = "Start",
    ["TITLE_EXIT"] = "Exit",
}
```

Elle exporte également `NodeLocale.xlsx` et `LabelLocale.xlsx` en objets JSON UTF-8 triés par clé dans `Data/Locale/NodeLocale/<language>.json` et `Data/Locale/LabelLocale/<language>.json` :

```json
{
  "AddItem": "Add Item"
}
```

- **Validation :** chaque nom de langue doit être un nom de fichier unique non vide, sans espace en début ou en fin, sans point final, sans caractère de contrôle, séparateur de chemin ni caractère interdit dans les noms de fichiers, et ne peut pas reprendre un [nom de périphérique réservé](<../../Premiers pas/Modèles de projet.md#référence-des-modèles>) (`Core` est en outre réservé pour la sortie Lua). Avant toute écriture de catalogue, l’export s’interrompt si un classeur est mal formé ou si deux fichiers de sortie d’un même classeur ne diffèrent que par la casse, comme `en_gb` et `en_GB`.
- **Fichiers obsolètes :** un classeur absent ignore son export sans erreur. Supprimer `Locale.xlsx` laisse les fichiers Lua existants en place ; lorsque le classeur est présent, le nettoyage ne supprime que les tables Lua obsolètes portant le marqueur de génération et préserve `Core.lua`. Supprimer un classeur d’éditeur efface les fichiers JSON de son répertoire de sortie dédié, puis supprime ce répertoire s’il est vide.
- **Récupération :** chaque classeur est validé séparément. Si l’export échoue ou est annulé avant la fin d’un classeur, l’extension annule les créations, remplacements, changements de casse et suppressions de ce classeur, tandis que les classeurs déjà validés restent à jour. Si la restauration réussit après une annulation mais que le nettoyage des fichiers temporaires échoue, l’export reste annulé et affiche un avertissement de nettoyage. En cas d’échec de la restauration, le message d’erreur indique les sauvegardes conservées ; une erreur de nettoyage après validation laisse les nouveaux fichiers en place.
- **Encodage :** l’export préserve le texte Unicode en UTF-8, en échappant les littéraux de chaîne Lua pour `Scripts/Source/Locale/*.lua` et en écrivant des chaînes JSON Unicode non échappées pour `Data/Locale/{NodeLocale,LabelLocale}/*.json`.
- **Détection des modifications et empaquetage :** les trois classeurs et leurs fichiers générés participent à la [détection des modifications d’Export](<../../Guide de l’éditeur/Exécution, débogage et empaquetage.md#compiler-exporter-et-lancer>). Exécutez **Exporter** avant de lancer ou d’empaqueter le jeu en ligne de commande. Les [paquets de jeu](<../../Guide de l’éditeur/Exécution, débogage et empaquetage.md#fichiers-empaquetés-et-exclus>) utilisent les modules de langue exportés dans `Scripts/Source/Locale/`, tandis que la [conversion Standalone](<../../Guide de l’éditeur/Exécution, débogage et empaquetage.md#convertir-un-projet-source-en-projet-standalone>) conserve également `Data/Locale/` et tous les catalogues générés.
- **Modèles et contrôle de version :** les modèles de projet modifiables conservent les classeurs `*.xlsx` placés directement sous `Data/Locale/` ainsi que le fichier `Core.lua` écrit à la main. Le reste de `Data/Locale/` et les fichiers `Scripts/Source/Locale/*.lua` générés sont ignorés par Git et absents des modèles.

## Indications de l’éditeur et libellés Blueprint

- **Indications de champ `{ID}` :** tout champ de l’éditeur dont le texte, espaces supprimés, est un unique jeton `{TITLE_START}` peut afficher une indication en direct lue depuis `Scripts/Source/Locale/<EditorLanguage>.lua` (avec repli sur `en_GB.lua`). Des espaces ou des accolades imbriquées invalident le jeton.
- **Nœuds et libellés Blueprint :** lorsque `Data/Locale/NodeLocale.xlsx` ou `Data/Locale/LabelLocale.xlsx` est présent dans le projet, l’extension officielle Locale Tools remplace le découpage anglais par défaut des identifiants pour cette catégorie à partir du JSON exporté pour `EditorLanguage`, avec repli sur `en_GB`, puis sur un éventuel `Meta.DisplayName` explicite de nœud (comme les symboles d’opérateur `+`), et enfin sur la clé brute sans découpage automatique. Les en-têtes de nœuds Blueprint et les entrées du sélecteur de nœuds affichent directement le texte résolu (et la recherche du sélecteur correspond à la fois au nom localisé et au nom brut) ; les libellés de variables Blueprint affichent le texte résolu et restent cliquables pour révéler le nom brut de la variable pendant cinq secondes dès que les deux diffèrent. Les projets dépourvus du classeur correspondant conservent le découpage anglais habituel.

## Runtime

`Scripts/Entry.lua` appelle `Source.Locale.Core.Init()` pour charger les catalogues de langues avant de lire la langue active via `Source.Configs.Main.LoadOrCreate()` (un simple require de `Core` ne charge pas les catalogues). Liez un formateur `LOC` local dans les modules de gameplay :

```lua
local Locale = require("Source.Locale.Core")

local LOC = Locale.ApplyStringLocaleFormat

local buttonText = LOC("TITLE_START")
local tabLabels = Locale.ApplyListLocaleFormat({ "MENU_LOAD", "MENU_SAVE" })
local message = LOC(
    "{ITEM_NEW}: {ITEM_NAME}"
)
```

- **Formatage des chaînes (`ApplyStringLocaleFormat`) :** résout une clé simple ou chaque espace réservé `{ID}` d’une chaîne. Les clés manquantes restent inchangées, les langues indisponibles se rabattent sur `en_GB` lorsqu’il est disponible, et les accolades doublées `{{` / `}}` produisent des accolades littérales. Les chaînes des données générales ne sont pas traduites automatiquement — faites-les passer par `LOC` pour les afficher.
- **Formatage des listes (`ApplyListLocaleFormat`) :** `Locale.ApplyListLocaleFormat(values: string[]): string[]` formate chaque élément dans l’ordre et renvoie un nouveau tableau sans modifier l’entrée. Utilisez-le pour les libellés d’onglets et les listes d’options, et rappelez-le lors d’un changement de langue.
- **Changement de langue :** `Locale.SetLanguage` change la langue active et diffuse `LocaleChanged` de manière synchrone, et la fenêtre Config enregistre la sélection. L’UI abonnée actualise son texte à partir de ses clés de localisation d’origine sans réinitialiser la sélection, le focus ni un dialogue en cours.
- **Langue initiale et empaquetage :** une nouvelle configuration de jeu sélectionne la langue de la plateforme si elle correspond exactement à un catalogue disponible, sinon `en_GB`, tout en préservant les paramètres enregistrés existants ; consultez [Configuration du runtime](<../../Scripts Lua et Blueprint/Gameplay par défaut/Données d’exécution, configuration et sauvegardes.md#configuration>). La compilation Lua et **Archiver Assets, Data et Scripts (.ldpak)** traitent `Core.lua` et les tables de langues générées avec le reste de `Scripts`.
- **Rechargement :** redémarrez le jeu après avoir exporté des traductions mises à jour. Le [rechargement à chaud Lua](<../../Scripts Lua et Blueprint/Runtime Lua et modules.md#rechargement-à-chaud-de-lua>) préserve les tables de langues déjà chargées.

> **Remarque :** les classeurs et les fichiers JSON générés sous `Data/Locale/` sont des ressources d’édition et d’éditeur du projet, et non des bases de données du runtime ou des formats de sauvegarde. La localisation de l’UI des extensions est indépendante des catalogues de localisation du projet.
