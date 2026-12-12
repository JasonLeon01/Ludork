# Modèles de jeu

Les modèles de jeu fournissent du contenu de gameplay facultatif qui se superpose à la base de projet **Vide** lors de la [création d’un projet](<../Premiers pas/Modèles de projet.md>). Le modèle **Vide** fournit le runtime partagé, l’écran de titre, les paramètres, la sauvegarde/chargement et la carte plein écran documentés dans le [Guide de l’éditeur](<../Guide de l’éditeur/Page d’accueil, espace de travail et raccourcis.md>) et [Scripts Lua et Blueprint](<../Scripts Lua et Blueprint/Runtime Lua et modules.md>). Ce chapitre présente les modèles de gameplay spécialisés construits sur cette base.

Chaque modèle de jeu ajoute ses propres fichiers `Assets`, `Data` et `Scripts` et remplace intégralement les fichiers de la base situés au même chemin relatif, y compris les cartes JSON et les points d’entrée `Source.*` partagés tels que `Source.MapActors.Player`, `Source.GameInstance` et `Source.Scenes.SceneMap`.

## Modèles disponibles

| Modèle | Résumé | Point d’entrée |
|---|---|---|
| **Tour magique** | RPG de tour jouable en vue de dessus avec déplacement sur grille, pathfinding A* à quatre directions, résolution de combat au tour par tour, schémas de données générales, HUD, boutiques, dialogues, téléporteurs d’étage et cartes d’exemple. | [Vue d’ensemble de Tour magique](<Tour magique/Vue d’ensemble.md>) |
| **Tir en barrage** | Jeu de tir à défilement vertical jouable (**Starfall**) comprenant deux niveaux, déplacement libre, tir automatique, bonus d’arme temporaires, motifs de tir pilotés par données et combats de boss. | [Tir en barrage](<Tir en barrage.md>) |
