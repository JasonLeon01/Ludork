# Modèles de jeu

Les modèles de jeu fournissent du contenu de gameplay facultatif qui se superpose à la base de projet **Vide** lors de la [création d’un projet](<../Premiers pas/Modèles de projet.md>). Le modèle **Vide** fournit le runtime partagé, l’écran de titre, les paramètres, la sauvegarde/chargement et la carte plein écran documentés dans le [Guide de l’éditeur](<../Guide de l’éditeur/Page d’accueil, espace de travail et raccourcis.md>) et [Scripts Lua et Blueprint](<../Scripts Lua et Blueprint/Runtime Lua et modules.md>). Ce chapitre présente les modèles de gameplay spécialisés construits sur cette base.

Chaque modèle de jeu ajoute ses propres fichiers `Assets`, `Data` et `Scripts` et remplace intégralement les fichiers de la base situés au même chemin relatif, y compris les cartes JSON et les points d’entrée `Source.*` partagés tels que `Source.MapActors.Player`, `Source.GameInstance` et `Source.Scenes.SceneMap`.

L’éditeur applique uniquement le modèle choisi ; lorsque **Inclure le serveur** est coché, il superpose également les scripts `Server/lua/` de ce modèle au serveur de base. **Tour magique** et **Tir en barrage** maintiennent chacun leurs propres modules de classement et énumérations dans `Scripts/Common/`, tandis que tout nouveau modèle part de la base **Vide** (complétée par le serveur de base si l’option est activée).

## Modèles disponibles

| Modèle | Résumé | Point d’entrée |
|---|---|---|
| **Tour magique** | RPG de tour jouable en vue de dessus avec déplacement sur grille, pathfinding A* à quatre directions, résolution de combat au tour par tour, schémas de données générales, HUD, boutiques, dialogues, téléporteurs d’étage et cartes d’exemple. | [Vue d’ensemble de Tour magique](<Tour magique/Vue d’ensemble.md>) |
| **Tir en barrage** | Jeu de tir à défilement vertical jouable (**Starfall**) comprenant deux niveaux, déplacement libre, tir automatique, bonus d’arme temporaires, motifs de tir pilotés par données et combats de boss. | [Tir en barrage](<Tir en barrage.md>) |

## Classements en ligne

**Tour magique** et **Tir en barrage** maintiennent chacun un classement indépendant qui apparaît lorsque [**Exécuter le serveur local**](<../Serveur simple/Déploiement et paramètres de l’éditeur.md#configurer-le-client-de-développement>) est activé en Debug ou que [l’intégration serveur est configurée sur un client empaqueté](<../Serveur simple/Déploiement et paramètres de l’éditeur.md#configurer-un-client-empaqueté>), et reste masqué lorsque l’intégration serveur est désactivée. Cochez **Inclure le serveur** à la création du projet pour copier les scripts serveur correspondants.

Lors de la première requête de classement d’un nouveau joueur, le client appelle `Guest.Register` : le serveur génère un identifiant et un jeton de connexion aléatoires, ne stocke qu’une empreinte du jeton et associe le compte à la connexion. Le client enregistre les deux valeurs dans `Guest.json` au sein du répertoire des données utilisateur de l’application, indépendamment des emplacements de sauvegarde. Gardez ce fichier confidentiel — sa perte entraîne la perte d’accès à cette identité invitée. Les connexions suivantes vérifient le jeton enregistré via `Guest.Login`, et la reconnexion réauthentifie automatiquement le joueur sans renvoyer une soumission interrompue.

`Leaderboard.GetTop` et `Leaderboard.Submit` exigent tous deux un compte associé. Le serveur conserve le meilleur score entier positif ou nul de chaque joueur et renvoie à la fois le record personnel et les dix meilleurs résultats, classés par ordre décroissant et départagés par identifiant complet croissant. L’interface n’affiche que les huit derniers caractères de chaque identifiant et met en évidence la ligne du joueur courant. Comme ces exemples font confiance au score déclaré par le client, un client modifié peut envoyer n’importe quelle valeur.

Pour personnaliser l’authentification ou le classement, modifiez `Scripts/Source/Net/Guest.lua`, `Scripts/Source/Net/Leaderboard.lua`, `Server/lua/Guest.lua` et `Server/lua/Leaderboard.lua`. Les [énumérations partagées](<../Serveur simple/Déploiement et paramètres de l’éditeur.md#modules-lua-partagés>) définissent les noms des modules et des RPC, les codes d’erreur réseau, les types de classement et les résultats de soumission.
