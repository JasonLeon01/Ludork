# Particules communes

Créez des effets de particules simulés par le GPU à partir de pistes ordonnées sous `Data/Particles`. Attachez ces effets aux acteurs de la carte avec `EmitterComponent`, intégrez-les dans l’interface avec `Engine.EmitterView` ou jouez un cycle à une position fixe du monde avec [`GameMapBase:playParticleOnce`](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/GlobalCore/Carte et brouillard.md#gamemapbase>).

## Création et édition

Créez une ressource de particules via **Jeu → Nouvelle particule commune** ou l’explorateur de fichiers, et parcourez toutes les ressources sous `Data/Particles` dans **Base de données → Aperçu des particules communes** (`F6`). Faites un clic droit sur la liste des pistes pour ajouter une piste, ou faites un clic droit sur une piste précise pour la sélectionner et activer **Dupliquer la piste** et **Supprimer la piste** (les deux sont désactivées dans l’espace vide).

Dans un même `Emitter`, les couleurs des pistes sont dessinées par `sortOrder` croissant. À valeur égale, elles conservent l’ordre de la liste. Ce réglage ne permet ni de trier plusieurs émetteurs entre eux ni de glisser une piste entre deux acteurs. `beforeActor` place les couleurs avant ou après le propriétaire sans changer l’ordre des acteurs ou des calques. La [distorsion](#distorsion) agit sur la vue entière de la carte.

![Éditeur de particules communes montrant un effet résident en boucle](../../../images/editor/common-particle-editor.webp)

*Liste des pistes à gauche, aperçu et courbe de durée de vie au centre, propriétés de la piste à droite.*

Toute valeur non vide de `texture` ou de `distortion.texture` doit être un chemin canonique `/Game/Assets/...` portant une extension `.png`, `.jpg`, `.jpeg`, `.bmp` ou `.gif` (sans sensibilité à la casse). **Rectangle de texture** permet de découper la texture visible. La miniature de **Texture** montre l’image entière ; cliquez dessus pour ouvrir l’original. Lorsque vous modifiez la position et les dimensions, une seconde miniature montre la zone recadrée avant sa division en images d’animation. Une largeur et une hauteur nulles sélectionnent toute l’image et masquent cette miniature. Un point d’exclamation signale un rectangle incorrect ou une image inaccessible.

Cliquez sur **Ajouter une étiquette temporelle** pour marquer l’instant courant de l’aperçu. Cliquez sur une étiquette au-dessus de la barre de progression pour mettre la lecture en pause et atteindre cet instant. Faites-la glisser pour la déplacer par pas de `1 / simulationRate` seconde. Pour la renommer, double-cliquez dessus ou sélectionnez-la et appuyez sur `F2`. Le menu contextuel permet de renommer ou de supprimer l’étiquette. La touche `Suppr` supprime aussi l’étiquette sélectionnée.

Voir [Aperçus de particules](<../PreviewHost/Aperçus UI, acteurs, particules et sous-titres.md#aperçus-de-particules>) pour la lecture, l’isolation des pistes et le défilement temporel. Les modifications suivent les [règles communes d’enregistrement et d’annulation](<Page d’accueil, espace de travail et raccourcis.md#édition-et-enregistrement>).

## Identité de la ressource et schéma

Enregistrez les définitions dans `Data/Particles/<key>.json` et référencez-les par une clé sans extension, à casse exacte, avec des séparateurs `/` (par exemple `Combat/Hit`). Les chemins de texture utilisent des chemins logiques canoniques `/Game/Assets/...`. Les définitions n’ont pas de champ de version.

Dans le JSON, `colourMin` et `colourMax` emploient des composantes RGBA de `0` à `255`. Les points de dégradé utilisent des multiplicateurs de `0` à `1`. Voir l’[API de configuration Emitter](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Temps, rendu et particules.md#emittertrack>) pour les types d’exécution correspondants.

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

Cet exemple nécessite `/Game/Assets/Particles/Glow.png` dans le projet (un sprite sans texture est transparent). Au niveau supérieur, `simulationRate` est un entier dans `1–240` (par défaut `60`) ; `seed` est un entier dans `0–16,777,215` (par défaut `1`) ; `tracks` est un tableau ordonné aux valeurs `name` uniques. Une graine fixe produit des résultats reproductibles sur le même runtime et le même GPU, mais la simulation GPU en virgule flottante n’est pas garantie déterministe d’un appareil à l’autre.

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
| `randomStartFrame`, `frameLoop` | `false`, `true`. Les images se lisent de gauche à droite, puis de haut en bas. Sans boucle, la dernière image reste affichée. |
| `frameMode`, `frameBlend` | `"rate"`, `false`. Choisissez `"lifetime"` pour adapter la séquence à la durée de vie de chaque particule. Activez le fondu pour interpoler les images voisines. |
| `alignment` | `"free"` applique `rotation` et `angularVelocity`. `"velocityX"` ou `"velocityY"` aligne l’axe X ou Y du sprite sur le mouvement. |
| `stretchFactor`, `maxStretch` | `0`, `0`. Les deux valeurs sont positives ou nulles. Le facteur s’exprime en secondes et la limite en pixels logiques. |
| `space`, `scaleMode`, `sortOrder` | `"local"`, `"hierarchy"`, `0`. L’ordre de dessin est un entier signé propre à cet émetteur. |
| `blend` | `"alpha"` par défaut. Accepte aussi `"add"`, `"premultiplied"`, `"multiply"` et `"screen"`. |
| `forceFields` | `[]`. Huit champs par piste au maximum, dont deux champs de bruit au plus. |
| `offset`, `rotationOffset`, `scale` | `[0, 0]`, `0` degré, `[1, 1]` (transformation de la piste relative à l’hôte). |
| `colourMode`, `curves` | `"channels"`, `{}`. Les courbes et les dégradés suivent l’âge normalisé de chaque particule. |
| `colourParameter`, `sizeParameter`, `emissionParameter` | [Noms de paramètres](#paramètres-nommés) facultatifs, tous vides (`""`) par défaut. |
| `distortion` | [Distorsion](#distorsion) facultative, désactivée par défaut. |
| `subEmitter` | Omettez ce champ pour une lecture indépendante. Une [piste enfant](#pistes-enfants) réagit aux événements de sa piste source. |
| `ribbon` | Omettez ce champ pour les sprites. Choisissez [un arc ou une traînée](#rubans-et-traînées) pour dessiner une bande continue. |

- **Salves :** chaque entrée est `{ "time": 0, "count": 16, "cycles": 1, "interval": 0 }` avec `time` dans `[0, duration)`, `count` dans `0–1,000,000`, `cycles` dans `1–10,000` et `interval ≥ 0` seconde (strictement positif lorsque `cycles > 1`). Tous les nombres doivent être finis et les couples `[min, max]` ordonnés.

### Mouvement et fusion des sprites

Choisissez `velocityY` pour une étincelle ou une goutte de pluie verticale et `velocityX` pour un sprite horizontal. Les deux modes suivent le mouvement réel, y compris les oscillations et les changements de vitesse. Ils ignorent la rotation initiale et la vitesse angulaire, mais `curves.rotation` ajoute toujours un décalage en degrés. Une particule immobile garde sa dernière direction valide ou, à la naissance, sa direction d’émission. Les particules locales suivent la transformation actuelle de l’hôte. Celles en espace monde conservent la transformation de naissance, même si l’hôte tourne.

Après application des courbes de taille, l’alignement ajoute une longueur de `vitesse × stretchFactor` sur l’axe choisi sans élargir le sprite. À 150 px/s, le facteur `0.08` ajoute 12 px. Un `maxStretch` positif limite seulement cet allongement. Si l’étirement est actif avec `maxStretch = 0`, l’éditeur signale l’absence de limite.

En mode `rate`, `frameRate = 0` conserve l’image initiale. En mode `lifetime`, `frameRate` est ignoré. Avec un départ aléatoire, chaque particule parcourt les images restantes sans boucle ou un cycle complet en boucle. Pour une fumée qui se dissipe après un passage, désactivez `frameLoop`. En boucle, `frameBlend` assure le fondu de la dernière image vers la première. L’interpolation en couleurs prémultipliées évite les liserés sombres sur les bords transparents.

Utilisez `alpha` pour une image transparente ordinaire et `add` pour une lumière additive. Choisissez `premultiplied` pour un atlas prémultiplié ou une image qui combine lueur et occlusion. Ses composantes RVB intègrent déjà l’opacité et peuvent dépasser l’alpha, ce qui permet de conserver la lueur supplémentaire. `multiply` assombrit les pixels existants et préserve l’alpha de destination. `screen` les éclaircit. Ces deux modes agissent sur les éléments déjà dessinés dans la cible de rendu courante, par exemple les contrôles précédents du même Canvas.

### Rubans et traînées

Dans le menu contextuel de la liste des pistes, choisissez **Ajouter un ruban en arc** pour un coup de lame ou **Ajouter une traînée** pour le sillage d’un acteur en mouvement. **Type de rendu** permet aussi de convertir une piste indépendante ; revenir à **Sprite** supprime les réglages `ribbon` (utilisez **Annuler** pour les rétablir).

Chaque piste dessine une bande continue. Superposez plusieurs pistes pour ajouter une lueur ou élargir la zone de [distorsion](#distorsion), et placez les étincelles sur une piste de sprites distincte. Les rubans acceptent `delay`, `duration` et `loop` en mode émission, mais excluent le préchauffage, le mode résident ainsi que les rôles de parent ou d’enfant d’un sous-émetteur. Les débits de sprites, les salves et les champs de force sont sans effet sur eux.

| Champ de `ribbon` | Valeur par défaut et effet |
|---|---|
| `type` | `"arc"` par défaut, ou `"trail"` pour un hôte mobile. |
| `radius`, `startAngle`, `endAngle` | Arc uniquement. Rayon de `32` pixels logiques (strictement positif) ; angles de `-65` et `65` degrés (inversez-les pour changer le sens de la frappe). |
| `minDistance`, `maxInterval`, `breakDistance` | Traînée uniquement. Échantillonne tous les `2` pixels parcourus ou toutes les `0.05` s, et ouvre une nouvelle section au-delà de `128` pixels de saut. Les distances sont positives ou nulles (`0` désactive la coupure automatique) et l’intervalle est strictement positif. |
| `width`, `tailTime`, `maxPoints` | Largeur de `12` pixels logiques et durée de conservation de `0.12` s (strictement positives). Conserve jusqu’à `64` points (entier `2–4096`), en éliminant les plus anciens en premier. |
| `softness`, `innerColour`, `outerColour` | Adoucit `0.2` de la demi-largeur de chaque côté (`0–0.5`). Les deux teintes de bord sont blanches par défaut, en RGBA `[255, 255, 255, 255]`. |
| `uvMode`, `repeatLength` | `"stretch"` étire l’image sur chaque section visible ; `"repeat"` la répète tous les `32` pixels logiques (longueur strictement positive). Sans texture, la bande s’affiche avec ses couleurs et ses bords adoucis. |
| `distortionWidth` | Multiplicateur de largeur strictement positif appliqué uniquement à la passe de distorsion (`1` par défaut). |

**Synchroniser l’impact.** À mi-chemin entre `startAngle` et `endAngle`, l’arc traverse l’origine de la piste ; cet angle médian définit la direction de frappe et le centre du cercle se situe un rayon en retrait. Ajustez l’orientation avec `rotationOffset` et le point d’impact avec `offset`. `curves.progress` convertit le temps écoulé du cycle divisé par `duration` en progression de `0` à `1` (linéaire par défaut) : pour frapper à 1/15 s dans un mouvement de 0,2 s, placez la progression à `0.5` au temps normalisé `1/3`. L’arc suit une courbe précalculée de 256 échantillons — préservant les inversions de sens et les paliers même au sein d’un seul pas de simulation — et subdivise chaque segment à au plus 5° (rotation de l’hôte comprise) dans la limite de `maxPoints`.

**Tracer un sillage.** Une traînée enregistre l’origine transformée de la piste dans l’espace monde (ou dans le repère du Canvas pour l’interface) et interpole le mouvement de l’hôte entre les pas de simulation. `breakDistance` mesure le déplacement de l’origine échantillonnée, décalage `offset` compris ; avec `scaleMode = "local"`, l’échelle de l’hôte est retirée avant d’appliquer le décalage. Masquer ou rattacher l’hôte coupe le tracé, et un script peut aussi ouvrir une nouvelle section avant un saut via `emitter:breakTrail("Wake")` pendant que les sections précédentes s’estompent indépendamment.

**Reprendre après une pause.** Au premier pas de simulation après `resume()`, une traînée ouvre une nouvelle section si son origine échantillonnée s’est déplacée pendant la pause, et un arc en espace monde fait de même si la transformation de son hôte a changé. Les anciennes sections s’estompent naturellement ; en l’absence de changement le tracé se poursuit, et les arcs locaux suivent simplement l’hôte.

**Affiner la pointe.** `curves.width` (`1` par défaut), la couleur et `curves.distortion` s’évaluent selon l’âge de chaque point divisé par `tailTime` — réduisez la largeur et l’alpha vers zéro à l’âge `1` pour une fin nette. Les modes de couleur aléatoires partagent une même fraction par section continue, `colourParameter` teinte la bande et `sizeParameter` multiplie la largeur (ainsi que le rayon sur les arcs). À la fin d’une frappe sans boucle ou après `stop(false)`, l’échantillonnage cesse pendant que les points existants s’estompent ; `stop(true)` et le remplacement de la configuration effacent immédiatement l’historique.

Lorsque `followRotation` est activé, la distorsion directionnelle suit la tangente du ruban et la distorsion radiale repousse le fond vers les deux bords, tandis que le bruit et les cartes de déplacement suivent la bande. Dans le modèle Tour magique, `SwordSlash` règle `distortionWidth = 1.8` sur sa piste `Refraction` afin de déformer une bande pouvant atteindre 21,6 pixels autour d’une lame de 12 pixels.

### Pistes sonores

Choisissez **Ajouter une piste sonore**, puis **Ajouter un son au curseur** pour sélectionner les fichiers audio du projet. Modifiez l’instant de déclenchement ou remplacez le fichier directement sur la ligne (qui affiche la durée de l’extrait), faites un clic droit pour réordonner, dupliquer ou supprimer l’événement, ou cliquez sur **Aller à** pour mettre la lecture en pause à cet instant.

Le tableau facultatif `soundTracks` se place à la racine aux côtés de `tracks`, avec des noms non vides uniques dans l’ensemble des deux listes et `enabled` à `true` par défaut. Toute piste sonore active contenant des événements exige au moins une piste visuelle indépendante active (sprites, arc ou traînée ; une piste limitée à la distorsion compte, une piste enfant non). Une ressource vide, une piste sonore vide ou une configuration dont toutes les pistes sont désactivées restent valides. L’exemple ci-dessous utilise un extrait du modèle Tour magique :

```json
{
  "type": "particle",
  "name": "SlashCue",
  "tracks": [
    {
      "name": "Swing",
      "duration": 0.2,
      "loop": false,
      "ribbon": { "type": "arc" },
      "curves": {
        "progress": {
          "keys": [
            { "time": 0, "value": 0 },
            { "time": 0.33333333, "value": 0.5 },
            { "time": 1, "value": 1 }
          ]
        }
      }
    }
  ],
  "soundTracks": [
    {
      "name": "SlashSound",
      "events": [
        { "time": 0, "asset": "/Game/Assets/Sounds/SwordSlash.wav" }
      ]
    }
  ]
}
```

Chaque événement définit un `time` en secondes positif ou nul depuis le démarrage de l’émetteur (`0` par défaut) et un chemin audio `asset` du projet. `loopPeriod` vaut `0` par défaut pour un seul passage par démarrage ; une période répétitive doit atteindre au moins `0.001` s et dépasser strictement tous les instants des événements. `playParticleOnce` joue toujours un seul passage.

À chaque mise à jour d’un émetteur, le jeu et l’aperçu conservent jusqu’à 16 déclenchements sonores toutes pistes et répétitions confondues. Au-delà de 16, seule la dernière occurrence de chaque événement de chaque piste est retenue (des événements distincts pointant vers le même fichier restent séparés) ; s’il en reste plus de 16, les 16 plus récents l’emportent, les premières entrées gagnant en cas d’égalité. Les extraits sélectionnés jouent par ordre chronologique, puis selon l’ordre des pistes et des événements en cas d’égalité ; les déclenchements écartés ne sont jamais rejoués et la période de boucle reste inchangée.

`setSpeed` adapte les instants de déclenchement sans modifier la hauteur du son, et les multiplicateurs d’émission n’affectent pas le nombre de lectures. La pause, le masquage de l’hôte, le préchauffage et l’arrêt progressif suspendent les nouveaux déclenchements, et la reprise ne rejoue aucun événement passé. Les déclenchements cessent dès la fin de la lecture visuelle, tandis que les extraits déjà lancés se terminent naturellement sans retarder le combat. Sur la carte, les effets d’acteurs et à lecture unique jouent de façon spatialisée à la position courante de l’émetteur, alors que les sons d’interface ne sont pas spatialisés ; tous respectent les réglages audio du jeu.

### Distorsion

Pour créer une onde de choc, activez **Distorsion de l’écran** sur une piste, choisissez `radial` et cochez **Distorsion seule**. Faites grandir l’anneau avec des clés identiques sur `curves.sizeX` et `curves.sizeY`, et atténuez son intensité séparément via `curves.distortion` — c’est la technique utilisée par la piste `Shockwave` de l’effet `Sparks` dans le modèle Tour magique.

| Champ de `distortion` | Valeur par défaut et effet |
|---|---|
| `enabled`, `distortionOnly` | Tous deux à `false`. Activée, la piste peut déformer la carte tout en dessinant son sprite ou son ruban ; réglez `distortionOnly` à `true` pour masquer la passe de couleur visible. |
| `type` | `"directional"` (par défaut) décale les pixels sur l’axe X avec des bords adoucis ; `"radial"` produit un anneau ; `"noise"` anime des ondulations ; `"texture"` lit une carte de déplacement. |
| `strength`, `axisScale` | `4` pixels logiques et `[1, 1]`. Avant rotation, X positif décale vers la droite et Y positif vers le bas ; en mode radial, une intensité positive repousse les pixels vers l’extérieur et une valeur négative inverse le déplacement. `axisScale` multiplie séparément les composantes X et Y. |
| `followRotation` | `true`. Aligne la direction du déplacement sur l’orientation du sprite (alignement sur la vitesse compris) ou sur la tangente du ruban. |
| `noiseScale`, `noiseSpeed` | `2` (fréquence spatiale, strictement positive) et `1` (vitesse d’évolution en temps de simulation). |
| `texture` | `""`. Obligatoire pour une distorsion `"texture"` active, avec une image distincte sous `/Game/Assets/...` ; les autres modes fonctionnent même sans texture visible. |

Dans une carte de déplacement, le rouge et le vert codent les décalages horizontal et vertical (`128` correspond à un décalage nul) et l’alpha pondère l’effet. Sur une piste de sprites, l’image entière est découpée selon la grille du sprite et partage l’indice et le mélange d’images courants ; le recadrage `textureRect` du sprite visible ne s’applique pas à la carte de déplacement.

La courbe scalaire `curves.distortion` vaut `1` par défaut selon l’âge normalisé de la particule et accepte une courbe intégrée ou une clé sans extension sous `Data/Curves`. Dès qu’une piste possède un objet `distortion`, `curves.distortion` est résolue et validée même si `enabled` vaut `false` ; seule l’activation déclenche le précalcul de la courbe et, en mode `texture`, le chargement de la carte de déplacement.

L’opacité de la particule et celle de l’hôte modulent aussi l’intensité, et les décalages des pistes superposées s’additionnent sur la vue de la carte jusqu’à 32 pixels logiques par direction. La distorsion agit sur la carte, les acteurs, les couleurs des particules qui leur sont attachées, le brouillard et la météo ; les couleurs des effets à lecture unique, les nombres de dégâts et l’interface sont dessinés ensuite et restent nets. `EmitterView` ignore la distorsion, si bien qu’une piste `distortionOnly` est invisible dans l’interface.

### Couleur au cours de la vie

`curves` accepte des [courbes](<Animations et courbes.md>) intégrées ou des clés sans extension sous `Data/Curves`. Les données scalaires `curve` et les données à quatre composantes `vector4Curve` utilisent `defaultValue`, `preInfinity`, `postInfinity` et `keys`. Chaque clé comporte `time`, `value`, `interpolation`, `arriveTangent` et `leaveTangent`. Les temps vont de `0` à `1`. Le GPU utilise 256 échantillons par canal, d’où une approximation de la courbe source. `speed`, `sizeX` et `sizeY` multiplient les valeurs initiales (par défaut `1`). `rotation` ajoute des degrés (par défaut `0`).

Le sélecteur de couleur règle `colourMode`. Un changement de mode conserve les données des trois modes dans la ressource enregistrée. La recherche de références inclut les réglages inactifs. L’aperçu et le moteur ne résolvent et n’échantillonnent que les données de couleur du mode actif.

| Mode | Entrées dans `curves` |
|---|---|
| Courbes par canal `channels` | `red`, `green`, `blue` et `alpha` sont des multiplicateurs scalaires valant `1` par défaut. Activer deux courbes pour le canal choisi copie la première dans `redMax`, `greenMax`, `blueMax` ou `alphaMax`. Revenir à une seule courbe supprime la seconde entrée. Cette opération est annulable. |
| Dégradé `gradient` | `gradient` est une `vector4Curve` de valeurs RGBA. Ajoutez, déplacez ou supprimez des points de couleur et modifiez leur temps et leur couleur. |
| Entre deux dégradés aléatoirement `randomGradient` | `gradientMin` et `gradientMax` définissent deux dégradés `vector4Curve` indépendants. |

Chaque particule tire une fraction aléatoire à sa naissance et la garde toute sa vie. À chaque instant, cette même fraction interpole les deux dégradés ou les deux courbes de chaque canal dédoublé. Un canal sans seconde courbe utilise uniquement la première. Pour faire varier seulement l’opacité, associez `alphaMax` à `alpha` et gardez une seule courbe par canal RVB. Le résultat RGBA multiplie la couleur de naissance et la teinte de l’hôte.

### Champs de force et résistance

La liste `forceFields` permet d’ajouter, de dupliquer, de désactiver ou de supprimer des champs. Chaque entrée possède un `type` (par défaut `"attraction"`) et un indicateur `enabled` (par défaut `true`). Les entrées désactivées comptent dans la limite de huit champs par piste, dont deux au maximum pour `noise` et `curl` réunis. Chaque champ de bruit actif entraîne des calculs sur le GPU pour chaque particule à chaque pas.

| `type` | Réglages et valeurs par défaut |
|---|---|
| `attraction`, `vortex` | `centre = [0, 0]`, `strength = 0` px/s², `radius = 0` px (portée illimitée), `falloff = 1`. Une intensité négative repousse ou inverse la rotation. Le rayon et l’exposant d’atténuation sont positifs ou nuls. Avec un exposant nul, l’intensité reste constante dans le rayon. |
| `noise`, `curl` | `strength = 0` px/s², `noiseScale = 64` px (strictement positif), `noiseSpeed = 1`. `noise` perturbe le mouvement de façon continue. `curl` produit des tourbillons. Tous deux suivent le temps de simulation. |
| `sine` | `direction = 0` et `phase = 0` en degrés, `amplitude = 0` px et `frequency = 1` Hz (positives ou nulles), `randomPhase = false`. Le mouvement oscille dans les limites de l’amplitude choisie. |

Pour l’attraction et le tourbillon, `targetSpace = "emitter"` définit un centre local. En simulation monde, chaque particule conserve son repère de naissance. Choisissez `"world"` pour viser un point commun en pixels de la carte ou en coordonnées logiques du Canvas parent. Une piste locale convertit le point par la transformation inverse courante et ignore ce champ si elle n’est pas inversible. Pour suivre un point mobile, renseignez `targetParameter` (par défaut `""`) et mettez à jour la [cible nommée](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Temps, rendu et particules.md#emitterforcefield>) par script.

`curves.drag` ajoute une résistance à l’amortissement constant `damping`. Tous deux valent `0` par seconde par défaut. La courbe utilise `t = age / lifetime`, calculé pour chaque particule indépendamment du temps de la piste. Pour un pas de `dt` secondes, la vitesse est multipliée par `exp(-(damping + max(0, drag(t))) * dt)`.

### Paramètres nommés

Saisissez directement un nom sur une piste ou un champ de force pour lui associer un paramètre. Chaque `Emitter` possède ses propres noms, sensibles à la casse. Une chaîne vide laisse le réglage sans liaison. Un même nom impose un même type. Par exemple, attribuez `Intensity` à la taille et à l’émission pour les piloter avec un seul nombre.

| Liaison | Valeur par défaut | Effet |
|---|---|---|
| `colourParameter` | `sf.Color` blanc | Multiplie la couleur de la particule et la teinte de l’hôte, y compris l’alpha. |
| `sizeParameter` | `1` | Multiplie les deux dimensions du sprite, son allongement et la limite de cet allongement. Avec `maxStretch = 12` et un multiplicateur de `2`, la limite passe à 24 pixels logiques. Une limite de `0` reste illimitée. |
| `emissionParameter` | `1` | Multiplie les quantités émises automatiquement selon le temps ou la distance et les salves programmées des pistes d’émission indépendantes. Sur une piste enfant ou résidente, ce champ ne crée aucune liaison, même si le JSON le conserve. |
| `targetParameter` | `centre` de chaque champ | Fournit un `sf.Vector2f` dans le repère cible du champ d’attraction ou du tourbillon. |
| `distortion.strengthParameter` (`""`) | `1` | Lie un multiplicateur d’intensité positif ou nul lorsque la distorsion est activée. `0` annule le déplacement des pixels sans arrêter les particules. |

La couleur et la taille s’appliquent aussi aux particules déjà visibles sans modifier leur trajectoire. Les multiplicateurs doivent être finis, positifs ou nuls. Si une piste sans boucle ne comporte qu’une seule salve de quantité positive pendant sa durée, un multiplicateur positif arrondit la quantité à l’entier le plus proche (les demis à l’entier supérieur), avec un minimum d’une particule. Pour les pistes en boucle ou comportant plusieurs salves, les fractions des salves se cumulent séparément de celles de l’émission continue. Une émission à `0` saute les naissances automatiques sans rattrapage. Ce réglage laisse inchangés les appels manuels à `emit`, le nombre de particules résidentes, le nombre d’enfants par événement et la vitesse de lecture. Voir [Emitter](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Temps, rendu et particules.md#emitter>) pour le pilotage par script.

## Émission, espace et propriété

### Modes de cycle de vie

- **`emission` :** une piste indépendante combine l’émission temporelle, l’émission selon la distance parcourue par l’hôte, les salves et `emit(trackName, count)`. Avec `loop = true`, les cycles se répètent sur `duration` ; désactiver `loop` arrête l’émission automatique après `duration`, tandis que les particules vivantes terminent leur vie. Les emplacements GPU fonctionnent comme un tampon circulaire qui écrase les emplacements les plus anciens une fois `capacity` atteint — la capacité est un budget de simulation, pas une garantie de survie.
- **`resident` :** fait naître `count` particules après `delay`. Avec `loop = true`, chaque particule se recycle sur sa propre durée de vie sans nouvelle émission ; avec `loop = false`, l’ensemble initial expire une seule fois. L’émission temporelle/par distance, les salves et l’`emit` manuel ne s’appliquent pas. L’animation d’images de l’atlas fonctionne indépendamment du mode de la piste.
- **`prewarm` :** ne s’applique qu’aux pistes en boucle. Avant le début de la lecture, le GPU simule des cycles complets couvrant la durée de vie maximale des particules, l’hôte étant immobile, avec une limite de `120` pas fixes par image. Le temps de lecture public reste à `0` pendant le préchauffage ; un redémarrage rejoue le préchauffage.

### Pistes enfants

Pour laisser une braise à l’endroit où chaque étincelle s’éteint, créez une piste `emission`, activez `subEmitter` et sélectionnez la piste des étincelles. La ressource `Sparks` du modèle Tour magique utilise ce réglage.

```json
{ "subEmitter": { "sourceTrack": "Burst", "event": "death", "count": 1 } }
```

Le JSON exige le nom exact d’une autre piste dans `sourceTrack` et la valeur `"birth"` (naissance) ou `"death"` (mort) dans `event`. `count` vaut `1` par défaut et accepte les entiers de `1` à `8`. La source peut être une piste d’émission ou une piste résidente. Une piste enfant ne peut pas servir de source. Désactiver la source désactive ses enfants. Renommer la source dans l’éditeur met à jour les références des enfants. Confirmer la suppression d’une source supprime aussi les pistes enfants indiquées.

La naissance utilise la position après le premier pas de simulation, même lorsqu’une nouvelle particule remplace l’occupante d’un emplacement déjà pris. Une mort naturelle utilise la dernière position valide avant l’expiration. Le recyclage d’une particule résidente en boucle déclenche les deux événements. L’enfant hérite uniquement de la position et conserve son propre mouvement, sa couleur, sa durée de vie et son espace `local` ou `world`. Il suit le préchauffage de la source et ne permet ni émission indépendante, ni appel manuel à `emit`, ni préchauffage autonome. `stop(false)` arrête l’émission et le recyclage sur la piste source. Les particules encore en vie peuvent déclencher `death` à leur expiration et leurs enfants continuent jusqu’à la fin de leur vie. `stop(true)` supprime immédiatement toutes les particules sans déclencher `death`.

Chaque emplacement source réserve `count` emplacements enfants. La capacité enfant vaut `capacité source × count` et ne peut pas dépasser 1 000 000. Un nouveau déclenchement au même emplacement remplace les enfants précédents, même encore vivants. L’éditeur indique la capacité résultante et la mémoire d’état GPU sur la base de 192 octets par emplacement pour les deux tampons.

### Espace de coordonnées et échelle

- **`space` :** `local` transforme les particules vivantes avec l’hôte ; `world` laisse les particules nées à leurs coordonnées et transformation de naissance (coordonnées de carte pour les acteurs ; coordonnées logiques du Canvas parent pour `EmitterView`, indépendamment de la View de carte). L’échelle du Canvas s’applique une seule fois lors de la composition UI, et rattacher un `EmitterView` à un autre Canvas réinitialise ses particules.
- **`scaleMode` :** `hierarchy` applique l’échelle de l’hôte et de la piste à la forme d’émission, au mouvement et à la taille des particules ; `local` retire l’échelle de l’hôte et conserve celle de la piste ; `shape` n’applique l’échelle combinée qu’à la forme d’émission, en gardant la taille et le mouvement des particules non mis à l’échelle.

### Hôte propriétaire et règles de pause

Attachez les particules aux acteurs via le [composant Emitter](<Composants d’acteur/Emitter.md>) ou à l’UI via [Engine.EmitterView](<Contrôles UI de la palette.md#engineemitterview>) (où `ControlBase` et le parent gèrent la disposition/découpage et où `getEmitter()` renvoie l’objet de lecture). Voir [API Emitter, EmitterComponent et EmitterView](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Temps, rendu et particules.md#emitter>) pour les commandes de lecture et les statistiques.

Les particules se mettent automatiquement en pause lorsque leur acteur est invisible ou en veille, ou que leur contrôle UI est masqué ou démonté, et reprennent lorsqu’ils sont réaffichés (le déplacement de l’hôte alors qu’il est masqué n’émet aucune particule de distance ; les émetteurs mis en pause manuellement restent en pause). Détruire le propriétaire efface ses particules ; les particules vivantes sont exclues de la persistance de la carte.

## Exigences et portée

> **Important :** les particules communes nécessitent un GPU compatible (OpenGL ES 3 sur mobile). Les GPU non pris en charge déclenchent une erreur, sans solution de repli sur CPU.

Les collisions et les traînées propres à chaque particule d’une piste de sprites ne sont pas prises en charge.
