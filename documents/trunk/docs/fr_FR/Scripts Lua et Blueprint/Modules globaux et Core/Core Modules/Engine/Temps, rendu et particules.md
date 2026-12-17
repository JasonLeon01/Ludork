# Engine : Temps, rendu et particules

Cette page documente l’horloge d’images (`Clock`), les utilitaires d’états de rendu (`RenderStates`), les particules CPU de sprites et de texte (`Particle`, `ParticleInfo`, `ParticleBase`, `ParticleSystem`, `TextParticle`) et l’API de lecture et de configuration des particules GPU (`Emitter`, `EmitterConfiguration`, `EmitterTrack`, `EmitterRibbon`, `EmitterSoundTrack`, `EmitterSoundEvent`, `EmitterCurves`, `EmitterDistortion`, `EmitterForceField`, `EmitterSubEmitter`, `EmitterBurst`, `EmitterStatistics`, `EmitterComponent`, `EmitterView`).

Les tableaux de méthodes d’instance omettent le receveur implicite `self`, que les nœuds de Blueprint exposent comme première broche cible (le propriétaire du graphe par défaut lorsqu’elle n’est pas définie) ; les constructeurs et les méthodes statiques ne prennent pas de receveur.

## Clock

Horloge légère de temps écoulé renvoyant des secondes sous forme de `float`.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `v_reset` | — | `float` | — |
| `v_restart` | — | `float` | — |

## RenderStates

Enveloppe des états de rendu SFML.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `Default` | — | `Engine.RenderStates` | Statique. Pure. |

## Particle

**Hérite de :** `Engine.ParticleBase`

Particule de sprite CPU appartenant à un `Engine.ParticleSystem`.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `resourcePath` | `string` | — | — |
| `info` | `Engine.ParticleInfo` | — | — |

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `onTick` | `deltaTime: float` | — | — |
| `onLateTick` | `deltaTime: float` | — | — |
| `onFixedTick` | `fixedDelta: float` | — | — |
| `destroy` | — | — | — |

## ParticleInfo

Enregistrement de transformation et de teinte par particule, stocké dans `Particle.info`.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `position` | `sf.Vector2f` | — | — |
| `color` | `sf.Color` | — | — |
| `rotation` | `sf.Angle` | — | — |
| `scale` | `sf.Vector2f` | — | — |

## ParticleBase

Classe de base partagée par `Engine.Particle` et `Engine.TextParticle`.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `onTick` | `deltaTime: float` | — | — |
| `onLateTick` | `deltaTime: float` | — | — |
| `onFixedTick` | `fixedDelta: float` | — | — |
| `getCountTime` | — | `float` | — |
| `getParent` | — | `Engine.ParticleSystem` | — |

## ParticleSystem

Gère et regroupe en lots les instances CPU `Particle` et `TextParticle`.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `addParticle` | `particle: Engine.Particle` | — | — |
| `addText` | `text: Engine.TextParticle` | — | — |
| `clear` | — | — | — |
| `removeParticle` | `particle: Engine.Particle` | — | — |
| `removeText` | `text: Engine.TextParticle` | — | — |
| `removeParticleAt` | `resourcePath: string`, `index: int` | — | — |
| `addUpdateFlag` | `particle: Engine.Particle` | — | — |
| `updateParticlesInfo` | — | — | — |
| `onTick` | `deltaTime: float` | — | — |
| `onLateTick` | `deltaTime: float` | — | — |
| `onFixedTick` | `fixedDelta: float` | — | — |

Un système charge chaque texture de sprite à sa première utilisation et la réutilise lorsque d’autres particules emploient le même chemin, même après la suppression de la dernière particule utilisant cette texture.

`clear()` retire toutes les particules de sprites et de texte, détache les particules détenues et libère les caches de textures, de géométrie, d’UV et de mises à jour en attente ; le système accepte ensuite de nouvelles particules. Appeler `clear()` depuis un rappel de tick de particule est sûr (les particules détachées restantes de cet instantané de mise à jour sont ignorées).

