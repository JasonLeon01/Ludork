# Tir en barrage

Lors de la [création d’un projet](<../Premiers pas/Modèles de projet.md>), choisissez **Tir en barrage** (`STG`) pour partir de **Starfall**, un jeu de tir à défilement vertical en deux niveaux. Chacun d’eux, Nightfall et Daybreak, enchaîne deux vagues d’ennemis suivies d’un combat de boss encadré par un dialogue d’introduction et un échange final. La caméra reste fixe pendant les combats ; une fois la vague éliminée et la flèche vers le haut affichée, remontez pour faire défiler l’écran vers la zone suivante. Vous pouvez esquiver librement dans la zone visible, mais la caméra ne revient jamais en arrière.

## Déplacements et bonus

Déplacez-vous avec **WASD**, le stick gauche ou la croix directionnelle d’une manette. Sur appareil tactile (mobile et navigateur tactile), maintenez le doigt sur le personnage pour le faire glisser ou utilisez le stick analogique en bas à gauche fourni par le HUD. Empaqueter le jeu avec [**Activer le joystick virtuel**](<../Guide de l’éditeur/Exécution, débogage et empaquetage.md#empaquetage>) masque le stick du HUD et active le [joystick à quatre directions de Ludork](<../Scripts Lua et Blueprint/Gameplay par défaut/Fenêtres, menus, entrées et contrôles.md#joystick-virtuel>) dans la scène de carte. Appuyez sur **Entrée**, **Espace** ou le bouton **A** de la manette — ou cliquez ou touchez l’écran — pour faire avancer les dialogues et confirmer l’écran de résultat.

Sur WebGL, la perte de focus arrête le déplacement du joueur tandis que le tir automatique, les ennemis et les projectiles continuent, si bien que vous pouvez perdre des vies dans un onglet en arrière-plan ; ouvrez la fenêtre de sauvegarde/chargement pour mettre le combat en pause avant de changer d’onglet.

Le tir est automatique. Approchez-vous à moins de 96 pixels logiques d’un bonus doré en chute libre pour l’attirer et obtenir soit deux tirs parallèles (`twin`), soit un éventail à trois directions (`fan`). Chaque bonus remplace l’arme en cours pendant 60 secondes de jeu actif avant le retour au tir simple. Le cadran à côté des cœurs indique le temps restant, son anneau doré rétrécissant à mesure que l’aiguille tourne dans le sens horaire ; le décompte s’interrompt pendant les dialogues et dans la fenêtre de sauvegarde/chargement, repart à chaque bonus et disparaît à l’expiration de l’effet.

Chaque niveau commence avec six cœurs pleins — un par vie — qui se vident à mesure que vous perdez des vies. Toucher un ennemi ou un projectile hostile coûte une vie et confère 1,6 seconde d’invulnérabilité. Contrairement aux projectiles ordinaires, les grands orbes roses restent actifs et dangereux même après leur arrêt. Terminer Nightfall conserve votre score, votre arme active et le temps de bonus restant dans Daybreak, tout en restaurant toutes vos vies. Perdre votre dernière vie — ou terminer Daybreak lorsque l’intégration serveur est désactivée — affiche l’écran de résultat ; confirmez pour revenir à l’écran de titre.

Lorsque le [classement en ligne](<Vue d’ensemble.md#classements-en-ligne>) est activé, le menu de l’écran de titre ajoute **Classement** juste après **Continuer**, et terminer le dernier niveau (Daybreak) ouvre la fenêtre de classement pour proposer d’envoyer votre score cumulé avant de revenir à l’écran de titre (le choix par défaut ignore l’envoi). Perdre votre dernière vie ne propose jamais d’envoyer de score.

**F5** ouvre la sauvegarde et **L** ouvre le chargement. Une sauvegarde sert de point de contrôle de niveau : le chargement relance la carte enregistrée dès sa première vague avec toutes les vies, un score nul et le tir simple.

## Modifier un niveau

Ouvrez `Scripts/Source/Configs/Stages.lua`. Chaque clé de `maps` est un chemin relatif à `Data/Maps`, extension `.json` comprise. Le tableau `waves` énumère les formations du bas de la carte vers le haut ; chaque formation occupe un écran de 640 × 480 pixels (20 × 15 cases de 32 pixels), si bien que la hauteur de la carte doit être exactement de 15 lignes par vague. Les deux cartes d’exemple comportent chacune trois formations et mesurent 20 × 45 cases. Les tuiles infranchissables agissent comme des obstacles solides qui bloquent le joueur ainsi que les projectiles alliés et ennemis sur toute leur surface ; laissez le point de départ et le passage vers l’écran suivant dégagés.

Pour les [instances de sprites](<../Scripts Lua et Blueprint/Modules globaux et Core/Core Modules/Engine/Types de gameplay.md#instancedspritecomponent>), le déplacement teste les cases couvertes par un carré de 14 × 14 pixels logiques centré sur le joueur. Par défaut, le Player a `collisionEnabled = false` et peut traverser les instances. Activez les collisions sur le Player et sur l’hôte pour bloquer le passage. Le premier choc déclenche `onInstanceCollision` et l’entrée dans une zone de chevauchement déclenche `onInstanceOverlap`. Tant que le contact persiste, l’événement ne se répète pas. Les projectiles conservent leurs propres règles de collision.

Si un rappel de contact téléporte le joueur, le pas en cours s’interrompt et la mise à jour suivante reprend à la nouvelle position. Si le joueur est masqué, détruit, remplacé ou retiré de la carte, les pas restants de ce joueur sont annulés. Aucun autre contact n’est signalé à l’ancienne position.

Chaque formation ordinaire contient une ou plusieurs apparitions, où `x` et `y` indiquent le centre de l’ennemi en pixels logiques depuis le coin supérieur gauche de cet écran (l’axe Y augmente vers le bas). Pour ajouter un `Scout` qui laisse tomber `twin`, insérez cette entrée :

```lua
{ enemy = Enemy.Scout, x = 320, y = 116, drop = twin },
```

Définissez `drop` sur `twin` ou `fan`, ou omettez ce champ pour ne laisser aucun bonus. La liste `lanes` de chaque arme définit des entrées `{ offset, angle }` donnant le décalage horizontal du canon en pixels et l’angle de tir en degrés par rapport à la verticale ascendante (les angles positifs dévient vers la droite) ; les armes bonus définissent également `bonus` avec la texture du bonus ramassable. Le même fichier exporte `powerSeconds` et `lives` pour régler la durée des bonus et le nombre initial de vies, et la rangée de cœurs ainsi que le cadran du HUD s’adaptent automatiquement à ces valeurs.

La dernière formation doit contenir exactement un ennemi, qui fait office de boss : son arrivée déclenche `intro` et sa défaite déclenche `outro`. Chaque réplique utilise des clés `speaker` et `text` issues de `Data/Locale/Locale.xlsx`. Affectez à `nextMap` la clé du niveau suivant dans `maps`, ou omettez-la pour terminer la partie après `outro`.

## Réutiliser les ennemis et les salves

Modifiez les tables `Enemy` et `Volley` dans les [données générales](<../Guide de l’éditeur/Données générales et configuration des textes.md>), puis lancez **Exporter** pour régénérer les clés `Enums.GeneralData.*` utilisées en Lua.

| Table | Champs |
|---|---|
| `Enemy` | `sheet` et `row` (indexé à partir de 0) sélectionnent une bande de deux images de 32 × 32 pixels. `scale` redimensionne à la fois le sprite et le cercle de collision. `hp` fixe le nombre de coups requis, `points` le score accordé et `sway` l’amplitude horizontale en pixels de chaque côté du point d’apparition. Les motifs de tir listés dans `volleys` s’exécutent indépendamment. |
| `Volley` | `texture` et `radius` définissent l’image du projectile et son rayon de collision en pixels. Toutes les `interval` secondes, l’ennemi tire `count` projectiles à `speed` pixels par seconde, espacés de `gap` degrés. `aim` centre le motif sur le joueur lorsqu’il est activé et droit vers le bas sinon, et `turn` ajoute une rotation en degrés après chaque salve. |

Pour former un anneau complet, affectez `360 / count` à `gap`. Gardez `interval` strictement positif et veillez à ce que `speed` ou `travel` soit strictement positif afin que les projectiles finissent toujours par expirer. Mettre `travel` à `0` laisse les projectiles avancer jusqu’à un obstacle, le joueur ou le bord de l’écran ; une valeur positive les immobilise après ce nombre de secondes puis les laisse actifs pendant `hold` secondes (les projectiles ayant `hold > 0` persistent après avoir touché le joueur). Par exemple, `Trap` se déplace pendant 1,25 seconde et reste actif 3,2 secondes ; l’associer à `Spiral` combine des orbes stationnaires avec un anneau en rotation.

## Scripts, effets et HUD

`Source.Scenes.SceneMap` étend `Source.Scenes.MapSceneBase` (`Scripts/Source/Scenes/SceneMap.lua`). Dans `Scripts/Source/Stg`, `Flight.lua` gère la progression des vagues, les combats et les dialogues, `Movement.lua` traite les entrées et les collisions avec les tuiles, et `Projectiles.lua` pilote les tirs, les bonus et les étincelles d’impact via `Engine.ParticleSystem`. Le Blueprint du joueur (`Data/Blueprints/Players/BP_Player.json`) utilise l’effet de [particules communes](<../Guide de l’éditeur/Particules communes.md>) `Stardust` pour sa traînée. `Flight.lua` recherche l’émetteur par son nom de composant `Stardust` pour régler `Intensity`. Si vous le renommez, modifiez aussi la recherche dans le script.

Pendant un bonus d’arme, `Flight.lua` règle le paramètre partagé `Intensity` de la traînée à `1.3` pour l’émission et la taille. Le script applique le bonus courant à l’entrée dans la carte et rétablit le multiplicateur `1` à son expiration.

Modifiez les cœurs, le cadran de bonus, le score, la barre de vie du boss, l’invite d’avancée et le panneau de dialogue dans `Data/UI/Starfall.json` (ainsi que le stick analogique tactile dans `Data/UI/VirtualJoystick.json`), puis lancez **Exporter** pour mettre à jour les vues UI générées. Le contrôleur du HUD est `Source.Scenes.SceneMap.HUD.Controller`. La fenêtre de classement et ses lignes d’entrée résident dans `Data/UI/WindowLeaderboard.json` et `Data/UI/Parts/WindowLeaderboard/Entry.json`, pilotées par `Source.Windows.WindowLeaderboard`.
