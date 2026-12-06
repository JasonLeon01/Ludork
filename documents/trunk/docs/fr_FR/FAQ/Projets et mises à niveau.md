# Projets et mises à niveau

## Quel modèle de projet choisir ?

Choisissez **Standalone** pour construire le gameplay avec Lua, Blueprint, des données et des ressources en utilisant le runtime précompilé, sans compilateur natif. Choisissez **C++ Source** pour modifier les services natifs ou les liaisons, ou pour empaqueter vers Linux, iOS, HarmonyOS, Android ou Web. La lecture vidéo est une option de modèle indépendante. Voir [Référence des modèles](<../Premiers pas/Modèles de projet.md#référence-des-modèles>).

## Pourquoi un modèle de projet est-il indisponible, et peut-on créer des projets hors ligne ?

Les éditeurs de versions publiées téléchargent les modèles correspondant à leur version complète, y compris le numéro de correctif ; si cette version ou ce modèle n’a pas été publié, la création de projet le signale comme indisponible. Un cache de modèles complet et valide peut être réutilisé hors ligne. Les éditeurs de développement utilisent les modèles fournis et signalent les fichiers manquants sans télécharger de remplacement. Voir [Obtenir les modèles](<../Premiers pas/Modèles de projet.md#obtenir-les-modèles>).

## La mise à jour de Ludork met-elle automatiquement à jour un projet existant ?

Les mises à jour du projet Game et des modèles par défaut ne modifient pas automatiquement les projets déjà créés à partir d’eux ; appliquez manuellement les changements souhaités à chaque projet. `Main.proj.version` enregistre la version de compatibilité du moteur (`v1.0` pour cette édition), distincte de la version de publication du jeu et du format de sauvegarde. Voir [Variantes des modèles](<../Scripts Lua et Blueprint/Gameplay par défaut/Vue d’ensemble du modèle par défaut.md#variantes-de-modèles>) et [Main.proj](<../Guide de l’éditeur/Paramètres du projet et organisation des ressources.md#mainproj>).