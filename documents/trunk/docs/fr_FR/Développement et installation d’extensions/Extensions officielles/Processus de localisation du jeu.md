# Processus de localisation du jeu

Rédigez les chaînes du jeu dans un classeur Excel (`Data/Locale/Locale.xlsx`) et utilisez l’extension officielle Locale Tools pour exporter les catalogues de langues Lua destinés aux indications de l’éditeur et au formatage dans le runtime du gameplay.

## Processus

Assurez-vous que votre projet contient `Scripts/Source/Locale/Core.lua` et l’initialisation standard de la localisation dans `Scripts/Entry.lua`, et utilisez une application de tableur qui préserve les valeurs de formules mises en cache si votre classeur utilise des formules.

1. Installez l’extension officielle Locale Tools via [Extensions officielles de la version publiée](<../Installer et gérer les extensions.md#extensions-officielles-des-versions-publiées>).
2. Ajoutez des ID de chaînes et des traductions dans `Data/Locale/Locale.xlsx`.
3. Sélectionnez **Exporter** avant d’exécuter ou d’empaqueter le projet.
4. Formatez les chaînes dans les scripts et les données avec `LOC("ID")` ou `{ID}`.

## Classeur

Créez `Data/Locale/Locale.xlsx` en respectant ces règles de structure :

- **En-têtes :** chaque feuille de calcul utilise la ligne 1 comme ligne d’en-tête. La colonne A doit être `ID` (insensible à la casse), et les colonnes à partir de B nomment les langues cibles, comme `en_GB` et `zh_CN`. Les en-têtes de langue vides sont ignorés, et au moins une colonne de langue est requise.
- **Lignes et fusion :** les lignes dont l’ID est vide sont ignorées. Les espaces en début et en fin d’ID sont supprimés, et les ID sont sensibles à la casse. Plusieurs feuilles de calcul fusionnent en un seul catalogue : les ID en double sont signalés avec les coordonnées de la première cellule et de la cellule en double, et une valeur ultérieure non vide écrase la valeur précédente pour cette langue.
- **Formules et signes égal initiaux :** les cellules de formule exportent leur valeur mise en cache lorsqu’elle est présente ; sans valeur en cache, le texte exporté est la formule sans son `=` initial. Saisissez `'=` ou `'==` pour exporter un `=` ou un `==` littéral.

## Export

Lors de l’opération **Exporter** unifiée de l’éditeur, l’extension officielle Locale Tools génère une table Lua UTF-8 par langue dans `Scripts/Source/Locale/<language>.lua` :

```lua
return {
    ["TITLE_START"] = "Start",
    ["TITLE_EXIT"] = "Exit",
}
```

- **Validation :** les noms de langue doivent être non vides, non enracinés et exempts de séparateurs de chemin ou de caractères interdits dans les noms de fichiers. Un classeur absent fait ignorer l’export sans erreur ; un classeur mal formé arrête l’export.
- **Encodage :** l’export préserve le texte Unicode (y compris les caractères de contrôle C1) en UTF-8 et échappe les guillemets, les barres obliques inverses et les caractères de contrôle ASCII avec des séquences d’échappement Lua, garantissant que les indications de l’éditeur et le runtime lisent des chaînes identiques.
- **Détection des modifications et empaquetage :** le classeur et les fichiers de langue générés participent à la [détection des modifications d’Export](<../../Guide de l’éditeur/Exécution, débogage et empaquetage.md#compiler-exporter-et-lancer>). L’empaquetage du jeu exporte `Locale.xlsx` puis l’exclut du paquet, tandis que la [conversion Standalone](<../../Guide de l’éditeur/Exécution, débogage et empaquetage.md#convertir-un-projet-source-en-projet-standalone>) conserve à la fois le classeur et les catalogues générés. L’exécution ou l’empaquetage en ligne de commande exige d’avoir lancé Exporter au préalable. Les fichiers de langue générés sont ignorés par git et absents des modèles de projet, tandis que le `Core.lua` écrit à la main est préservé.

## Indications de l’éditeur

Tout champ de l’éditeur dont le texte, espaces supprimés, est un unique jeton `{TITLE_START}` peut afficher une indication en direct. Le fournisseur lit `Scripts/Source/Locale/<EditorLanguage>.lua` et se rabat sur `en_GB.lua`. Des espaces ou des accolades imbriquées invalident le jeton.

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

> **Remarque :** `Data/Locale/Locale.xlsx` est une source d’édition du projet, et non une base de données du runtime ou un format de sauvegarde. La localisation de l’UI des extensions est indépendante des catalogues de langues du jeu.