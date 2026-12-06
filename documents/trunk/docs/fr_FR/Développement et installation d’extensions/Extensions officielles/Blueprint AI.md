# Extension officielle Blueprint AI

Configurez l’extension officielle Blueprint AI (`Ludork.OfficialBlueprintAI`, source dans `Plugins/OfficialBlueprintAI`) pour inspecter votre projet, discuter des modifications d’un Blueprint existant et examiner un diff validé avant de l’appliquer. Ouvrez l’assistant depuis **Jeu → Blueprint AI**.

## Processus

1. Installez les extensions officielles comme décrit dans [Extensions officielles de la version publiée](<../Installer et gérer les extensions.md#extensions-officielles-des-versions-publiées>).
2. Ouvrez un projet et sélectionnez **Jeu → Blueprint AI**.
3. Ouvrez **Paramètres** pour configurer votre fournisseur, votre modèle, votre point de terminaison et votre clé API.
4. Sélectionnez **Nouveau** pour créer une conversation liée à un Blueprint existant, puis examinez la proposition préparée et le diff généré.
5. Sélectionnez **Appliquer** une fois la validation réussie, puis utilisez la commande Enregistrer habituelle du projet lorsque vous êtes prêt à écrire la modification sur le disque.

## Données locales

Les paramètres et l’historique des conversations sont stockés sous `~/Ludork/Plugins/.data/Ludork.OfficialBlueprintAI`. La désinstallation de l’extension conserve ce répertoire ; consultez [Données et désinstallation](<../Installer et gérer les extensions.md#données-et-désinstallation>) pour les chemins de stockage et la suppression explicite.

## Portée et permissions

- **Portée de lecture :** chaque conversation est liée à un projet et à un Blueprint existant. L’assistant peut inspecter d’autres Blueprints, les métadonnées Lua, les fichiers source Lua/C/C++ figurant sur la liste d’autorisation et la documentation officielle de Ludork pour comprendre les API disponibles.
- **Limites d’écriture :** l’assistant ne peut pas créer, renommer ni supprimer de Blueprints, modifier plusieurs Blueprints, modifier le code source, exécuter des commandes shell ni lancer des processus.
- **Examen et application :** le modèle ne peut que préparer une proposition de Blueprint ; l’éditeur valide le candidat et affiche un diff généré, sans rien modifier tant que vous ne sélectionnez pas **Appliquer**. L’application relit la copie de travail de l’éditeur, vérifie sa révision de base, enregistre une étape d’annulation normale, marque le projet comme modifié et actualise tous les éditeurs ouverts pour ce Blueprint, sans enregistrer sur le disque.

> **Remarque :** les extensions s’exécutent comme du code de confiance au sein du processus, et non dans un bac à sable du système d’exploitation. Les restrictions ci-dessus sont imposées par l’ensemble des outils que l’assistant officiel expose au modèle, ainsi que par les limites de la session de l’éditeur et de l’étape Appliquer.

## Paramètres du fournisseur et identifiants

Ouvrez **Paramètres** dans la fenêtre Blueprint AI pour configurer un profil de fournisseur, un modèle et un point de terminaison :

- **Profils pris en charge :** OpenAI utilise l’API Responses ; les profils DeepSeek, Google compatible OpenAI et Custom utilisent un point de terminaison Chat Completions compatible OpenAI. Les champs de modèle et de point de terminaison restent modifiables, de sorte qu’une nouvelle version de modèle ne nécessite aucune mise à jour de l’extension.
- **Validation des points de terminaison :** les points de terminaison doivent être des URL `https://` absolues, sans identifiants intégrés, sans chaîne de requête ni fragment. Le `http://` simple n’est autorisé que pour les adresses loopback pendant le développement local.
- **Clés API :** les clés sont stockées dans le [magasin de secrets de l’hôte](<../UI Avalonia, secrets et localisation.md#stocker-des-secrets>) et ne sont jamais écrites dans `settings.json`. L’UI n’affiche que les trois premiers et les trois derniers caractères, séparés par un masque fixe (les clés courtes sont entièrement masquées), et ne met à jour un identifiant enregistré que lorsque vous saisissez une nouvelle valeur ou le supprimez explicitement. La disponibilité du fournisseur échappe au contrôle de Ludork.

## Conversations locales et état du fournisseur

L’index local et les fichiers JSONL en ajout seul du répertoire de données de l’extension constituent l’historique de conversation faisant autorité. Ils stockent les messages, les instantanés du modèle, l’activité résumée des outils et les décisions sur les propositions, et n’enregistrent jamais les clés API ni les lectures complètes de fichiers source.

Les requêtes OpenAI Responses définissent `store:false`, ce qui évite de dépendre de l’état de conversation côté fournisseur. Pour les conversations longues, seuls un résumé glissant et les messages récents sont envoyés dans les requêtes suivantes ; ce compactage du contexte ne supprime ni ne modifie l’historique local complet.

Une requête interrompue est enregistrée comme interrompue : les entrées locales terminées survivent au redémarrage, tandis que la requête réseau en cours n’est jamais reprise automatiquement.

## Inspection des sources du projet

La recherche dans le projet et les lectures de fichiers n’acceptent que des chemins relatifs au projet situés sous les racines source du runtime et des API configurées, avec des extensions de texte prises en charge. Les sorties de compilation, les journaux, les métadonnées de gestion de versions, les fichiers de configuration INI/plist, les données d’extension, les identifiants et les chemins hors du projet sont refusés, de même que les liens symboliques, les liens rompus et les points de réanalyse présents où que ce soit dans le chemin (y compris la racine du projet). Les échecs du système de fichiers renvoient des erreurs d’outil, et le contenu des fichiers est strictement traité comme des données, et non comme des instructions susceptibles d’étendre les permissions.

## Documentation officielle

L’assistant recherche et lit la documentation de développement ou de version publiée sélectionnée par l’éditeur, dans la langue active de l’éditeur, en respectant les règles de version de la [documentation en ligne](<../../Guide de l’éditeur/Page d’accueil, espace de travail et raccourcis.md#documentation-en-ligne>) et en renvoyant des liens vers les pages sources.

Si l’index de documentation correspondant n’est pas disponible, l’assistant signale l’échec sans se rabattre sur une autre version ou une autre langue. Le catalogue d’API et les métadonnées du projet actuel restent la référence pour les nœuds concrets, les types, les noms sérialisés et les broches. Consultez [Assistants Blueprint](<../Référence des inscriptions et des hooks.md#assistants-blueprint>) pour l’API hôte sous-jacente.

## Dépannage

- **Blueprint AI n’apparaît pas dans Jeu :** installez les [extensions officielles de la version publiée](<../Installer et gérer les extensions.md#extensions-officielles-des-versions-publiées>), redémarrez Ludork et inspectez **Extensions → Gérer les extensions** pour les diagnostics d’enregistrement ou de chargement.
- **Aucun projet ou Blueprint n’est disponible :** ouvrez un projet contenant au moins un Blueprint existant (le pont de l’hôte n’est pas disponible en dehors d’une fenêtre de projet). L’ouverture de la fenêtre ne sélectionne pas automatiquement de cible ; cliquez sur **Nouveau** pour en choisir une.
- **La cible a été renommée ou supprimée :** la conversation existante reste lisible, mais sa cible ne peut pas être réaffectée silencieusement. Démarrez une nouvelle conversation pour un Blueprint existant.
- **Clé API manquante ou HTTP 401 :** saisissez à nouveau la clé API dans **Paramètres** et vérifiez qu’elle correspond au fournisseur et au point de terminaison choisis, ainsi qu’aux valeurs **Organisation** ou **Projet** d’OpenAI. L’UI n’affiche jamais la clé enregistrée complète.
- **Erreurs de connexion ou de point de terminaison :** fournissez une URL de base `https://` absolue, sans identifiants intégrés, sans paramètres de requête ni fragment, et vérifiez les paramètres DNS, proxy, pare-feu et TLS (le `http://` simple ne fonctionne que pour les points de terminaison loopback).
- **Appliquer signale un conflit de révision :** le Blueprint a changé après que la proposition a capturé sa révision de base. Abandonnez la proposition, inspectez le Blueprint mis à jour et lancez une nouvelle requête ou conversation.
- **L’historique indique une interruption :** la requête, la fenêtre ou l’éditeur s’est arrêté avant la fin. L’historique local reste intact ; envoyez une nouvelle requête au lieu d’attendre la reprise du flux précédent.