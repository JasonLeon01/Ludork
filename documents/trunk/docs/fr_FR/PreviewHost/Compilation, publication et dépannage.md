# Compilation, publication et dépannage

PreviewHost appartient au projet modifiable. Gardez son exécutable, sa bibliothèque runtime dédiée et son registre de contrôles UI alignés sur les contrôles natifs du projet et le protocole de l’éditeur.

## Préparation des projets Source et Standalone

Pour un projet **C++ Source**, **Compiler** compile le jeu Debug et le runtime d’aperçu sans lancer le gameplay ; une compilation desktop complète avec `ludork-toolchain build native-build` produit également les artefacts d’aperçu. Les projets **Standalone** utilisent le runtime d’aperçu correspondant fourni dans `Binaries`. Les modifications de carte sont prévisualisées immédiatement après chaque changement, sans **Lancer** ni **Exporter**.

Les aperçus Windows x64 prennent en charge les mêmes chaînes d’outils MSVC, MinGW-w64 et LLVM Clang que les compilations du jeu. Suivez [Compiler le projet](<../Développement C++ natif/Compilation et organisation des modules.md#compiler-le-projet>) pour la configuration des chaînes d’outils et les DLL runtime embarquées par les projets modifiables et les paquets.

Compilez uniquement l’hôte d’aperçu sur Windows avec :

```text
.tools\Toolchain\ludork-toolchain.exe build native-build Game Debug --target PreviewHost
```

Sur macOS :

```sh
./.tools/Toolchain/ludork-toolchain build native-build Game Debug --target PreviewHost
```

Validez les artefacts publiés du projet avec `ludork-toolchain build preview validate Game`, en remplaçant `Game` par la racine du projet si nécessaire.

Les modifications de contrôles UI natifs exigent de recompiler le projet et de publier son registre mis à jour. Voir [Adapters UI natifs](<../Développement C++ natif/Adapters UI natifs.md>) pour l’enregistrement des contrôles et le [processus de création d’UI déclarative](<../Scripts Lua et Blueprint/UI déclarative/Processus de création.md>) pour la propriété des ressources et du code généré.

## Configurations de compilation

| Compilation | `LUDORK_BUILD_PREVIEW_HOST` | `LUDORK_BUILD_GAME_APPLICATION` | Validation UI |
|---|---|---|---|
| Développement desktop complet | `ON` | `ON` | Registre desktop correspondant |
| Aperçu uniquement | `ON` | `OFF` | L’hôte publie le registre du projet |
| Jeu uniquement | `OFF` | `ON` | Fournissez le registre desktop correspondant via `LUDORK_UI_REGISTRY_PATH` |

Les compilations croisées pour mobile exigent un registre UI desktop fourni explicitement. Les compilations natives ne génèrent ni Views Lua UI ni déclarations ; utilisez le [processus d’exportation UI](<../Scripts Lua et Blueprint/UI déclarative/Processus de création.md>) distinct. Voir [Exécution, débogage et empaquetage](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md>) pour les enregistrements de compilation et d’exportation requis par **Lancer** et **Empaqueter**.

## Artefacts publiés et recompilation

Une compilation native desktop produit :

| Artefact | Rôle |
|---|---|
| `PreviewHost` | Processus d’aperçu natif pour les cartes, les acteurs, les particules, les sous-titres et l’UI |
| `PreviewHostRuntime` | Bibliothèque runtime d’aperçu dédiée |
| `EditorCache/Preview.json` | Manifeste décrivant les binaires et le registre correspondants |
| `EditorCache/UiPreview.registry.json` | Registre des contrôles UI de version 1 avec un objet `limits` obligatoire pour chaque propriété |
| `EditorCache/Preview.building` | Marqueur temporaire suspendant les connexions pendant une recompilation |

- **Disposition des binaires et reconnexion :** les binaires d’aperçu et de jeu des projets **C++ Source** partagent `bin/<configuration>`, tandis que les projets **Standalone** utilisent `Binaries`. L’éditeur se reconnecte une fois les artefacts mis à jour publiés.
- **Échecs de compilation et validation UI :** les échecs de compilation, d’édition de liens, de description ou de publication rendent l’aperçu indisponible jusqu’à ce que la publication réussie suivante efface `EditorCache/Preview.building`. La validation complète des ressources UI s’exécute ensuite : une erreur de ressource peut faire échouer la compilation tout en laissant l’aperçu nouvellement publié utilisable pour l’édition.
- **Identifiants runtime :** les services d’aperçu génériques utilisent `PreviewRuntimeService` et `PreviewRuntimeSnapshot` ; les composants spécifiques à l’UI utilisent `UiPreviewClient`, `UiPreviewSession` et `UiPreview.registry.json`.

Les JSON d’aperçu **Standalone** manquants, endommagés ou non correspondants sont régénérés à partir du `Binaries/PreviewHost` actuel lors de la préparation de l’aperçu, d’**Enregistrer**, d’**Exporter** ou de `ludork-toolchain build preview ensure <project-root>`. La récupération ne remplace que les deux fichiers JSON d’aperçu et préserve les autres fichiers de cache.

Même avec `formatVersion` égal à `1`, l’absence de `limits` ou une valeur par défaut incompatible avec le type ou les bornes déclarés invalide le registre ; si l’hôte fourni ne peut pas produire un registre valide, mettez à jour le runtime Standalone correspondant avant de régénérer les métadonnées.

En cas d’échec d’une vérification de l’état du projet, l’éditeur indique à la fois l’opération et la cause. Pour un échec de `preview`, vérifiez que les outils de compilation installés sont disponibles et correspondent à la version de l’éditeur ; la vérification suivante relance automatiquement le processus.

Un marqueur `Preview.building` actif bloque la récupération, et des binaires ou dépendances d’hôte manquants produisent des erreurs. Les projets **C++ Source** exigent une compilation dès que leurs métadonnées d’aperçu sélectionnées sont indisponibles.

## Modèles modifiables et paquets finaux

La [conversion Source vers Standalone](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md#convertir-un-projet-source-en-projet-standalone>) compile et publie l’aperçu Release correspondant aux côtés du projet modifiable. Sur macOS, la signature actualise l’identité de compilation de l’aperçu et valide l’hôte avant la publication. Seules les métadonnées d’aperçu sont écrites dans `EditorCache` ; l’enregistrement d’exportation du projet source n’est pas copié.

Les projets modifiables et les modèles, qu’ils soient **C++ Source** ou **Standalone**, incluent la prise en charge de l’aperçu. L’empaquetage final du jeu utilise le registre UI valide du projet pour valider les ressources, puis exclut les exécutables d’aperçu, les bibliothèques runtime dédiées (y compris les bibliothèques versionnées), les manifestes, les marqueurs de compilation, les fichiers d’images temporaires et l’arborescence source `Engine/PreviewHost`. Les exécutables et les bibliothèques runtime du jeu ne lient jamais `PreviewHostRuntime`.

Cette exclusion s’applique aux dispositions en fichiers libres comme en `.ldpak`, ainsi qu’aux répertoires de binaires et de ressources des plateformes, y compris les bundles d’application macOS. L’empaquetage travaille sur une copie de préparation sans retirer la prise en charge de l’aperçu du projet modifiable. Voir [Exécution, débogage et empaquetage](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md#empaquetage>) pour les options de distribution, de chiffrement et de signature.

## Dépannage

| Symptôme | Action |
|---|---|
| L’hôte, le manifeste ou le registre est manquant | **Compilez** le projet **C++ Source**. Pour **Standalone**, régénérez ses métadonnées d’aperçu ; mettez à jour le runtime correspondant si des binaires ou des dépendances sont manquants. Validez ensuite les artefacts publiés. |
| Le protocole ou une capacité est incompatible | Recompilez ou mettez à jour l’hôte pour fournir les [capacités d’aperçu requises](<Architecture et flux de données.md#capacités-et-mesures-de-temps>). Il n’existe aucun moteur de rendu de carte de secours. |
| L’aperçu se met en pause pendant une compilation | Attendez la publication et la reconnexion. Si la compilation a échoué, corrigez l’erreur de compilation et recompilez avant de réessayer l’aperçu. |
| La compilation Windows signale que des fichiers runtime sont en cours d’utilisation | Fermez les processus listés dans le journal de compilation (y compris tout processus de jeu ou de test lancé externalement), puis recompilez. Le journal inclut les ID de processus lorsque Windows peut identifier les propriétaires. |
| Un contrôle natif nouvellement ajouté est indisponible | Recompilez son adapter et son registre ensemble ; ajouter une entrée dans la Palette de l’éditeur ne suffit pas à enregistrer un contrôle natif. |
| L’empaquetage rejette des ressources UI ou un registre | Corrigez l’inadéquation ressource/registre signalée à l’aide de la compilation desktop correspondante ; ne remplacez jamais le registre par celui d’un projet sans rapport. |
| Le glissement ou l’animation de la carte est retardé | Examinez les étapes de mesure de temps dans [Architecture et flux de données](<Architecture et flux de données.md#capacités-et-mesures-de-temps>) à la taille de sortie réelle. Le dessin natif, la relecture GPU, la copie des pixels et la publication UI ont des coûts distincts. |

Les substituts propres à chaque vue et les contenus non pris en charge sont documentés dans [Aperçus UI, acteurs, particules et sous-titres](<Aperçus UI, acteurs, particules et sous-titres.md>) ; les contrôles d’affichage des cartes se trouvent dans [Aperçus de carte et de monde](<Aperçus de carte et de monde.md>).