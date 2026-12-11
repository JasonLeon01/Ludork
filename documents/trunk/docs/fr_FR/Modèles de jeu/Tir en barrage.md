# Tir en barrage

Lors de la [création du projet](<../Premiers pas/Modèles de projet.md>), choisissez **Tir en barrage** (`STG`) pour partir de **Starfall**, un jeu de tir à défilement vertical. Chacun des deux niveaux, Nightfall et Daybreak, comporte deux vagues d’ennemis, un dialogue avec le boss, le combat puis un dernier échange. La caméra reste fixe pendant les combats. Quand la flèche apparaît, remontez pour atteindre la zone suivante. Vous pouvez esquiver dans toutes les directions à l’écran, mais la caméra ne revient jamais en arrière.

![Combat contre le boss de Daybreak avec tir à trois directions, anneau de projectiles et grands orbes persistants](../../../images/game-templates/starfall.webp)

## Déplacements et bonus

Utilisez les touches **WASD**, le stick gauche ou la croix directionnelle. Sur téléphone ou tablette, maintenez le doigt sur le personnage et faites-le glisser, ou utilisez le stick en bas à gauche. Par défaut, l’interface affiche un stick analogique. Si vous activez le **joystick virtuel** lors de l’empaquetage, le jeu utilise le stick à quatre directions du moteur. Avancez dans les dialogues avec Entrée, Espace, le bouton A de la manette, un clic ou une pression sur l’écran.

Le tir est automatique. Approchez-vous à moins de 96 pixels logiques d’un bonus doré pour l’attirer. Twin tire sur deux lignes parallèles et Spread dans trois directions. Chaque bonus remplace le tir en cours pendant 60 secondes de jeu, puis le tir simple reprend. Le décompte s’interrompt pendant les dialogues et dans la fenêtre de sauvegarde et de chargement.

Chaque niveau commence avec six vies. Toucher un ennemi ou un projectile hostile coûte une vie et déclenche 1,6 seconde d’invulnérabilité. Les grands orbes roses restent dangereux après leur arrêt. Le passage de Nightfall à Daybreak conserve le score et le temps de bonus restant. Après la victoire à Daybreak ou la perte de la dernière vie, confirmez le résultat pour revenir au titre.

**F5** ouvre la sauvegarde et **L** le chargement. La sauvegarde mémorise le niveau en cours. Le chargement reprend à la première vague de cette carte avec toutes les vies, un score nul et le tir simple.

## Modifier un niveau

Ouvrez `Scripts/Source/Configs/Stages.lua`. Chaque clé de `maps` est un chemin relatif à `Data/Maps`, extension `.json` comprise. Le tableau `waves` énumère les formations du bas de la carte vers le haut. Chaque formation occupe un écran de 640 × 480 pixels, soit 20 × 15 cases de 32 pixels. Ajoutez 15 lignes à la carte pour chaque vague supplémentaire. Les deux cartes fournies mesurent 20 × 45 cases. Les tuiles infranchissables bloquent le personnage et les tirs sur toute leur surface. Dégagez le point de départ et le passage vers l’écran suivant.

Une formation contient un ou plusieurs ennemis. Les coordonnées indiquent le centre de chacun en pixels logiques depuis le coin supérieur gauche de cet écran. L’axe Y est orienté vers le bas. Pour ajouter un éclaireur qui laisse un bonus Twin, insérez cette entrée dans une formation ordinaire.

```lua
{ enemy = Enemy.Scout, x = 320, y = 116, drop = twin },
```

Omettez `drop` pour ne laisser aucun bonus. Pour chaque arme, `lanes` énumère les décalages horizontaux des points de tir en pixels et les angles en degrés par rapport à la verticale ascendante. Un angle positif dévie le tir vers la droite. Dans le même fichier, `powerSeconds` et `lives` règlent la durée des bonus et le nombre initial de vies.

La dernière formation doit contenir exactement un ennemi, le boss. Son arrivée lance `intro` et sa défaite lance `outro`. Chaque réplique utilise les clés `speaker` et `text` de `Data/Locale/Locale.xlsx`. Donnez à `nextMap` la clé de la carte suivante ou omettez ce champ pour terminer la partie.

## Réutiliser les ennemis et les salves

Modifiez les deux tables de [données générales](<../Guide de l’éditeur/Données générales et configuration des textes.md>), puis lancez **Exporter** pour régénérer les clés utilisées en Lua et le code de l’interface.

| Table | Champs |
|---|---|
| `Enemy` | `sheet` et `row` sélectionnent une ligne de deux images de 32 × 32 pixels, la première ligne portant le numéro 0. `scale` redimensionne le sprite et le cercle de collision. `hp` indique le nombre de coups nécessaires, `points` le score obtenu et `sway` l’amplitude du déplacement horizontal en pixels de chaque côté du point d’apparition. Les salves de `volleys` se déclenchent indépendamment. |
| `Volley` | `texture` et `radius` définissent l’image et le rayon de collision. Toutes les `interval` secondes, l’ennemi tire `count` projectiles à `speed` pixels par seconde, espacés de `gap` degrés. Si `aim` est actif, la salve vise le joueur. Sinon, elle est orientée vers le bas. Chaque salve ajoute `turn` degrés de rotation à la suivante. |

Pour former un anneau, divisez 360 par `count` et affectez le résultat à `gap`. Si `travel` vaut zéro, les projectiles se déplacent jusqu’à une collision ou leur sortie de l’écran. Une valeur positive les arrête après le nombre de secondes indiqué. Ils restent alors sur place pendant `hold` secondes. Par exemple, `Trap` se déplace pendant 1,25 seconde et reste 3,2 secondes sur place. Associez cette salve à `Spiral` pour combiner les orbes stationnaires et les anneaux en rotation.

`Source.Scenes.SceneMap` étend la scène de carte commune. Dans `Scripts/Source/Stg`, `Flight.lua` gère les rencontres, `Movement.lua` traite les commandes et les collisions avec les tuiles, et `Projectiles.lua` utilise `Engine.ParticleSystem` pour les tirs, les bonus et les étincelles d’impact. Le Blueprint du joueur utilise l’effet de [particules communes](<../Guide de l’éditeur/Particules communes.md>) `Stardust` pour sa traînée. Modifiez les compteurs, la barre de vie du boss et les dialogues dans `Data/UI/Starfall.json`. Leur contrôleur est `Source.Scenes.SceneMap.HUD.Controller`.