Pour les particules UI, utilisez [Canvas.getParticleSystem](<Valeurs du runtime et contrôles fonctionnels.md#particules-cpu-dans-un-canvas>) (le Canvas pilote les mises à jour et le rendu, tandis que les systèmes autonomes exigent un hôte explicite). Les ressources de particules communes GPU et `EmitterView` utilisent le pipeline de lecture GPU distinct décrit ci-dessous.

## TextParticle

**Hérite de :** `Engine.ParticleBase`

Particule CPU de texte flottant construite avec `TextParticle.new(parent, moveFunction, countTime, text, config, logicalCoordinates = false)`. `moveFunction(deltaTime, countTime, particle)` reçoit la `Engine.TextParticle` et peut mettre à jour son texte ou sa transformation et la passer à `parent:removeText(particle)` même après le ramassage de l’enveloppe Lua d’origine par le ramasse-miettes, tant que le système de particules la détient.

### Fonctions et événements

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getConfig` | — | `Engine.PlainTextConfig` | Pure. |
| `setString` | `text: string` | — | — |
| `getString` | — | `string` | Pure. |
| `setColour` | `colour: sf.Color` | — | — |
| `getColour` | — | `sf.Color` | Pure. |
| `getLocalBounds` | — | `sf.FloatRect` | Pure. |
| `getGlobalBounds` | — | `sf.FloatRect` | Pure. |
| `draw` | `target: sf.RenderTarget`, `states: sf.RenderStates` | — | — |

## Emitter

`Engine.Emitter` pilote la lecture de particules GPU d’une ressource [Particule commune](<../../../../Guide de l’éditeur/Particules communes.md>), indépendamment de `ParticleSystem`. Les composants d’acteur et les vues UI détiennent les instances ; construire un `Emitter` seul ne l’attache pas à une scène.

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `new` | `resourceKey: string = ""` | `Engine.Emitter` | Statique. Clé facultative sans extension sous `Data/Particles` ; une clé non vide charge la ressource et démarre immédiatement. |
| `load` | `resourceKey: string` | — | Valide et remplace la ressource, efface l’état GPU précédent et redémarre. |
| `setConfiguration` | `configuration: Engine.EmitterConfiguration` | — | Lua/natif uniquement (`metadata = false`). Valide les pistes, les courbes et les étiquettes temporelles, précalcule les échantillons de courbe, remplace la configuration et redémarre la lecture. |
| `getConfiguration` | — | `Engine.EmitterConfiguration` | Lua/natif uniquement (`metadata = false`). Renvoie un instantané indépendant (`EmitterConfiguration` par valeur en C++, table de champs en Lua) ; appliquez les modifications via `setConfiguration`. |
| `getAllTimeTags` | — | `Engine.AnimationTimeTag[]` | Fonction pure. Renvoie une copie des étiquettes temporelles de l’effet, classées par ordre chronologique. Les étiquettes simultanées conservent leur ordre initial. |
| `play` | — | — | Démarre depuis le début à l’arrêt ou en pause ; laisse tourner une instance déjà en lecture. |
| `pause` | — | — | Met la simulation en pause en préservant les particules vivantes. |
| `resume` | — | — | Reprend la chronologie sans émettre de particules pour la distance parcourue pendant la pause. Le déplacement peut ouvrir une nouvelle section du [ruban en espace monde](<../../../../Guide de l’éditeur/Particules communes.md#rubans-et-traînées>). |
| `restart` | — | — | Efface l’état de lecture, remet le temps à `0` et rejoue le préchauffage configuré. |
| `stop` | `clear: bool = true` | — | Avec `true`, efface immédiatement toutes les particules et l’historique des rubans sans événement de mort. Avec `false`, arrête l’émission, le recyclage et la collecte de nouveaux points tout en laissant les particules existantes déclencher `death` à leur expiration et les rubans existants s’estomper. Les deux modes cessent de déclencher de nouveaux sons. |
| `emit` | `trackName: string`, `count: int` | — | Met en attente une émission manuelle positive ou nulle, limitée à la capacité de la piste, et lance la lecture. Une piste inconnue, résidente, enfant ou de type ruban déclenche une erreur. |
| `breakTrail` | `trackName: string` | — | Commence une section au point suivant et laisse les précédentes s’estomper. Un nom inconnu, une piste de sprites ou un arc provoque une erreur. |
| `setSpeed` | `speed: float` | — | Définit un multiplicateur de lecture fini dans `[0, 100]` (`0` fige l’avancement de la chronologie). |
| `getSpeed` | — | `float` | — |
| `setColour` | `colour: sf.Color` | — | Multiplie le RGBA rendu par `colour` (`EmitterView` fournit la couleur de présentation UI au dessin). |
| `setColourParameter` | `name: string`, `value: sf.Color` | — | Remplace la teinte portant ce nom. |
| `resetColourParameter` | `name: string` | — | Rétablit le blanc. |
| `setFloatParameter` | `name: string`, `value: float` | — | Remplace un multiplicateur de taille, de quantité émise automatiquement ou d’intensité de distorsion. |
| `resetFloatParameter` | `name: string` | — | Rétablit la valeur `1`. |
| `setVector2Parameter` | `name: string`, `value: sf.Vector2f` | — | Définit une [cible de champ de force](#emitterforcefield) pour le prochain pas de simulation. Les coordonnées doivent être finies. |
| `resetVector2Parameter` | `name: string` | — | Supprime la valeur de remplacement afin que chaque champ retrouve son propre `centre`. |
| `resetParameters` | — | — | Efface toutes les valeurs de remplacement de cet émetteur, vecteurs compris. |
| `getTime` | — | `float` | Renvoie les secondes simulées. |
| `isPlaying` | — | `bool` | Renvoie l’indicateur de lecture (un hôte masqué peut conserver `true` alors que l’ordonnancement de la scène est figé). |
| `getCapacity` | — | `int` | Renvoie la capacité totale des pistes de sprites actives, enfants compris. Les points des rubans ont un budget séparé. |
| `setProfiling` | `enabled: bool` | — | Lua/natif uniquement. Active ou désactive le chronométrage GPU asynchrone. |
| `getStatistics` | — | `Engine.EmitterStatistics` | Lua/natif uniquement. Renvoie un instantané de statistiques où les valeurs facultatives indisponibles valent `nil`, et non `0`. |

Pour modifier un champ scalaire de la configuration d’un émetteur actif en Lua, lisez un instantané, modifiez-le et réécrivez-le :

```lua
local configuration = emitter:getConfiguration()
configuration.seed = 42
emitter:setConfiguration(configuration)
```

Les [paramètres nommés](<../../../../Guide de l’éditeur/Particules communes.md#paramètres-nommés>) des pistes et des champs sont sensibles à la casse. Les méthodes de réglage et de réinitialisation par nom rejettent les noms inconnus et les types incompatibles. Les valeurs flottantes doivent être finies, positives ou nulles. Les mises à jour conservent le temps de lecture et les particules vivantes sans recalculer les courbes. Les valeurs de remplacement propres à l’instance persistent pendant la pause, la reprise et le redémarrage. `load` et `setConfiguration` les effacent.

- **API hôte native :** les hôtes C++ utilisent `tick(float deltaTime, std::vector<std::string>* sounds = nullptr, TrailMotion motion = nullptr)`, `draw(sf::RenderTarget&, sf::RenderStates = {}, const std::optional<std::string>& onlyTrack = std::nullopt)`, `setHostTransform(const sf::Transform&)`, `resetHostMotion()`, `shutdown() noexcept` et la méthode statique `collectGarbage() noexcept` (`deltaTime` doit être fini et non négatif). Passez un vecteur `sounds` à `tick` pour recueillir jusqu’à 16 chemins audio par émetteur et par appel dans [l’ordre de lecture](<../../../../Guide de l’éditeur/Particules communes.md#pistes-sonores>) (ou `nullptr` pour ignorer la collecte), ainsi qu’un rappel facultatif `TrailMotion` (`sf::Vector2f (*)(double)`) fournissant des positions d’aperçu selon le temps simulé en secondes. Pour les surcharges de paramètres, `setParameters(const ludork::runtime::graphics::EmitterParameters&)` accepte une table associant des noms à des valeurs `float`, `sf::Color` ou `sf::Vector2f`, les noms omis retrouvant leur valeur par défaut. `draw` peut limiter le rendu à une piste nommée tout en conservant la simulation.
- **Passe de distorsion :** pour une caméra native, appelez `ludork::runtime::graphics::GpuDistortionPass::begin(pixelSize, logicalSize)` une fois par vue, puis soumettez chaque émetteur via `drawDistortion(pass, view, opacity, onlyTrack)` (`opacity` vaut `1` par défaut et `onlyTrack` vaut `std::nullopt`) avant la composition. Appelez `finish(sceneTexture)` sur la texture de couleur terminée pour obtenir le shader de composition (un pointeur nul signifie l’absence de déplacement pour cette vue), ou `resolve(sceneTexture)` pour composer dans une cible interne lorsqu’un shader ultérieur ou une relecture CPU attend une texture.
- **Ordonnancement de scène :** `EmitterScheduler` appelle `beginFrame()`, `registerEmitter(shared_ptr<Emitter>, transform, bool spatial = true)` pour les hôtes actifs (références faibles, dédupliquées ; une nouvelle inscription réinitialise l’historique de distance) et `advance(deltaTime, SoundPlayer playSound = nullptr)` une fois par image de scène. `shutdown()` arrête les instances connues et collecte les ressources graphiques retirées avec un contexte actif. Les scripts du runtime doivent contrôler les émetteurs via le Component ou la View qui les détient plutôt que d’appeler leur tick deux fois.

## EmitterConfiguration

Enregistrement de configuration copiable (`metadata = false`, omis des métadonnées Blueprint). Le C++ passe la structure par valeur (`setConfiguration(const EmitterConfiguration&)` / `getConfiguration() const`) ; les getters Lua renvoient des tables de champs ordinaires, et `setConfiguration` accepte une valeur native ou une table Lua.

| Propriété | Type | Valeur par défaut | Description |
|---|---|---|---|
| `name` | `string` | `""` | Nom de configuration défini. |
| `simulationRate` | `int` | `60` | Cadence de simulation entière dans `1–240`. |
| `seed` | `int` | `1` | Graine entière du PRNG dans `0–16,777,215`. |
| `tracks` | `Engine.EmitterTrack[]` | `{}` | Pistes ordonnées aux noms uniques. |
| `soundTracks` | `Engine.EmitterSoundTrack[]` | `{}` | [Événements sonores](#emittersoundtrack) chronométrés depuis le début de la lecture. Les noms doivent être uniques dans les deux tableaux réunis. |
| `timeTags` | `Engine.AnimationTimeTag[]` | `{}` | [Étiquettes temporelles](<Données d’animation et graphismes.md#animationtimetag>) de l’effet complet. Chaque nom doit contenir au moins un caractère non blanc. Chaque instant doit être fini, positif ou nul. |

Le champ racine `type` (`"particle"`) existe uniquement dans la ressource JSON. Le chargement résout les clés de courbe et ne retient que le mode de couleur choisi. `getConfiguration()` renvoie des valeurs sans références de ressource ni paramètres de remplacement. L’ordre des pistes suit le tableau source, indépendamment de `sortOrder`.

## EmitterTrack

**Hérite de :** `Engine.EmitterTrackParameters`

Étend `Engine.EmitterTrackParameters` (`ludork::runtime::graphics::EmitterTrackParameters` en C++) avec `curves: Engine.EmitterCurves`. Le minutage, les forces, les paramètres de feuille de textures et les transformations conservent les noms, unités et limites documentés dans [Particules communes](<../../../../Guide de l’éditeur/Particules communes.md#identité-de-la-ressource-et-schéma>), avec les différences de représentation typée suivantes :

| JSON de ressource | Propriété typée |
|---|---|
| `mode: "emission"` / `"resident"` | `resident: false` / `true` |
| `space: "local"` / `"world"` | `world: false` / `true` |
| `blend` (`alpha`, `add`, `premultiplied`, `multiply`, `screen`) | `Engine.EmitterBlendMode` : `Alpha = 0`, `Add = 1`, `Premultiplied = 2`, `Multiply = 3`, `Screen = 4` |
| `alignment` (`free`, `velocityX`, `velocityY`) | `Engine.EmitterAlignment` : `Free = 0`, `VelocityX = 1`, `VelocityY = 2` |
| `frameMode` (`rate`, `lifetime`) | `Engine.EmitterFrameMode` : `Rate = 0`, `Lifetime = 1` |
| `colourMode` (`channels`, `gradient`, `randomGradient`) | `Engine.EmitterColourMode` : `Channels = 0`, `Gradient = 1`, `RandomGradient = 2` |
| `forceFields` | `Engine.EmitterForceField[]` |
| `distortion` | [Engine.EmitterDistortion](#emitterdistortion) facultatif. |
| `ribbon` | [Engine.EmitterRibbon](#emitterribbon) facultatif. |
| `subEmitter` | [Engine.EmitterSubEmitter](#emittersubemitter) facultatif. |
| `shape: "point"`, `"line"`, `"rectangle"`, `"disk"`, `"ring"` | `Engine.EmitterShape` : `Point = 0`, `Line = 1`, `Rectangle = 2`, `Disk = 3`, `Ring = 4` |
| `scaleMode: "hierarchy"`, `"local"`, `"shape"` | `Engine.EmitterScaleMode` : `Hierarchy = 0`, `Local = 1`, `Shape = 2` |
| `colourMin`, `colourMax` : quatre valeurs RGBA dans `[0, 255]` | Quatre flottants dans `[0, 1]` (chaque canal JSON divisé par `255`) ; les deux valent `{ 1, 1, 1, 1 }` par défaut. |
| Vecteurs à deux composantes et plages min/max | `sf.Vector2f` (le minimum de la plage est `x`, le maximum est `y`). |
| `textureRect: [x, y, width, height]` | `sf.IntRect` avec `position` et `size`. |
| Tableau `bursts` | `Engine.EmitterBurst[]` |
| Courbes intégrées ou clés de ressource de courbe | Valeurs résolues dans [Engine.EmitterCurves](#emittercurves). |

En Lua, utilisez les membres des énumérations natives, par exemple `Engine.EmitterBlendMode.Screen`, ou les modules générés comme `Enums.Engine.EmitterBlendMode`, `Enums.Engine.EmitterShape` et `Enums.Engine.EmitterScaleMode`. Chaque énumération prend son premier membre par défaut. Les autres valeurs typées par défaut incluent `resident = world = false` et `count = 32`.

Abaisser `capacity` sous `32` exige de définir explicitement un `count` valide ; le chargeur JSON applique par ailleurs à un `count` omis la valeur par défaut `min(32, capacity)`. La validation s’exécute lors de l’application de la configuration complète : les plages numériques doivent être finies et ordonnées, les couleurs normalisées et les entiers d’énumération valides.

## EmitterRibbon

Donnez à `track.ribbon` les [paramètres du ruban](<../../../../Guide de l’éditeur/Particules communes.md#rubans-et-traînées>). Utilisez `Engine.EmitterRibbonType` pour `type` (`Arc = 0`, `Trail = 1`) et `Engine.EmitterRibbonUvMode` pour `uvMode` (`Stretch = 0`, `Repeat = 1`). `innerColour` et `outerColour` prennent chacune quatre flottants dans `[0, 1]` et valent blanc par défaut. Omettez `ribbon` pour les sprites.

## EmitterSoundTrack

Chaque [piste sonore](<../../../../Guide de l’éditeur/Particules communes.md#pistes-sonores>) contient `name` (chaîne obligatoire), `enabled` (booléen, `true` par défaut), `loopPeriod` (secondes, `0` par défaut) et `events` (`Engine.EmitterSoundEvent[]`). Une piste active avec des événements exige une piste visuelle active sans `subEmitter`.

## EmitterSoundEvent

Donnez à `asset` le chemin d’un fichier audio du projet et à `time` un nombre de secondes positif ou nul (`0` par défaut). En cas de boucle, `time` doit être strictement inférieur à la période.

## EmitterCurves

Les [courbes de couleur et de durée de vie](<../../../../Guide de l’éditeur/Particules communes.md#couleur-au-cours-de-la-vie>) sont échantillonnées selon l’âge normalisé de chaque particule dans `[0, 1]`. En C++, les canaux scalaires utilisent `Curve::CurveData` et les dégradés `Vector4CurveData`.

- `speed`, `sizeX`, `sizeY`, `distortion`, `red`, `green`, `blue` et `alpha` sont des multiplicateurs `Engine.CurveData` valant `1` par défaut.
- `rotation` et `drag` sont des courbes `Engine.CurveData` qui ajoutent respectivement un angle en degrés et un amortissement par seconde (par défaut `0`).
- `redMax`, `greenMax`, `blueMax` et `alphaMax` sont des valeurs `Engine.CurveData` facultatives. Omettez le champ ou utilisez `nil` pour garder une seule courbe.
- `gradient`, `gradientMin` et `gradientMax` sont des courbes `Engine.Vector4CurveData` de multiplicateurs RGBA valant `{1, 1, 1, 1}` par défaut dans `EmitterCurves`.
- Les rubans utilisent `width` (`Engine.CurveData`, valeur par défaut `1`) en fonction de l’âge normalisé de chaque point. Les arcs utilisent aussi `progress` (`Engine.CurveData`, progression linéaire de `0` à `1` par défaut) en fonction du temps normalisé de la frappe.

## EmitterDistortion

`track.distortion` accepte les [réglages de distorsion](<../../../../Guide de l’éditeur/Particules communes.md#distorsion>). Omettez ce champ ou laissez `enabled` à `false` pour désactiver l’effet ; dès lors que le champ est présent, `curves.distortion` doit rester une valeur ou une référence valide (par défaut `1`). `axisScale` prend un `sf.Vector2f`, et `type` utilise `Engine.EmitterDistortionType` (`Directional = 0`, `Radial = 1`, `Noise = 2`, `Texture = 3`).

## EmitterForceField

Chaque entrée de `track.forceFields` suit les [réglages et limites des champs de force](<../../../../Guide de l’éditeur/Particules communes.md#champs-de-force-et-résistance>). `centre` est un `sf.Vector2f`. `type` utilise `Engine.EmitterForceFieldType` (`Attraction = 0`, `Vortex = 1`, `Noise = 2`, `Curl = 3`, `Sine = 4`). `targetSpace` utilise `Engine.EmitterTargetSpace` (`Emitter = 0`, `World = 1`).

Pour suivre le joueur, réglez `targetSpace` sur `world` et `targetParameter` sur `"Target"` pour un champ d’attraction ou un tourbillon. Dans la fonction de mise à jour, transmettez la position courante du joueur en pixels logiques de la carte.

```lua
local emitter = actor.emitterComp:getEmitter()
emitter:setVector2Parameter("Target", playerPosition)
```

Dans l’interface, obtenez l’émetteur avec `emitterView:getEmitter()` et utilisez les coordonnées logiques du Canvas parent. Tous les champs de cet émetteur employant le même nom partagent la même valeur.

## EmitterSubEmitter

Lorsque `subEmitter` vaut `nil`, la piste est indépendante. Pour une [piste enfant](<../../../../Guide de l’éditeur/Particules communes.md#pistes-enfants>), affectez à `sourceTrack` le nom de la source (`string`), à `event` la valeur `Engine.EmitterEvent.Birth` (`0`) ou `Engine.EmitterEvent.Death` (`1`) et à `count` le nombre d’enfants par événement (entier, `1` par défaut). `getCapacity()` inclut la capacité calculée des pistes enfants.

## EmitterBurst

Enregistrement de valeurs fixes définissant des émissions par salves programmées :

| Propriété | Type | Valeur par défaut | Description |
|---|---|---|---|
| `time` | `float` | `0` | Instant de la première salve en secondes, dans `[0, duration)`. |
| `count` | `int` | `0` | Particules par salve (`0–1,000,000`). |
| `cycles` | `int` | `1` | Nombre de cycles de salve (`1–10,000`). |
| `interval` | `float` | `0` | Secondes entre les cycles (doit être positif lorsque `cycles > 1`). |

## EmitterStatistics

Instantané renvoyé par `Emitter:getStatistics()` (`ludork::runtime::graphics::EmitterStatistics` par valeur en C++, table de champs ordinaire en Lua). Les champs de moteur de rendu, de comptage ou de chronométrage indisponibles restent `nil` plutôt que `""` ou `0`, et des interrogations répétées peuvent renvoyer le même échantillon terminé.

| Propriété | Type (C++ / Lua) | Description |
|---|---|---|
| `capacity` | `int` / `integer` | Capacité totale des pistes de sprites actives, enfants compris. |
| `ribbonPointCount`, `ribbonCapacity` | `int` / `integer` | Nombre de points conservés et somme des budgets `maxPoints` des rubans actifs. Les deux valeurs sont nulles en l’absence de rubans. |
| `time` | `double` / `number` | Toujours présent ; temps de lecture en secondes. |
| `renderer` | `std::optional<std::string>` / `string \| nil` | Identité du moteur de rendu lorsqu’elle est disponible. |
| `aliveCount` | `std::optional<std::int64_t>` / `integer \| nil` | Nombre différé de particules vivantes GPU, à `sampledTime`. |
| `sampledTime` | `std::optional<double>` / `number \| nil` | Temps de simulation de l’échantillon du nombre de particules vivantes. |
| `gpuSimulationMs`, `gpuDrawMs` | `std::optional<double>` / `number \| nil` | Derniers chronométrages GPU asynchrones disponibles, en millisecondes. |
| `simulationSample`, `drawSample` | `std::optional<std::int64_t>` / `integer \| nil` | ID des échantillons de chronométrage ; dédupliquez chaque canal et appariez les ID correspondants avant de sommer les temps de simulation et de dessin. |

## EmitterComponent

**Hérite de :** `Engine.Component`

Attaché à `Actor.emitterComp` pour lire un effet de particules GPU ancré à un acteur (n’accepte qu’un propriétaire `Actor` via le protocole standard d’attachement des composants). Pour la configuration dans l’éditeur, voir [Composant Emitter](<../../../../Guide de l’éditeur/Composants d’acteur/Emitter.md>).

| Propriété | Type | Valeur par défaut | Description |
|---|---|---|---|
| `resource` | `string` | `""` | `{ enum = "Enums.Particle", valueType = "string" }` ; clé sans extension sous `Data/Particles`, sélectionnée dans le catalogue du projet courant. Une valeur vide désactive l’effet. |
| `anchor` | `sf.Vector2f` | `[0.5, 0.5]` | Point normalisé dans les limites locales de l’acteur. |
| `offset` | `sf.Vector2f` | `[0, 0]` | Décalage local supplémentaire en pixels logiques. |
| `rotation` | `float` | `0` | Rotation locale en degrés. |
| `scale` | `sf.Vector2f` | `[1, 1]` | Échelle locale. |
| `beforeActor` | `bool` | `false` | Dessine les couleurs des particules juste avant l’acteur si `true`, juste après si `false`. Ce réglage ne limite pas la distorsion de la carte. |

Règles de propriété et de cycle de vie :

- `getEmitter()` renvoie son `Engine.Emitter` à la demande ; changer ou vider `resource` libère l’instance précédente. L’état des particules au runtime n’est pas sérialisé.
- Remplacer `actor.emitterComp` ou affecter `nil` efface immédiatement la lecture du composant précédent, même si l’acteur est en veille ou qu’une autre référence retient l’ancien composant ou émetteur. L’apparition normale sur la carte appelle `onAttach(actor)` ; les composants installés après l’apparition doivent aussi être attachés via le protocole des composants pour rejoindre la lecture de la scène.
- Le rendu de la carte conserve l’ordre normal de la liste d’acteurs et des calques. Les acteurs invisibles ou en veille figent la lecture sans changer son indicateur de pause ; la destruction, l’éviction de région, le remplacement de carte et l’arrêt de la scène effacent et libèrent la lecture. Le composant détient une référence faible vers l’acteur et ne possède que son instance de lecture.

## EmitterView

**Hérite de :** `Engine.ControlBase`

Contrôle UI visuel sans enfant pour lire un effet de particules GPU dans un `Canvas` ou une `ListView`, suivant la disposition Slot standard, l’ordre du parent et le découpage. L’interface dessine uniquement les couleurs. Les pistes de distorsion avec `distortionOnly` actif n’affichent ni sprite ni ruban. Les événements sonores se jouent sans spatialisation.

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `new` | `particle: string = ""`, `size: sf.Vector2f = sf.Vector2f.new(100, 100)`, `anchor: sf.Vector2f = sf.Vector2f.new(0.5, 0.5)`, `autoPlay: bool = true` | `Engine.EmitterView` | Statique. `size` définit les limites de disposition en pixels logiques UI ; `anchor` positionne l’émetteur à l’intérieur de celles-ci. |
| `getEmitter` | — | `Engine.Emitter` | Renvoie l’objet de lecture `Emitter` partagé. |
| `getParticle` | — | `string` | — |
| `setParticle` | `key: string` | — | Change la clé de ressource de particule et efface l’effet précédent. |
| `getSize` | — | `sf.Vector2f` | — |
| `setSize` | `size: sf.Vector2f` | — | — |
| `getAnchor` | — | `sf.Vector2f` | — |
| `setAnchor` | `anchor: sf.Vector2f` | — | — |
| `getAutoPlay` | — | `bool` | — |
| `setAutoPlay` | `value: bool` | — | Définit la politique de lecture automatique appliquée au chargement de la ressource ou au changement de Canvas ; ne démarre ni ne met en pause immédiatement. |
| `dispose` | — | — | Libère la lecture de manière idempotente et met fin à toute participation future. |

Son domaine de particules `world` est l’espace logique du Canvas parent (distinct de la View de carte), et la composition UI applique l’échelle globale une seule fois. Le déplacement vers un autre Canvas réinitialise l’effet ; masquer ou démonter fige et conserve les particules tout en préservant la pause manuelle à la restauration. Les Views UI générées exposent les nœuds de particules définis via des références typées (par exemple `view.sparkNode:getEmitter():pause()`).