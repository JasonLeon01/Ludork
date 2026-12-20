# Vue d’ensemble de Tour magique

Le modèle de jeu **Tour magique** (`GameTemplates/MOTA/` ou `GT_MOTA.tar.gz`) construit un RPG de tour complet en vue de dessus par-dessus la base de projet Vide. Sélectionnez **Tour magique** sous **Modèle de jeu** lors de la [création d’un projet](<../../Premiers pas/Modèles de projet.md>).

## Ce qu’ajoute Tour magique

- **Déplacement et combat** : [`Source.MapActors.MotaActor`](<Classes Source/MotaActor.md>) ajoute le déplacement cellule par cellule, les itinéraires scriptés et le pathfinding A* à quatre directions ; [`Source.Battler`](<Classes Source/Battler.md>) et [`Source.Gameplay`](<Classes Source/Gameplay.md>) ajoutent le combat au tour par tour, les capacités spéciales de combat, les dangers de déplacement (`Domain`, `Flank`, `Blockade`) et les effets d’état. Voir [Acteurs, ennemis, objets et équipements](<Acteurs, ennemis, objets et équipements.md>).
- **Fenêtres, HUD et dialogues** : ajoute le HUD latéral (`HUDPlayerAttr`), le menu en jeu, les fenêtres d’inventaire et d’équipement, les boutiques d’objets et d’attributs, le raccourci des boutiques visitées, Enemy Book et Encyclopedia, le téléporteur d’étage avec aperçus statiques, les dialogues (`WindowMessage`), la fenêtre de nom du joueur (`WindowPlayerName`) et les tutoriels par projecteur (`WindowTutorial`). Voir [Fenêtres, HUD et boutiques](<Fenêtres, HUD et boutiques.md>).
- **[Classement en ligne](<../Vue d’ensemble.md#classements-en-ligne>)** : parlez au gardien en (8, 10) au premier étage (`Source.MapActors.LeaderboardKeeper`) pour envoyer vos PV actuels, consulter le top 10 ou partir. Lorsque l’intégration serveur est désactivée, le gardien est masqué et ne bloque pas la case.
- **Configuration, données générales et sauvegardes** : ajoute les surcharges `Data/Configs/Gameplay.json`, les sept [schémas de données générales](<Référence des données générales/Vue d’ensemble.md>) (`Class`, `Enemy`, `Equip`, `Item`, `Player`, `Special`, `State`), les requêtes `Source.Data` de Tour magique et `CreateGeneralAttributeSet`, la persistance du groupe/inventaire/équipement/états, ainsi que les collections de sauvegarde `telepoints`, `triggeredTutorials` et `shops`. Voir [Configuration de gameplay et sauvegardes](<Configuration de gameplay et sauvegardes.md>).
- **Bibliothèques Blueprint et Mixins de script** : ajoute cinq modules de nœuds Blueprint sous `Scripts/GlobalFunctions/` ([Dialogue](<Fonctions de nœud/Dialogue.md>), [Gameplay](<Fonctions de nœud/Gameplay.md>), [Mota](<Fonctions de nœud/Mota.md>), [Movement](<Fonctions de nœud/Movement.md>) et [Player](<Fonctions de nœud/Player.md>)), cinq [Mixins de script](<Game Mixins.md>) directement attachables (`Bottle`, `Gem`, `Door`, `KeyDoor`, `ConditionDoor`) et des [Recettes](<Recettes/Consommables.md>) étape par étape.
- **Points d’entrée de base étendus** : remplace intégralement `Source.MapActors.Player`, `Source.GameInstance`, `Source.Scenes.SceneMap`, `Source.Data`, `Source.Configs.Gameplay`, `Source.GameClear`, `Source.BlueprintRuntime`, `Data/Configs/System.json`, `Data/Configs/Audio.json`, `Data/Maps/Map_01.json` et `.emmyrc.json`, et fournit des surcharges incrémentales `Data/Locale/Locale.xlsx`, `Data/Locale/NodeLocale.xlsx` et `Data/Locale/LabelLocale.xlsx` fusionnées par-dessus la base Vide lors de la création d’un projet. Voir [Classes Source](<Classes Source/SceneMap.md>) pour les contrats étendus de scène et d’acteur.
- **Viewport de carte et effets sonores** : `Source.Configs.Gameplay.Apply()` définit `GameMap.MapViewRect` sur `sf.IntRect.new(192, 32, 416, 416)` pour laisser la place au HUD gauche, et `Data/Configs/Audio.json` fournit les effets sonores de boutique, porte, escalier, ramassage et équipement.
- **Prise en charge des extensions officielles** : [Official Mota Map Fill](<../../Développement et installation d’extensions/Extensions officielles/Mota Map Fill.md>) requiert les contrats `Player`, `Enemy`, `DoorBase`, `Teleporter` et `MotaBattleAbility` de Tour magique.

## h5mota API

Sur `Map_03`, toucher l’Actor situé en (9, 9) demande si vous souhaitez terminer la partie. Choisir **Non** ou annuler permet de continuer à jouer ; choisir **Oui** exécute [GameClear](<../../Scripts Lua et Blueprint/Fonctions de nœud/Scene.md#scene>), puis le Blueprint de l’Actor appelle `BackToTitle`. Cette question s’affiche même lorsque [l’intégration WebGL](<../../Guide de l’éditeur/Exécution, débogage et empaquetage.md#webgl>) est désactivée, auquel cas **Oui** ramène directement à l’écran de titre. Ni la défaite ni le classement intégré de Ludork Server ne déclenchent cette séquence.

Lorsque l’intégration est activée, le joueur choisit d’abord un classement, puis la fenêtre dédiée `WindowH5MotaName` s’ouvre avec un champ vide pour un nom d’affichage ou un identifiant h5mota. Sélectionner **Continuer** affiche le récapitulatif du score pour confirmation finale. Laisser le champ vide envoie un score anonyme sans modifier le nom du personnage en jeu ; lorsque le joueur est connecté sur h5mota et que la signature contient son identifiant numérique, la plateforme associe le score à son compte. Au clavier, **Tab** parcourt le champ de saisie, **Annuler** et **Continuer** (**Maj+Tab** inverse l’ordre), la flèche haut ramène au champ, et les flèches gauche et droite sélectionnent **Annuler** et **Continuer** ; le bouton de retour, le clic droit et **Échap** annulent la signature.

Pendant l’envoi du score, le message de progression reste affiché et ne peut pas être fermé manuellement. Renoncer à l’envoi, annuler la signature ou fermer le message de résultat reprend l’exécution du Blueprint. Si la requête expire après 15 secondes, le jeu signale un résultat incertain et ne réessaie pas automatiquement.

Si un autre dialogue prend le relais, si le joueur meurt ou si la scène se ferme pendant la clôture de partie, le jeu annule la séquence sans exécuter la branche `Finished`, et l’Actor ne ramène donc pas le joueur au titre. Toute réponse réseau tardive est ignorée et ne remplace pas le nouveau dialogue, même si la plateforme a déjà reçu le score.

### Configurer les classements

Chaque clé de `Scripts/Source/Configs/H5MotaBoards.lua` est transmise telle quelle dans `ending`, et sa fonction s’exécute une fois au début de la clôture pour renvoyer l’entier soumis dans `hp`. Le modèle ne fournit que la première entrée ci-dessous ; la seconde illustre l’ajout d’un classement personnalisé :

```lua
local boards = {
    H5MOTA_HP = function (scene)
        return scene:getPlayer().attributes.HP
    end,
    ["Or"] = function (scene)
        return scene:getPlayer().attributes.GOLD
    end
}
return boards
```

Ajoutez les traductions d’affichage de ces clés dans la feuille **H5MotaEndings** de `Data/Locale/Locale.xlsx`, puis lancez **Exporter** ; les clés non traduites s’affichent telles quelles et le menu trie les entrées par clé. Par exemple, l’entrée par défaut affiche **HP** en anglais et **生命榜** en chinois tout en envoyant `H5MOTA_HP` dans les deux langues — utilisez `["生命榜"]` comme clé si vous souhaitez envoyer `生命榜` tel quel. Les accolades dans les clés et leurs traductions sont affichées littéralement sans interpolation. Déclarez les fins et difficultés correspondantes sur h5mota afin que les victoires soient comptabilisées correctement.

Lors de l’empaquetage, l’outil lit la table littérale des régions dans `Scripts/Source/Configs/RegionDict.lua` pour générer `project/floors.min.js`. Les chemins d’étage en double ne comptent qu’une fois et chaque monde composite compte pour un seul étage, ce qui donne quatre étages dans le modèle d’exemple. Pour les statistiques de temps de jeu et les séquences personnalisées, consultez [l’API Lua commune](<../../Scripts Lua et Blueprint/Gameplay par défaut/Nouvelle partie, titre et enchaînement des scènes.md#h5mota>).

## Modules d’énumération de Tour magique

Tour magique ajoute les modules d’énumération manuscrits ci-dessous sous `Scripts/Enums/` (en plus des énumérations de base listées dans [Modules d’énumération](<../../Scripts Lua et Blueprint/Runtime Lua et modules.md#modules-dénumération>)) :

| Module d’énumération | Valeurs ou rôle |
|---|---|
| `Enums.StairDirection` | `None`, `Up`, `Down` (stockées sous forme des mêmes chaînes) |
| `Enums.BattleResultCode` | `WIN = 1`, `CANNOT_DAMAGE = 2`, `LETHAL_COUNTER_DAMAGE = 3` |
| `Enums.CriticalResultCode` | `VALUE = 1`, `NOT_NEEDED = 2`, `UNKNOWN = 3` |
| `Enums.DamageHintLevel` | `NONE = 0`, `BATTLE = 1`, `MAP = 2` |
| `Enums.ShopMode` | `BUY = "buy"`, `SELL = "sell"` |
| `Enums.MotaEventKey` | `AbilitySystemChanged`, `PlayerChanged`, `ShopRecordsChanged` |
| `Enums.AbilitySystemChangeKind` | Types de charge utile `Attribute`, `State` |
| `Enums.PlayerChangeKind` | Types de charge utile `Inventory`, `Name`, `Map` |
| `Enums.MovementLatentOutput` | Indices de sortie d’exécution `STARTED = 0`, `FINISHED = 1` |
| `Enums.CombatResolutionCode` | [Résultats intermédiaires de résolution de combat](<Classes Source/Gameplay.md#motabattleability>) |
| `Enums.MovementResultCode` | [Résultats d’interrogation et de validation des dangers de déplacement](<Classes Source/Gameplay.md#movementspecials-et-danger-de-déplacement>) |
| `Enums.PlayerNameValidationError` | [Erreurs de validation du nom du joueur](<Classes Source/Player.md#api-runtime-lua>) |
