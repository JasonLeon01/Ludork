# Particules communes

Créez des effets de particules simulés par le GPU à partir de pistes ordonnées sous `Data/Particles`. Attachez ces effets aux acteurs de la carte avec `EmitterComponent`, intégrez-les dans l’interface avec `Engine.EmitterView` ou jouez un cycle à une position fixe du monde avec [`GameMapBase:playParticleOnce`](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/GlobalCore/Carte et brouillard.md#gamemapbase>).

## Création et édition

Créez une ressource de particules via **Jeu → Nouvelle particule commune** ou l’explorateur de fichiers, et parcourez toutes les ressources sous `Data/Particles` dans **Base de données → Aperçu des particules communes** (`F6`). L’ordre des pistes définit l’ordre de dessin au sein de l’émetteur. Faites un clic droit sur la liste des pistes pour ajouter une piste, ou faites un clic droit sur une piste précise pour la sélectionner et activer **Dupliquer la piste** et **Supprimer la piste** (les deux sont désactivées dans l’espace vide).

![Éditeur de particules communes montrant un effet résident en boucle](../../../images/editor/common-particle-editor.webp)

*Liste des pistes à gauche, aperçu et courbe de durée de vie au centre, propriétés de la piste à droite.*

Les textures acceptent PNG (`.png`) et JPEG (`.jpg`) ; **Rectangle de texture** permet de découper une sous-région. La miniature de **Texture** montre l’image entière. Cliquez dessus pour ouvrir l’original. Lorsque vous modifiez la position et les dimensions, une seconde miniature montre la zone recadrée avant sa division en images d’animation. Une largeur et une hauteur nulles sélectionnent toute l’image et masquent cette miniature. Un point d’exclamation signale un rectangle incorrect ou une image inaccessible.

Cliquez sur **Ajouter une étiquette temporelle** pour marquer l’instant courant de l’aperçu. Cliquez sur une étiquette au-dessus de la barre de progression pour mettre la lecture en pause et atteindre cet instant. Faites-la glisser pour la déplacer par pas de `1 / simulationRate` seconde. Pour la renommer, double-cliquez dessus ou sélectionnez-la et appuyez sur `F2`. Le menu contextuel permet de renommer ou de supprimer l’étiquette. La touche `Suppr` supprime aussi l’étiquette sélectionnée.

Voir [Aperçus de particules](<../PreviewHost/Aperçus UI, acteurs, particules et sous-titres.md#aperçus-de-particules>) pour la lecture, l’isolation des pistes et le défilement temporel. Les modifications suivent les [règles communes d’enregistrement et d’annulation](<Page d’accueil, espace de travail et raccourcis.md#édition-et-enregistrement>).

## Identité de la ressource et schéma

Enregistrez les définitions dans `Data/Particles/<key>.json` et référencez-les par une clé sans extension, à casse exacte, avec des séparateurs `/` (par exemple `Combat/Hit`). Les chemins de texture utilisent des chemins logiques canoniques `/Game/Assets/...`. Les définitions n’ont pas de champ de version.

Le schéma JSON ci-dessous utilise des composantes RGBA `0–255`. Voir l’[API de configuration Emitter](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Temps, rendu et particules.md#emittertrack>) pour les types d’exécution correspondants.

```json
{
  "type": "particle",
  "simulationRate": 60,
  "seed": 1,
  "timeTags": [{ "tag": "peak", "time": 0.2 }],
  "tracks": [
    {
      "name": "Glow",
      "mode": "resident",
      "capacity": 64,
      "count": 32,
      "loop": true,
      "shape": "disk",
      "radius": 24,
      "lifetime": [0.8, 1.6],
      "speed": [4, 12],
      "texture": "/Game/Assets/Particles/Glow.png",
      "blend": "add",
      "curves": {
        "alpha": {
          "keys": [
            { "time": 0, "value": 0 },
            { "time": 0.2, "value": 1 },
            { "time": 1, "value": 0 }
          ]
        }
      }
    }
  ]
}
```

Le tableau facultatif `timeTags` se place à la racine de la ressource et vaut `[]` par défaut. Chaque nom `tag` doit contenir au moins un caractère non blanc. Le champ `time` indique un nombre fini de secondes, positif ou nul, depuis le début de l’effet complet, indépendamment du délai de chaque piste. Plusieurs étiquettes peuvent porter le même nom. Elles sont classées par ordre chronologique et conservent leur ordre initial en cas d’égalité. Les scripts déterminent le rôle de chaque étiquette.

Cet exemple nécessite `/Game/Assets/Particles/Glow.png` dans le projet (une texture vide donne un rendu transparent). Au niveau supérieur, `simulationRate` est un entier dans `1–240` (par défaut `60`) ; `seed` est un entier dans `0–16,777,215` (par défaut `1`) ; `tracks` est un tableau ordonné aux valeurs `name` uniques. Une graine fixe produit des résultats reproductibles sur le même runtime et le même GPU, mais la simulation GPU en virgule flottante n’est pas garantie déterministe d’un appareil à l’autre.

| Champs de piste | Valeurs par défaut et règles |
|---|---|
| `name`, `enabled` | `"Track"`, `true`. Les noms de piste identifient les cibles de l’émission manuelle. |
| `mode` | `"emission"` ou `"resident"` (voir [Émission, espace et propriété](#émission-espace-et-propriété)). |
| `duration`, `delay`, `loop`, `prewarm` | `2`, `0`, `true`, `false` (secondes ; `duration > 0`, `delay ≥ 0`). |
| `capacity`, `count` | `1024`, `min(32, capacity)`. La capacité vaut `1–1,000,000` ; le `count` résident vaut `0–capacity`. |
| `rate`, `distanceRate`, `bursts` | `30`, `0`, `[]`. Particules par seconde, par pixel logique de déplacement de l’hôte, et salves programmées. |
| `shape`, `extent`, `radius`, `innerRadius` | `"point"`, `[32, 32]`, `16`, `8`. Formes : `point`, `line` (`extent.x`), `rectangle` (`extent`), `disk`, `ring` (`0 ≤ innerRadius ≤ radius`). |
| `direction`, `spread` | `-90`, `30` degrés (`direction ± spread` ; l’axe Y positif pointe vers le bas). |
| `lifetime`, `speed` | `[1, 2]` s (`> 0`), `[20, 40]` px logiques/s (`[min, max]`). |
| `sizeMin`, `sizeMax` | `[8, 8]`, `[16, 16]` px logiques (non négatifs par axe). |
| `rotation`, `angularVelocity` | `[0, 360]` degrés, `[0, 0]` degrés/s. |
| `colourMin`, `colourMax` | `[255, 255, 255, 255]` chacun (RGBA `0–255`). |
| `gravity`, `radialAcceleration`, `tangentialAcceleration`, `damping` | `[0, 0]`, `0`, `0`, `0` (px logiques/s² ; un `damping` non négatif applique une décroissance exponentielle de la vitesse). |
| `texture`, `textureRect` | `""`, `[0, 0, 0, 0]` (`[x, y, width, height]` ; une largeur et une hauteur à `0` sélectionnent l’image entière, sinon elles doivent être positives et dans les limites). |
| `columns`, `rows`, `frameCount`, `frameRate` | `1`, `1`, `1`, `0`. Grille `1–4096`, nombre `1–(columns × rows)`, images/s non négatif. |
| `randomStartFrame`, `frameLoop` | `false`, `true`. Les images défilent de gauche à droite, de haut en bas ; une fréquence d’images à `0` fige l’image initiale ; sans boucle, la dernière image est conservée. |
| `space`, `scaleMode`, `blend` | `"local"`, `"hierarchy"`, `"alpha"` (le mode de fusion accepte aussi `"add"`). |
| `offset`, `rotationOffset`, `scale` | `[0, 0]`, `0` degré, `[1, 1]` (transformation de la piste relative à l’hôte). |
| `curves` | Canaux de durée de vie facultatifs : `speed`, `sizeX`, `sizeY`, `rotation`, `red`, `green`, `blue`, `alpha`. |

- **Salves :** chaque entrée est `{ "time": 0, "count": 16, "cycles": 1, "interval": 0 }` avec `time` dans `[0, duration)`, `count` dans `0–1,000,000`, `cycles` dans `1–10,000` et `interval ≥ 0` seconde (strictement positif lorsque `cycles > 1`). Tous les nombres doivent être finis et les couples `[min, max]` ordonnés.
- **Courbes de durée de vie :** acceptent soit une [courbe](<Animations et courbes.md>) scalaire intégrée (`defaultValue`, `preInfinity`, `postInfinity`, `keys` avec `time`, `value`, `interpolation`, `arriveTangent`, `leaveTangent`), soit une clé `Data/Curves` sans extension, échantillonnée sur l’âge normalisé `[0, 1]`. Les courbes de vitesse, de taille et RGBA multiplient les valeurs de base (par défaut `1`) ; la rotation ajoute des degrés (par défaut `0`). Chaque canal est précalculé dans une table de correspondance GPU de `256` entrées, si bien que les courbes affichées approximent la courbe source.

## Émission, espace et propriété

### Modes de cycle de vie

- **`emission` :** combine l’émission temporelle, l’émission selon la distance parcourue par l’hôte, les salves et `emit(trackName, count)`. Avec `loop = true`, les cycles se répètent sur `duration` ; désactiver `loop` arrête l’émission automatique après `duration`, tandis que les particules vivantes terminent leur vie. Les emplacements GPU fonctionnent comme un tampon circulaire qui écrase les emplacements les plus anciens une fois `capacity` atteint — la capacité est un budget de simulation, pas une garantie de survie.
- **`resident` :** fait naître `count` particules après `delay`. Avec `loop = true`, chaque particule se recycle sur sa propre durée de vie sans nouvelle émission ; avec `loop = false`, l’ensemble initial expire une seule fois. L’émission temporelle/par distance, les salves et l’`emit` manuel ne s’appliquent pas. L’animation d’images de l’atlas fonctionne indépendamment du mode de la piste.
- **`prewarm` :** ne s’applique qu’aux pistes en boucle. Avant le début de la lecture, le GPU simule des cycles complets couvrant la durée de vie maximale des particules, l’hôte étant immobile, avec une limite de `120` pas fixes par image. Le temps de lecture public reste à `0` pendant le préchauffage ; un redémarrage rejoue le préchauffage.

### Espace de coordonnées et échelle

- **`space` :** `local` transforme les particules vivantes avec l’hôte ; `world` laisse les particules nées à leurs coordonnées et transformation de naissance (coordonnées de carte pour les acteurs ; coordonnées logiques du Canvas parent pour `EmitterView`, indépendamment de la View de carte). L’échelle du Canvas s’applique une seule fois lors de la composition UI, et rattacher un `EmitterView` à un autre Canvas réinitialise ses particules.
- **`scaleMode` :** `hierarchy` applique l’échelle de l’hôte et de la piste à la forme d’émission, au mouvement et à la taille des particules ; `local` retire l’échelle de l’hôte et conserve celle de la piste ; `shape` n’applique l’échelle combinée qu’à la forme d’émission, en gardant la taille et le mouvement des particules non mis à l’échelle.

### Hôte propriétaire et règles de pause

Attachez les particules aux acteurs via le [composant Emitter](<Composants d’acteur/Emitter.md>) ou à l’UI via [Engine.EmitterView](<Contrôles UI de la palette.md#engineemitterview>) (où `ControlBase` et le parent gèrent la disposition/découpage et où `getEmitter()` renvoie l’objet de lecture). Voir [API Emitter, EmitterComponent et EmitterView](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Temps, rendu et particules.md#emitter>) pour les commandes de lecture et les statistiques.

Les particules se mettent automatiquement en pause lorsque leur acteur est invisible ou en veille, ou que leur contrôle UI est masqué ou démonté, et reprennent lorsqu’ils sont réaffichés (le déplacement de l’hôte alors qu’il est masqué n’émet aucune particule de distance ; les émetteurs mis en pause manuellement restent en pause). Détruire le propriétaire efface ses particules ; les particules vivantes sont exclues de la persistance de la carte.

## Exigences et portée

> **Important :** les particules communes nécessitent un GPU compatible (OpenGL ES 3 sur mobile). Les GPU non pris en charge déclenchent une erreur, sans solution de repli sur CPU.

Les collisions, les traînées, le bruit et les sous-émetteurs sont hors du périmètre de ce système de particules.
