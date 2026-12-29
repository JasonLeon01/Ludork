# Animations et courbes

Créez des animations 2D image par image sous `Data/Animations` et des courbes scalaires et vectorielles sous `Data/Curves` pour les effets de combat, les transitions UI et les pistes de particules.

## Animations

Ouvrez **Base de données → Vue d’ensemble de l’animation** (`F5`) pour parcourir les animations du projet, ou choisissez **Jeu → Nouvelle animation** pour créer une ressource JSON sous `Data/Animations`. L’éditeur expose le minutage des images, les pistes visuelles, les segments audio et les marqueurs temporels d’événements.

Stockez les images sources sous `Assets/Animations` (ou un autre sous-répertoire de ressources) ; les champs d’image et de son non vides enregistrent des chemins canoniques `/Game/Assets/...`.

Pour écouter un son, cliquez sur le bouton de lecture de sa vignette à gauche. La lecture de la chronologie s’arrête et le lecteur s’ouvre en pause. Faites glisser le reste de la vignette pour ajouter le son à la chronologie.

![Éditeur d’animation montrant le minutage des images et les commandes d’aperçu](../../../images/editor/animation.webp)

### Exporter des MP4 en local

Enregistrez l’animation avant l’export. Depuis la racine du dépôt, exécutez `.tools\Toolchain\ludork-toolchain.exe assets animation-mp4` (Windows) ou `./.tools/Toolchain/ludork-toolchain assets animation-mp4` (macOS) pour exporter tous les fichiers JSON de `Game/Data/Animations` vers `Game/EditorCache/AnimationMp4`. Cela requiert une Toolchain recompilée avec Pillow et un binaire FFmpeg autonome prenant en charge `libx264` et AAC ; voir [installation et options de l’outil](https://github.com/JasonLeon01/Ludork/blob/main/tools/README.md#animation-mp4-export).

Pour exporter une seule animation du projet local Tour magique :

```bat
.tools\Toolchain\ludork-toolchain.exe assets animation-mp4 .GameTemplatesLocal/MOTA --input .GameTemplatesLocal/MOTA/Data/Animations/watershot.json --output .GameTemplatesLocal/MOTA/EditorCache/watershot.mp4
```

| Option | Effet |
|---|---|
| `--input`, `--output` | Cible un seul fichier JSON ou un répertoire (les répertoires sont parcourus récursivement et la structure des sous-répertoires est préservée). |
| `--size 512x512` | Fixe un canevas de dimensions paires et recadre le contenu débordant sans le redimensionner (par défaut, le canevas s’ajuste automatiquement à toutes les images échantillonnées autour de l’origine de l’animation). |
| `--background "#202020"` | Définit une couleur d’arrière-plan opaque (noir par défaut). |
| `--mute` | Omet l’audio sans raccourcir la chronologie. |
| `--overwrite` | Remplace les fichiers de sortie existants uniquement après la réussite de l’export. |

Les exports préservent la fréquence d’images, l’ordre des pistes, l’interpolation de position, rotation et échelle, les miroirs horizontaux ainsi que le minutage et le rognage des sons. Chaque clip est lu une seule fois jusqu’au dernier segment d’image ou de son (arrondi aux images entières supérieures ; seul l’arrière-plan reste visible après la fin des pistes visuelles). Les marqueurs temporels ne sont pas encodés comme événements vidéo, et les entrées doivent être des JSON sources enregistrés avec des ressources détachées, et non des caches compressés ou des archives `.ldpak`.

## Courbes

Choisissez **Jeu → Nouvelle courbe** pour créer une courbe sous `Data/Curves`. Chaque courbe définit un nom, une valeur par défaut, un comportement pré-infini et post-infini, et des clés ordonnées (temps, valeur, interpolation et tangentes d’arrivée et de départ).

Ajoutez, déplacez et supprimez des clés dans l’éditeur de courbe en gardant les temps des clés ordonnés ; évitez les horodatages en double, sauf si l’interpolation choisie prend explicitement en charge les discontinuités.

![Éditeur de courbe montrant les clés ordonnées et l’interpolation](../../../images/editor/curve.webp)

## Référencement des données

Des sélecteurs pilotés par les métadonnées référencent les clés d’animation et de courbe depuis les Blueprints et les données générales. Comme renommer un fichier JSON change sa clé logique dérivée du chemin, inspectez l’arbre de références avant tout renommage.