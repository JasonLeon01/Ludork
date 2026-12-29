# Exécution, débogage et publication

## Sur quelles plateformes puis-je développer et publier ?

L’éditeur fonctionne sur Windows x64 et macOS Apple Silicon. Les deux peuvent empaqueter des jeux de bureau pour leur plateforme hôte, des jeux Android et des jeux Web. Windows x64 peut aussi empaqueter des AppImage Linux x86_64 via WSL2, tandis que macOS Apple Silicon peut aussi empaqueter des jeux iOS et HarmonyOS. Les deux systèmes permettent aussi d’exporter des [projets Xcode](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md#projets-xcode>) pour macOS ou iOS. Ces exportations et l’empaquetage pour Linux, mobile et Web nécessitent un projet **C++ Source**. **Standalone** utilise le runtime précompilé de la plateforme hôte de l’éditeur. Voir [Plateformes prises en charge](<../Documentation Ludork.md#plateformes-prises-en-charge>) pour les versions minimales et [Empaquetage](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md#empaquetage>) pour les outils requis.

## Pourquoi Lancer est-il indisponible, et quand utiliser Compiler ou Exporter ?

Avant le premier **Lancer**, effectuez une opération **Exporter** réussie. Les projets **C++ Source** exigent en outre une compilation Debug réussie via **Compiler** ou `ludork-toolchain build native-build`. **Compiler** compile le code natif, tandis qu’**Exporter** génère les modules Lua et les programmes de matériaux à partir des données du projet ; les modifications de Lua, du JSON UI, des données de jeu et de la localisation ne nécessitent pas de compilation native. En cas d’échec de la préparation, examinez la première erreur signalée. Voir [Compiler, Exporter et Lancer](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md#compiler-exporter-et-lancer>).

## Le Débogage en direct enregistre-t-il les modifications dans mon projet ?

Le [débogage en direct](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md#débogage-en-direct>) permet de modifier la carte et les acteurs en jeu. Ces modifications ne disposent pas d’un historique Annuler/Rétablir et laissent intacts les documents du projet. Une sauvegarde de partie peut en conserver les effets. Ludork enregistre les [points d’arrêt, règles de comptage et espions](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md#paramètres-du-débogueur>) dans le dossier `EditorCache` du projet pour les prochaines sessions. L’arrêt du jeu efface les valeurs capturées et les compteurs.

## Pourquoi Confirmer est-il désactivé dans Empaqueter le projet ?

Survolez le bouton désactivé pour voir la raison. Le script d’entrée doit déclarer un `APP_NAME` statique valide (fourni initialement via [Nouveau projet](<../Premiers pas/Modèles de projet.md#référence-des-modèles>)). Voir [Empaquetage](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md#empaquetage>) pour les règles de déclaration et les autres exigences d’empaquetage.
