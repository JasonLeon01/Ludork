# Extension officielle Locale Tools

`Plugins/OfficialLocaleTools` est l’extension officielle pour les classeurs de traduction du projet et sert d’implémentation de référence pour une commande de menu ordinaire, un fournisseur d’indications de texte, un fournisseur de noms affichés, des hooks d’export et un hook d’exclusion avant empaquetage (elle n’enregistre aucune commande de menu contextuel d’élément de carte).

Installez-la via [Extensions officielles de la version publiée](<../Installer et gérer les extensions.md#extensions-officielles-des-versions-publiées>) et vérifiez qu’elle indique **Chargée** dans le **Gestionnaire d’extensions**.

## Enregistrement

Le type d’entrée charge le `locale.json` propre à l’extension, puis enregistre sept composants :

- Une commande de menu **Base de données** (ordre `900`) qui ouvre `Data/Locale/Locale.xlsx`
- `LocaleTextHintProvider` pour les indications d’éditeur `{ID}`
- `EditorLocaleDisplayNameProvider` via `RegisterDisplayNameProvider` pour les titres de nœuds Blueprint et les libellés de variables et de ports
- `LocaleExportHook` via `RegisterBeforeExportHook` pour `Data/Locale/Locale.xlsx`
- `EditorLocaleExportHook` via `RegisterBeforeExportHook` pour `Data/Locale/NodeLocale.xlsx` et `Data/Locale/LabelLocale.xlsx`
- `LocaleTemplateMergeHook` via `RegisterTemplateMergeHook` pour fusionner les classeurs `Data/Locale/*.xlsx` de la base et du modèle de jeu lors de la création d’un projet
- Un hook avant empaquetage qui exclut `Data/Locale` des paquets de jeu finaux (ignoré pendant la conversion de projet Standalone afin que les classeurs de rédaction et les catalogues JSON d’éditeur restent intacts)

`LocaleExportHook` déclare `Data/Locale/Locale.xlsx` comme entrée et les fichiers de langue Lua générés sous `Scripts/Source/Locale/` comme sorties, tandis qu’`EditorLocaleExportHook` déclare `Data/Locale/NodeLocale.xlsx` et `Data/Locale/LabelLocale.xlsx` comme entrées et les fichiers JSON générés sous `Data/Locale/NodeLocale/` et `Data/Locale/LabelLocale/` comme sorties. Les deux hooks participent à la détection des modifications d’Export et actualisent leurs caches internes ainsi que les indications de texte et les noms affichés de l’éditeur après chaque tentative d’export.

Consultez [Processus de localisation du jeu](<Processus de localisation du jeu.md>) pour les règles des classeurs, les fichiers Lua et JSON générés, l’affichage dans l’éditeur et l’utilisation dans le runtime.

## Comportement du menu

Le gestionnaire de menu exige un projet ouvert, vérifie que `Data/Locale/Locale.xlsx` existe et demande au système d’exploitation de l’ouvrir avec l’application de tableur par défaut, en signalant les avertissements et les erreurs traités via `IPluginUserInterface`.

## Langues de l’extension et du jeu

`Plugins/OfficialLocaleTools/locale.json` localise le libellé de menu propre à l’extension et ses messages de diagnostic à l’aide d’`EditorLanguage`. Il est entièrement distinct des catalogues de localisation du jeu et de l’éditeur du projet.
