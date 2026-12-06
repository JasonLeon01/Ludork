# Distribution

Empaquetez une extension tierce sous la forme d’un unique répertoire source autonome que les destinataires peuvent importer dans la portée globale ou celle du projet actuel.

## Contenu du répertoire

- **À inclure :** `plugin.json` (avec `minimumEditorVersion` défini à `1.0.0` au minimum), tous les fichiers source `.cs` requis, les ressources de l’extension (telles que les fichiers JSON de locale) et les mentions de licence. Documentez les versions d’éditeur prises en charge et toute configuration requise après l’importation.
- **À exclure :** les sorties de compilation (`bin/`, `obj/`), les paramètres locaux, les identifiants, `.data`, ainsi que toute arborescence `__ProjectPlugins` ou tout registre `plugins.json` englobant. Les destinataires choisissent leur propre portée lors de l’importation ; les distributions officielles de l’éditeur n’incluent jamais d’extensions de projet.

Pour les règles de compilation du code source et le rôle d’un fichier `.csproj` facultatif, consultez [Répertoire source](<Manifeste et extension minimale.md#répertoire-source>).

## Installation

Les destinataires importent le répertoire source complet et redémarrent Ludork. Consultez [Installer et gérer les extensions](<Installer et gérer les extensions.md>) pour le choix de la portée, les mises à jour et le comportement des données conservées.