# Extension officielle Locale Tools

`Plugins/OfficialLocaleTools` est l’extension officielle pour les classeurs de traduction du jeu et sert d’implémentation de référence pour une commande de menu ordinaire, un fournisseur d’indications de texte, un hook d’export et un hook d’exclusion avant empaquetage (elle n’enregistre aucune commande de menu contextuel d’élément de carte).

Installez-la via [Extensions officielles de la version publiée](<../Installer et gérer les extensions.md#extensions-officielles-des-versions-publiées>) et vérifiez qu’elle indique **Chargée** dans le **Gestionnaire d’extensions**.

## Enregistrement

Le type d’entrée charge le `locale.json` propre à l’extension, puis enregistre quatre composants :

- Une commande de menu **Base de données** (ordre `900`) qui ouvre `Data/Locale/Locale.xlsx`
- `LocaleTextHintProvider` pour les indications d’éditeur `{ID}`
- `LocaleExportHook` via `RegisterBeforeExportHook`
- Un hook avant empaquetage qui exclut le classeur de rédaction des paquets de jeu finaux (ignoré pendant la conversion de projet Standalone afin que le classeur reste intact)

`LocaleExportHook` déclare `Data/Locale/Locale.xlsx` comme entrée et les fichiers de langue Lua générés comme sorties pour la détection des modifications d’Export, et actualise son cache interne et les indications de texte de l’éditeur après chaque tentative d’export.

Consultez [Processus de localisation du jeu](<Processus de localisation du jeu.md>) pour les règles du classeur, les fichiers Lua générés et l’utilisation dans le runtime.

## Comportement du menu

Le gestionnaire de menu exige un projet ouvert, vérifie que `Data/Locale/Locale.xlsx` existe et demande au système d’exploitation de l’ouvrir avec l’application de tableur par défaut, en signalant les avertissements et les erreurs traités via `IPluginUserInterface`.

## Langues de l’extension et du jeu

`Plugins/OfficialLocaleTools/locale.json` localise le libellé de menu propre à l’extension et ses messages de diagnostic à l’aide d’`EditorLanguage`. Il est entièrement distinct des catalogues de langues du jeu du projet.