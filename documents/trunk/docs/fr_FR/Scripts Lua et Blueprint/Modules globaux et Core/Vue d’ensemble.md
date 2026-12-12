# Vue d’ensemble des modules globaux et Core

Cette section documente les trois modules Lua natifs (`Engine`, `GlobalCore` et `GlobalFunctions`) et les modules partagés `Global.*` fournis par le Gameplay par défaut.

| Module | Rôle |
|---|---|
| `Engine` | Acteurs, composants, entrées, graphismes, données et contrôles UI. |
| `GlobalCore` | Scènes, cartes, caméras, gestionnaires de ressources et système de capacités. |
| `GlobalFunctions` | Helpers Lua natifs regroupés en `Components`, `Manager`, `NodeGraph` et `UI`. |
| `Global.*` | Modules partagés du projet Game, tels que `Global.BaseActor` et `Global.GameMap`. |

Chargez les modules natifs par leur nom racine (`require("Engine")`) et les modules du projet par leur chemin pointé complet (`require("Global.GameMap")`). Les [bibliothèques de nœuds Lua](<../Fonctions de nœud/Vue d’ensemble.md>) telles que `GlobalFunctions.Math` se chargent comme des modules distincts et ne sont pas membres de la table racine native `GlobalFunctions`. Voir [Runtime Lua et modules](<../Runtime Lua et modules.md>) pour l’ordre de chargement au démarrage.

## Index des thèmes

| Thème | Documentation |
|---|---|
| Proxys d’instantanés Lua distants, RPC asynchrones, messages à sens unique, événements en ligne et sondes de connexion (`Global.Net`, `Global.NetProxy`, `GlobalCore.Server.CheckConnectionAsync`) | [API client native du serveur simple](<../../Serveur simple/API client native.md>) |
| Courbes, données d’animation et lecture d’animations | [Engine : courbes scalaires](<Core Modules/Engine/Courbes scalaires.md>), [Engine : courbes vectorielles](<Core Modules/Engine/Courbes vectorielles.md>), [Engine : données d’animation et graphismes](<Core Modules/Engine/Données d’animation et graphismes.md>) et [GlobalCore : animation et lumière](<Core Modules/GlobalCore/Animation et lumière.md>) |
| Acteurs, personnages et composants | [Engine : types de gameplay](<Core Modules/Engine/Types de gameplay.md>) |
| Calques de tuiles, cartes de tuiles, AutoTiles, tilesets et matériaux | [Engine : cartes et matériaux](<Core Modules/Engine/Cartes et matériaux.md>) |
| Services de carte, brouillard, panorama, rendu partagé/d’aperçu et streaming du monde | [GlobalCore : carte et brouillard](<Core Modules/GlobalCore/Carte et brouillard.md>) |
| Déplacement continu des acteurs en coordonnées de carte | [Global.BaseActor](<Global APIs/BaseActor.md>) |
| Classe de carte du projet (requêtes d’acteurs, modifications de terrain et lumières de carte) | [Global.GameMap](<Global APIs/GameMap.md>) |
| Filtres audio (`SoundFilter`, `MusicFilter`), lecture Manager (`playSE`, `playVoice`, `playMusic`) et nœuds audio | [Engine : filtres audio](<Core Modules/Engine/Filtres audio.md>), [API Lua GlobalFunctions](<Core Modules/GlobalFunctions.md>) et [Vue d’ensemble des fonctions de nœud](<../Fonctions de nœud/Vue d’ensemble.md>) |
| Clavier, souris, tactile, joystick et capture des entrées | [Engine : entrées et services](<Core Modules/Engine/Entrées et services.md>) |
| Horloge par image, états de rendu, particules et émetteurs | [Engine : temps, rendu et particules](<Core Modules/Engine/Temps, rendu et particules.md>) |
| Minuteries et gestion du temps | [GlobalCore : gestion du temps](<Core Modules/GlobalCore/Gestion du temps.md>) |
| Contrôles UI de mise en page, d’image, de texte, de fenêtre et interactifs | [Engine : valeurs du runtime et contrôles fonctionnels](<Core Modules/Engine/Valeurs du runtime et contrôles fonctionnels.md>), [Engine : contrôles de mise en page et d’image](<Core Modules/Engine/Contrôles de mise en page et d’image.md>), [Engine : texte et fenêtres](<Core Modules/Engine/Texte et fenêtres.md>) et [Engine : contrôles UI interactifs et déclaratifs](<Core Modules/Engine/Contrôles UI interactifs et déclaratifs.md>) |
| Caméra, navigation par focus et astuces courantes | [GlobalCore : caméra et focus](<Core Modules/GlobalCore/Caméra et focus.md>) |
| Scènes, services système, affichage, graphismes, effets d’écran et transitions | [GlobalCore : scènes et système](<Core Modules/GlobalCore/Scènes et système.md>) |
| `UIManager`, météo et racine du module `GlobalCore` | [GlobalCore : UI, météo et racine du module](<Core Modules/GlobalCore/UI, météo et racine du module.md>) |
| Attributs, capacités, effets et étiquettes de gameplay | [API Gameplay GlobalCore](<Global APIs/Gameplay.md>) |
| Chargement des textures, polices, shaders et sons (chemins `/Game/Assets/...`) | [GlobalCore : gestionnaires de ressources](<Core Modules/GlobalCore/Gestionnaires de ressources.md>) |
| `EventBus`, données JSON, constantes de fichiers de ressources, aperçus de sauvegarde et racine du module `Engine` | [Engine : événements et racine du module](<Core Modules/Engine/Événements et racine du module.md>) |
| Métadonnées de composants, helpers de sérialisation et helpers de couleur | [API Lua GlobalFunctions](<Core Modules/GlobalFunctions.md>) |
