# Créer votre premier projet

Créez un projet Standalone à partir d’un modèle, ouvrez sa carte initiale, exportez ses ressources et exécutez-le dans l’éditeur.

## Créer le projet

1. Sur la **Page d’accueil**, sélectionnez **Nouveau projet**.

![Page d’accueil de Ludork avec les projets récents et les actions de création de projet](../../../images/getting-started/start-page.webp)

2. Sélectionnez **Standalone** et conservez **Vide** sous **Modèle de jeu**.
3. Laissez **Activer la lecture vidéo (FFmpeg)** désactivé, sauf si le jeu doit lire des vidéos. Pour utiliser un assistant d’IA, cochez [Installer le guide de développement avec l’IA et la configuration MCP](<../Guide de l’éditeur/Connecter des outils d’IA avec MCP.md#connecter-un-projet>) avant de créer le projet.
4. Choisissez un répertoire de destination existant, saisissez un nom pour le nouveau projet et remplissez le champ obligatoire **APP_NAME**. Leurs rôles respectifs sont décrits dans [Modèles de projet](<Modèles de projet.md#référence-des-modèles>).
5. Confirmez le chemin de destination et sélectionnez **Créer**. Ludork ouvre `Main.proj` une fois la création terminée.

> **Remarque :** Les éditeurs de version stable téléchargent le modèle correspondant lors de la première utilisation. Consultez [Obtenir les modèles](<Modèles de projet.md#obtenir-les-modèles>) pour la disponibilité, la réutilisation hors ligne et l’annulation.

![Fenêtre Nouveau projet avec le modèle Standalone sélectionné](../../../images/getting-started/new-project.webp)

## Enregistrer et exécuter

1. Sélectionnez une carte dans la **Liste des cartes**.
2. Sélectionnez **Exporter** et corrigez les erreurs signalées. **Lancer** exige une exportation réussie.
3. Sélectionnez **Lancer**. Windows prend en charge le mode intégré ou le mode fenêtre séparée ; les autres plateformes utilisent une fenêtre séparée. Consultez [Compiler, exporter et lancer](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md#compiler-exporter-et-lancer>) pour les paramètres de fenêtre et les détails de l’exportation.
4. Ouvrez **Console** pour voir la sortie du runtime. L’édition du projet est désactivée pendant que le jeu tourne, sauf si le [Débogage en direct](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md#débogage-en-direct>) a été activé avant de lancer.
5. Sélectionnez le même bouton, devenu **Arrêter**, pour terminer le jeu et reprendre l’édition.

Le runtime crée la configuration utilisateur lorsqu’il n’en existe aucune pour l’`APP_NAME` du projet ; sinon, il réutilise les paramètres existants. Consultez [Configuration du jeu](<../Guide de l’éditeur/Paramètres du projet et organisation des ressources.md#configuration-du-jeu>) pour son format, son emplacement et ses règles de partage.
