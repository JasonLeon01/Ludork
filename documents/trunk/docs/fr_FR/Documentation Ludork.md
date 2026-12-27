# Documentation Ludork

Ludork réunit un éditeur visuel, des graphes Blueprint, des scripts Lua et un runtime C++20 extensible pour les jeux 2D centrés sur des cartes. Ce manuel vous guide pour configurer des projets, créer des cartes, des acteurs, des données, des animations et des interfaces utilisateur, puis exécuter ou empaqueter votre jeu.

Les téléchargements et les informations sur le projet sont disponibles sur le [site web de Ludork](https://jasonleon01.github.io/Ludork/?lang=fr_FR) ; son pied de page renvoie également aux [avis de tiers](<../THIRD_PARTY_NOTICES_fr_FR.md>).

## Choisir un parcours d’apprentissage

| Si vous souhaitez… | Commencez ici |
|---|---|
| Créer un projet jouable | [Créer votre premier projet](<Premiers pas/Créer votre premier projet.md>) |
| Créer des cartes, des ressources et des données de projet | [Page d’accueil, espace de travail et raccourcis](<Guide de l’éditeur/Page d’accueil, espace de travail et raccourcis.md>) |
| Configurer les étiquettes, les lumières, les particules, les sprites instanciés et les acteurs enfants d’un acteur | [Composants d’acteur](<Guide de l’éditeur/Composants d’acteur/Vue d’ensemble.md>) |
| Consulter le rôle de chaque contrôle de la Palette | [Contrôles UI de la palette](<Guide de l’éditeur/Contrôles UI de la palette.md>) |
| Créer des effets de matériau et des surcharges de paramètres d’instance | [Matériaux](<Guide de l’éditeur/Matériaux.md>) |
| Créer des effets de particules GPU pour les acteurs et l’UI | [Particules communes](<Guide de l’éditeur/Particules communes.md>) |
| Ajouter des sous-titres synchronisés aux vidéos | [Sous-titres de vidéo](<Guide de l’éditeur/Sous-titres de vidéo.md>) |
| Apprendre Lua | [Bases du Lua](<Premiers pas/Bases du Lua.md>) |
| Écrire le gameplay en Lua ou en Blueprint | [Runtime Lua et modules](<Scripts Lua et Blueprint/Runtime Lua et modules.md>) |
| Explorer les modèles de jeu intégrés (comme Tour magique) | [Modèles de jeu](<Modèles de jeu/Vue d’ensemble.md>) |
| Publier un jeu WebGL avec les statistiques et classements h5mota | [Intégration de l’API h5mota](<Guide de l’éditeur/Intégration de l’API h5mota.md>) |
| Ajouter ou modifier des API du runtime natif | [Compilation et organisation des modules](<Développement C++ natif/Compilation et organisation des modules.md>) |
| Déployer le stockage distant facultatif des comptes | [Serveur simple](<Serveur simple/Déploiement et paramètres de l’éditeur.md>) |
| Prévisualiser les cartes et les ressources ou préparer l’hôte d’aperçu natif | [PreviewHost](<PreviewHost/Vue d’ensemble.md>) |
| Installer ou écrire une extension d’éditeur de confiance | [Installer et gérer les extensions](<Développement et installation d’extensions/Installer et gérer les extensions.md>) |
| Trouver les ressources non référencées du projet | [Extension officielle Resource Cleanup](<Développement et installation d’extensions/Extensions officielles/Resource Cleanup.md>) |

## Plateformes prises en charge

### Éditeurs

| Plateforme | Version minimale prise en charge |
|---|---|
| Windows | Windows 10, x64 |
| macOS | Apple Silicon, macOS 13.3 |

### Jeux

| Plateforme | Version minimale prise en charge | Remarques |
|---|---|---|
| Windows | Windows 10, x64 | |
| Linux | x86_64 ; glibc et ABI système compatibles avec la distribution de compilation | [Empaquetage AppImage](<Guide de l’éditeur/Exécution, débogage et empaquetage.md#linux>) sur Windows x64 avec WSL2. Projet C++ Source requis. |
| macOS | Apple Silicon, macOS 13.3 | |
| iOS | iOS 16.3, arm64 | Projet C++ Source requis. |
| HarmonyOS | HarmonyOS 6.0.2 / API 22, arm64-v8a | Téléphones, tablettes et appareils 2-en-1. Projet C++ Source requis. |
| Android | Android 7.0 / API 24, arm64-v8a | Projet C++ Source requis. |
| Web | WebGL 2 | Projet C++ Source requis. |

Compilez les paquets Linux sur Windows x64 avec WSL2, les paquets Android sur Windows x64 ou macOS Apple Silicon, et les paquets iOS et HarmonyOS sur macOS Apple Silicon. Windows et macOS permettent d’exporter des [projets Xcode pour macOS et iOS](<Guide de l’éditeur/Exécution, débogage et empaquetage.md#projets-xcode>) à compiler sur Mac. Un projet Standalone utilise le runtime précompilé de la plateforme hôte de l’éditeur. Voir [Exécution, débogage et empaquetage](<Guide de l’éditeur/Exécution, débogage et empaquetage.md>) pour les outils par plateforme et les options de signature.

## Conventions de la documentation

- Les chemins sont relatifs à la racine du projet, sauf indication contraire dans une page.
- Les commandes de menu, les boutons et les noms de champs correspondent à l’interface française de l’éditeur ; les noms que l’interface conserve en anglais restent en anglais.
- Le jeu fourni avec le projet Game n’existe qu’en anglais et en chinois. Les libellés affichés en jeu sont donc cités en anglais, et les fenêtres du Gameplay par défaut portent le nom de leur classe Lua (`WindowItem`, `WindowConfig`, …).

## Licences du produit et du contenu

La licence logicielle de Ludork, les avis de tiers et les conditions relatives aux ressources du projet Game sont distincts. Examinez ces trois documents avant de redistribuer un paquet de l’éditeur ou un jeu créé à partir du contenu du projet Game.

> **Avertissement :** installer une extension exécute du code de confiance avec les permissions du processus de l’éditeur. Examinez la source et l’origine d’une extension avant de l’importer.