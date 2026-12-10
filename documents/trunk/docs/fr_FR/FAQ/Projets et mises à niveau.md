# Projets et mises à niveau

## Quel modèle de projet choisir ?

Choisissez **Standalone** pour construire le gameplay avec Lua, Blueprint, des données et des ressources en utilisant le runtime précompilé, sans compilateur natif. Choisissez **C++ Source** pour modifier les services natifs ou les liaisons, ou pour empaqueter vers Linux, iOS, HarmonyOS, Android ou Web. La lecture vidéo est une option de modèle indépendante. Voir [Référence des modèles](<../Premiers pas/Modèles de projet.md#référence-des-modèles>).

## Pourquoi un modèle de projet est-il indisponible, et peut-on créer des projets hors ligne ?

La création hors ligne est possible lorsque la base et le contenu choisis sont présents localement ou dans le cache de version. Sinon, l’éditeur télécharge les archives manquantes depuis la publication GitHub correspondant à sa version complète. Voir [Obtenir les modèles](<../Premiers pas/Modèles de projet.md#obtenir-les-modèles>).

## La mise à jour de Ludork met-elle automatiquement à jour un projet existant ?

Les mises à jour du projet Game et des modèles par défaut ne modifient pas automatiquement les projets déjà créés à partir d’eux ; appliquez manuellement les changements souhaités à chaque projet. `Main.proj.version` enregistre la version de compatibilité du moteur (`v1.0` pour cette édition), distincte de la version de publication du jeu et du format de sauvegarde. Voir [Variantes des modèles](<../Scripts Lua et Blueprint/Gameplay par défaut/Vue d’ensemble du modèle par défaut.md#variantes-de-modèles>) et [Main.proj](<../Guide de l’éditeur/Paramètres du projet et organisation des ressources.md#mainproj>).
