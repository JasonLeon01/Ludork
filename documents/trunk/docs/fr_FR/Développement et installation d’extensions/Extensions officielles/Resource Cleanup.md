# Extension officielle Resource Cleanup

L’extension officielle Resource Cleanup (`Plugins/OfficialResourceCleanup`) analyse un projet enregistré à la recherche de ressources sans référence statique détectée, vous permet de protéger les chemins chargés dynamiquement et déplace les candidats confirmés vers la corbeille du système d’exploitation.

## Processus

Installez l’extension officielle Resource Cleanup via [Extensions officielles de la version publiée](<../Installer et gérer les extensions.md#extensions-officielles-des-versions-publiées>), puis ouvrez un projet, arrêtez le jeu et enregistrez toutes les modifications en attente avant de lancer l’analyse.

1. Sélectionnez **Extensions → Resource Cleanup**. La fenêtre sépare la liste de protection intégrée en lecture seule des chemins à conserver supplémentaires du projet.
2. Examinez la liste de protection intégrée. Elle comprend les [répertoires de ressources fixes](<../../Guide de l’éditeur/Paramètres du projet et organisation des ressources.md#répertoires-de-ressources-fixes>) de l’éditeur, les ressources par défaut de l’interface, les icônes d’application et les licences des ressources, ainsi que le chemin exact `Data/Materials/Reflection.json` même si aucune référence n’est détectée. Les ressources référencées par les fichiers des répertoires protégés sont également conservées.
3. Ajoutez à la liste de conservation supplémentaire les fichiers ou répertoires relatifs au projet chargés via des chemins Lua dynamiques, un par ligne (par exemple `Assets/Characters/Dynamic` ou `Data/Animations/GeneratedEffect.json`). Indiquer un répertoire protège tout ce qu’il contient.
4. Sélectionnez **Analyser**. L’analyse s’exécute en arrière-plan en affichant l’étape, la progression et le chemin en cours ; **Annuler** arrête l’analyse sans rien mettre à la corbeille.
5. Inspectez les onglets **Data** et **Assets**, qui affichent chacun les chemins relatifs au projet, les tailles, les nombres et les totaux par fichier. La présence d’un candidat dans la liste signifie qu’aucune référence statique prise en charge n’a été trouvée — pas que son utilisation dans le runtime a été réfutée.
6. Pour protéger un fichier répertorié, sélectionnez sa ligne et choisissez **Conserver la sélection et relancer l’analyse**, ou modifiez la liste de conservation et relancez l’analyse. Modifier la liste de conservation invalide le rapport précédent, et tout problème d’analyse doit être résolu avant que la mise à la corbeille ne se déverrouille.
7. Sélectionnez **Mettre à la corbeille**, confirmez le nombre final de fichiers et la taille totale, puis poursuivez. La mise à la corbeille s’applique à tous les candidats du rapport actuel après que l’hôte l’a revalidé par rapport aux fichiers actuels du projet.
8. Examinez les fichiers déplacés, les éventuelles erreurs et les fichiers non traités. Une annulation ou des erreurs interrompent les déplacements suivants, tandis que les fichiers déjà déplacés restent dans la corbeille du système ; lancez une nouvelle analyse avant de nettoyer à nouveau.

Les chemins à conserver supplémentaires sont enregistrés dans `EditorCache/ResourceCleanupKeep.list` lors de l’analyse, de l’enregistrement de la liste ou de la fermeture de la fenêtre. Ouvrir la fenêtre avec une liste vide ne crée aucun fichier, vider la liste puis l’enregistrer supprime le fichier, et les entrées intégrées n’y sont jamais copiées. Si l’enregistrement échoue, la fenêtre reste ouverte et affiche l’erreur.

## Limites de l’analyse

> **Important :** Resource Cleanup n’effectue qu’une analyse statique — elle n’exécute jamais Lua, ne trace pas le gameplay et ne déduit pas les chemins concaténés ou calculés dans le runtime. Ajoutez les chemins de ressources dynamiques à la liste de conservation et examinez chaque candidat, même lorsque l’analyse ne signale aucun problème.

- **Sources analysées :** lit chaque carte ordinaire et chaque carte enfant de carte du monde, toutes les sources Lua et tous les fichiers Data structurés pris en charge. Les dépendances Data sont suivies avant d’évaluer les Assets, de sorte qu’un fichier Data non référencé ne maintient pas ses propres dépendances Assets. Les champs de Blueprint et les surcharges d’instance de carte sont parcourus récursivement à l’aide des métadonnées, y compris les références de ressources à l’intérieur des composants et des conteneurs typés.
- **Types protégés et candidats :** les cartes, `Data/General`, `Data/UI`, `Data/Configs`, `Data/Locale` et leurs références prises en charge restent protégés. Les candidats Data se limitent à Materials, Tilesets, AutoTiles, Blueprints, CommonFunctions, Animations, Particles, Curves et TextConfigs (les formats Data inconnus ne sont jamais candidats). Les scripts Lua sont analysés pour leurs références mais ne sont jamais supprimés, les miroirs UI générés et les stubs de déclaration ne comptent pas comme utilisation indépendante.
- **Prise en charge des expressions Lua :** reconnaît les littéraux de chaîne, les parenthèses, les alias de constantes et les branches conditionnelles `and`/`or` dans les arguments des API de ressources connues, en conservant par prudence les chemins constants de chaque branche et en suivant leurs dépendances Data.
- **Contrôles de sécurité du système de fichiers :** les liens symboliques, les liens rompus, les points de réanalyse et les chemins inaccessibles (y compris la racine du projet) produisent des problèmes d’analyse et bloquent la mise à la corbeille ; les contrôles sont répétés avant le déplacement des fichiers. Les entrées de conservation peuvent désigner des chemins qui n’existent pas encore, mais ne peuvent pas contourner les contrôles de sécurité sur les répertoires ancêtres existants.

## Mise à la corbeille et état de l’éditeur

La mise à la corbeille suit les mêmes règles de corbeille, d’échec et de récupération que la [suppression de ressources dans l’éditeur](<../../Guide de l’éditeur/Page d’accueil, espace de travail et raccourcis.md#explorateur-de-fichiers-et-arbre-des-références>). Le projet doit être enregistré avant l’analyse, les rapports ne peuvent pas être réutilisés après une mise à la corbeille, et toute modification d’une entrée du projet invalide le rapport actuel.

## Contrat de l’extension

L’extension officielle Resource Cleanup enregistre une commande de menu ordinaire et possède sa fenêtre Avalonia, sa liste de protection intégrée et ses traductions. `PluginMenuContext.ResourceCleanupHost` fournit le pont restreint `IResourceCleanupHost` pour lire et enregistrer les chemins à conserver du projet, analyser avec progression et annulation, et mettre un rapport à la corbeille par ID, sans exposer de documents modifiables de l’éditeur ni de suppression arbitraire de fichiers.
