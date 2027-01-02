# Source Gameplay API

`Source.Gameplay` fournit le contrat de scène du Gameplay par défaut, les capacités, les effets, les règles de combat, les fonctions utilitaires de danger de déplacement et les Attribute Sets de données générales générés, construits sur `GlobalCore`.

## GameplayScene

**Module :** `Source.Gameplay.GameplayScene`  
**Héritage :** `Source.Scenes.MapSceneBase`

`SceneMap` implémente ce contrat, et les acteurs y accèdent par la carte qui les possède. Les méthodes d’instance omettent le receveur implicite `self` (`Source.Gameplay.GameplayScene`).

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `getGameMap` | — | `Global.GameMap` | Renvoie la carte chargée de la scène. |
| `getGameInstance` | — | `Source.GameInstance` | Renvoie l’instance de jeu qui possède les variables et l’état de persistance. |
| `recordAddedActor` | `actor: Engine.Actor` | — | Enregistre un acteur racine doté d’un tag de carte. Les enfants rattachés sont ignorés. |
| `recordDestroyedActor` | `actor: Engine.Actor` | — | Consigne la destruction et laisse l’acteur en jeu. |
| `recordActorPosition` | `actor: Engine.Actor`, `position` | — | Enregistre la position de l’acteur sur la carte. Voir [la sauvegarde des enfants du joueur](<../../../Scripts Lua et Blueprint/Gameplay par défaut/Données d’exécution, configuration et sauvegardes.md#persistance-des-acteurs-enfants>). |
| `requestFloorStep` | `teleporter`, `step: int` | `bool` | Accepte une requête vers un étage adjacent ; `step` doit valoir `1` ou `-1`. L’arrivée sélectionne l’escalier visible et survivant le plus proche dans la direction opposée. |
| `requestMapTransfer` | `teleporter`, `mapPath: string`, `position: sf.Vector2i`, `record?: bool = true` | `bool` | Accepte un transfert vers la tuile indiquée sans rechercher d’escalier ; enregistre en option chaque extrémité sur sa propre carte. |
| `showDamageText` | `player`, `damage: number`, `delay: number` | — | Affiche uniquement les dégâts strictement positifs à la position actuelle du joueur. Un délai nul donne un affichage immédiat. Un délai positif en secondes utilise une minuterie non bloquante. Changer de carte ou quitter la scène annule l’affichage en attente. |
| `requestGameOver` | `player`, `delay: number` | — | Attend un délai fini et positif ou nul, puis navigue sans appliquer de dégâts ni d’effets. |

Les dangers de combat et de déplacement exigent une `GameplayScene` avant de modifier l’état du jeu. Les requêtes de Teleporter indisponibles ou rejetées préservent le déplacement et les enregistrements. L’appelant fournit le [délai d’attaque](<../Acteurs, ennemis, objets et équipements.md#ennemis>) avant le passage à Game Over. Les requêtes en double sont ignorées ; remplacer la scène, la carte ou le joueur annule la navigation en attente.

## GeneralDataGraphAbility

**Module :** `Source.Gameplay.GeneralDataGraphAbility`  
**Héritage :** `GlobalCore.GameplayAbility`

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `generalType` | `string` | — | Clé de type de données générales. |
| `memberID` | `string` | — | Identifiant du membre de données générales. |
| `graphEvent` | `string` | — | Nom de l’événement de graphe du membre. |

Les méthodes d’instance omettent le receveur implicite `self` (`Source.Gameplay.GeneralDataGraphAbility`).

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `init` | `generalType: string`, `memberID: string`, `graphEvent: string`, `triggerTags?` | — | Crée l’ID de capacité `GeneralData.<type>.<member>.<event>`. |
| `calculate` | `abilitySystem: GlobalCore.AbilitySystemComponent`, `eventData: GlobalCore.GameplayEventData` | `GlobalCore.GameplayAbilityResult` | Vérifie la présence de la fonction générée et renvoie un succès avec le code `ExecutableGraph` ou `NoGraph`. |
| `activate` | `abilitySystem: GlobalCore.AbilitySystemComponent`, `eventData: GlobalCore.GameplayEventData` | `GlobalCore.GameplayAbilityResult` | Appelle la fonction générée de manière synchrone et renvoie `GraphExecuted` ou `NoGraph`. |

Le même objet `GameplayEventData` sert de propriétaire et d’argument `eventData` à la fonction générée. Son `payload` reçoit les trois champs ci-dessus et, pour les graphes d’état, `activeEffect`. Les événements des données générales ne passent pas par la distribution d’acteur ni l’héritage, ne peuvent pas être latents et propagent les erreurs.

## Effects

**Module :** `Source.Gameplay.Effects`

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `CreateInstantModifierSpec` | `effectID: string`, `attribute: string`, `operation`, `magnitude: number`, `eventData?: GlobalCore.GameplayEventData` | `GlobalCore.GameplayEffectSpec` | Crée, sans l’appliquer, une Spec de modificateur `Instant`. |
| `ApplyInstantModifier` | `target`, `effectID: string`, `attribute: string`, `operation`, `magnitude: number`, `eventData?: GlobalCore.GameplayEventData` | — | Applique un modificateur `Instant`. |
| `CreateEquipmentEffect` | `equipID: string`, `slot: string`, `attrPlus` | `GlobalCore.GameplayEffect` | Crée un effet d’équipement `Infinite` et une étiquette `Equipment.Slot.<slot>`. |
| `CreateStateEffect` | `stateID: string` | `GlobalCore.GameplayEffect` | Crée un effet d’état `Infinite`, son étiquette et les capacités d’état accordées. |
| `CreateStateSpec` | `stateID: string`, `stacks?: int`, `eventData?: GlobalCore.GameplayEventData` | `GlobalCore.GameplayEffectSpec` | Crée, sans l’appliquer, une Spec d’état avec un nombre de cumuls positif. |
| `ApplyState` | `target`, `stateID: string`, `stacks?: int`, `eventData?: GlobalCore.GameplayEventData` | `int` | Applique ou cumule l’effet d’état et renvoie son handle. |
| `RemoveState` | `target`, `stateID: string` | `bool` | Retire l’effet d’état complet. |
| `ReduceState` | `target`, `stateID: string`, `stacks?: int` | `bool` | Retire uniquement le nombre de cumuls demandé lorsque cela est pris en charge. |
| `ClearStates` | `target` | — | Retire tous les effets dont l’ID commence par `State.`. |
| `GetStateStacks` | `target` | `table<string, int>` | Renvoie une table associant chaque ID d’état à son nombre de cumuls. |
| `GetStateIDs` | `target` | `string[]` | Renvoie les ID d’état actifs dans un ordre stable. |
| `FindActiveEffectHandle` | `abilitySystem: GlobalCore.AbilitySystemComponent`, `effectID: string` | `int?` | Renvoie le premier handle actif correspondant. |

L’équipement applique `attrPlus` dans un ordre d’attributs stable. Weak applique `-1 ATK` et `-1 DEF` par cumul, avec un minimum de `0`. Poisoned accorde sa capacité de dégâts. Les états peuvent accorder des capacités de graphe `onWalk` et `onHookTriggered`.

## MotaBattleAbility

**Module :** `Source.Gameplay.MotaBattleAbility`  
**Héritage :** `GlobalCore.GameplayAbility`  
**ID de capacité :** `Ability.Combat.MotaBattle`

Chargez ces modules de constantes directement avec `require` ; `MotaBattleAbility` renvoie leurs valeurs scalaires dans `result.code`.

| Énumération | Membres |
|---|---|
| `Enums.BattleResultCode` | `WIN = 1`, `CANNOT_DAMAGE = 2`, `LETHAL_COUNTER_DAMAGE = 3` |
| `Enums.CriticalResultCode` | `VALUE = 1`, `NOT_NEEDED = 2`, `UNKNOWN = 3` |

Les méthodes d’instance omettent le receveur implicite `self` (`Source.Gameplay.MotaBattleAbility`).

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `calculate` | `abilitySystem: GlobalCore.AbilitySystemComponent`, `eventData: GlobalCore.GameplayEventData` | `GlobalCore.GameplayAbilityResult` | Produit un code `Enums.BattleResultCode` et des Specs de dégâts et de Game Over prévalidées, sans mutation. |
| `activate` | `abilitySystem: GlobalCore.AbilitySystemComponent`, `eventData: GlobalCore.GameplayEventData` | `GlobalCore.GameplayAbilityResult` | Calcule et, en option, applique le résultat lorsque `eventData.payload.commit` vaut `true`. |
| `CalculateDamagePerRound` | `attacker`, `defender` | `damage: number`, `details: table` | Statique. Exécute le pipeline d’événements d’attaque, de défense, de dégâts, de nombre de coups et de dégâts subis. |
| `PreviewDamage` | `enemy`, `player` | `integer` ou `nil` | Statique. Traite les mêmes événements de combat que `calculate` et renvoie la perte de PV prévue (ou `nil` si le joueur ne peut pas infliger de dégâts), sans créer de Specs de dégâts ou de Game Over ni appliquer d’Effet. |
| `CommitResult` | `result: GlobalCore.GameplayAbilityResult` | — | Statique. Applique exactement une fois l’effet de dégâts de riposte prévalidé. |
| `CalculateCriticalValue` | `enemy`, `player` | `GlobalCore.GameplayAbilityResult` | Statique. Renvoie un code `Enums.CriticalResultCode`. |

Le propriétaire est l’ennemi et `eventData.target` est le joueur. Le calcul valide sans appliquer les Specs de dégâts de riposte ni de Game Over. Ses données de résultat de combat comprennent les dégâts par round, les rounds de riposte, le soin Vampire, la frappe en premier (`First`) et les dégâts fixes (`FixDmg`), les deux Battlers, les Specs préparées et `committed`. `CommitResult` applique une seule fois les dégâts combinés, et l’Enemy gère Game Over à l’issue du délai d’attaque. Le calcul de la valeur critique inclut le soin Vampire et utilise le même seuil de nombre de rounds, avec ou sans First, mais ignore les expressions FixDmg.

Les passes de résolution de combat renvoient des chaînes de `Enums.CombatResolutionCode` : `ATTACK = "AttackResolved"`, `DEFENSE = "DefenseResolved"`, `HIT_COUNT = "HitCountResolved"`, `DAMAGE = "DamageResolved"`, `INCOMING_DAMAGE = "IncomingDamageResolved"` et `BATTLE_RULES = "BattleRulesResolved"`. Ces résultats intermédiaires sont distincts du résultat final `Enums.BattleResultCode`.

## GameplayConstants

**Module :** `Source.Configs.GameplayConstants`

Ce module possède les étiquettes d’événement de gameplay partagées et les préfixes d’identifiant qu’utilisent les publieurs d’événements et les capacités abonnées.

| Champ | Valeur |
|---|---|
| `MOVEMENT_HAZARD_TAG` | `"Gameplay.Movement.Hazard"` |
| `BATTLE_RULES_EVENT` | `"Event.Combat.ResolveBattleRules"` |
| `MOVEMENT_STEP_EVENT` | `"Event.Movement.Step"` |
| `MOVEMENT_QUERY_HAZARD_EVENT` | `"Event.Movement.QueryHazard"` |
| `MOVEMENT_QUERY_HAZARD_BOUNDS_EVENT` | `"Event.Movement.QueryHazardBounds"` |
| `COMBAT_RESOLVE_ATTACK_EVENT` | `"Event.Combat.ResolveAttack"` |
| `COMBAT_RESOLVE_DEFENSE_EVENT` | `"Event.Combat.ResolveDefense"` |
| `COMBAT_RESOLVE_HIT_COUNT_EVENT` | `"Event.Combat.ResolveHitCount"` |
| `COMBAT_RESOLVE_DAMAGE_EVENT` | `"Event.Combat.ResolveDamage"` |
| `COMBAT_RESOLVE_INCOMING_DAMAGE_EVENT` | `"Event.Combat.ResolveIncomingDamage"` |
| `EQUIPMENT_EQUIP_EVENT` | `"Event.Equipment.Equip"` |
| `SPECIAL_PREFIX` | `"Special."` |
| `STATE_PREFIX` | `"State."` |
| `EQUIPMENT_PREFIX` | `"Equipment."` |

## SpecialAbilities

**Module :** `Source.Gameplay.SpecialAbilities`

Les classes de capacité concrètes peuvent aussi être chargées depuis `Source.Gameplay.SpecialAbilities.<ClassName>`, par exemple `require("Source.Gameplay.SpecialAbilities.MultiHitAbility").new(magnitude)`.

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `CreateEffect` | `specialID: string`, `magnitude: any` | `GlobalCore.GameplayEffect` | Crée un effet `Special.<id>` `Infinite`, son étiquette et sa capacité. |
| `CreatePoisonedAbility` | — | `GlobalCore.GameplayAbility` | Crée la capacité de dégâts subis de l’état Poisoned. |
| `GetMagnitude` | `abilitySystem: GlobalCore.AbilitySystemComponent`, `specialID: string` | `any` | Lit la magnitude enregistrée sur l’effet spécial actif. |

Compete, Hard, Magic, MultiHit et Poisoned utilisent leurs événements de résolution de combat. `GameplayConstants.BATTLE_RULES_EVENT` rassemble le soin Vampire, les dégâts First et FixDmg. Un FixDmg numérique s’applique directement, tandis qu’un FixDmg sous forme de chaîne substitue les attributs numériques actuels du joueur et de l’ennemi avant l’évaluation. Domain, Flank et Blockade traitent `Event.Movement.QueryHazard` et accordent `Gameplay.Movement.Hazard`. Les autres ID accordent des étiquettes passives interrogeables.

## MovementSpecials et danger de déplacement

**Module :** `Source.Utils.MovementSpecials`

| Fonction | Paramètres | Retour | Notes |
|---|---|---|---|
| `CreatePreviewContext` | `enemies`, `player` | `PreviewContext` | Valide la couverture des dangers et met en cache les dégâts de combat et les rayons de couverture pour un instantané joueur/ennemis inchangé. |
| `Preview` | `enemies`, `player`, `playerPosition: sf.Vector2i`, `ignoredEnemies?`, `previewContext?` | `GlobalCore.GameplayAbilityResult` | Résout les dégâts de danger de déplacement et les sources qui y contribuent. |
| `Commit` | `player`, `pathPositions: sf.Vector2i[]` | `GlobalCore.GameplayAbilityResult` | Réutilise `Preview` pour chaque cellule traversée, applique les dégâts totaux et effectue le recul Blockade. |
| `NotifyPlayerMovementFinished` | `player`, `pathPositions?: sf.Vector2i[]` | `GlobalCore.GameplayAbilityResult` | Applique un chemin de déplacement terminé ou la cellule actuelle. |

Chargez `local MovementResultCode = require("Enums.MovementResultCode")` pour les résultats de déplacement : `HAZARD_BOUNDS = "MovementHazardBounds"`, `HAZARD = "MovementHazard"`, `NO_HAZARD = "NoMovementHazard"` et `HAZARD_COMMITTED = "MovementHazardCommitted"`.

`Preview` possède la géométrie des dangers de déplacement. Elle distribue `Event.Movement.QueryHazard`, résout Flank et les ennemis ignorés, et renvoie les sources ordonnées et les dégâts totaux. Domain s’active lorsque la distance de Manhattan est `<= max(1, magnitude)`, limite incluse, et utilise `MotaBattleAbility.CalculateDamagePerRound` avec les spéciaux de combat tels que Magic. Les ennemis Flank ignorés sont inclus dans la géométrie mais pas dans les dégâts.

Passez à `CreatePreviewContext` les ennemis à danger de déplacement, tels que ceux renvoyés par `CollectEnemies`. Toute capacité accordée abonnée à `Event.Movement.QueryHazard` doit aussi traiter `Event.Movement.QueryHazardBounds`. L’événement de bornes utilise l’ennemi comme `instigator`, le joueur comme `target` et un `payload` vide.

Chaque gestionnaire de bornes doit renvoyer avec succès `GameplayAbilityResult.Success(MovementResultCode.HAZARD_BOUNDS, { radius = n })`, où `n` est un entier positif ou nul. Le carré, bornes comprises, de `(enemy.x - n, enemy.y - n)` à `(enemy.x + n, enemy.y + n)` doit contenir toutes les cellules où cette capacité peut contribuer des dégâts. Domain déclare `max(1, magnitude)` ; Blockade et Flank déclarent `1`. Les abonnements manquants, les requêtes rejetées et les résultats mal formés lèvent des erreurs, même lorsqu’une autre capacité du même ennemi fournit des bornes valides. Les aperçus de bornes et de dégâts ne doivent pas modifier l’état du gameplay.

`PreviewContext` contient `player`, `damageByEnemy` et `radiusByEnemy` ; le rayon est le plus grand déclaré par les capacités de cet ennemi. Recréez-le lorsque l’ensemble des ennemis, leur visibilité, leurs positions ou l’état des capacités du joueur ou des ennemis change. Les grilles de danger filtrent par `Gameplay.Movement.Hazard` et se matérialisent à la demande. Elles découpent la couverture à la zone demandée, n’exécutent `Preview` que pour les cellules candidates et les ennemis concernés, et conservent l’ordre des sources et l’ordre des entrées ligne par ligne. La couverture est volontairement large : les événements par cellule et la résolution de Flank déterminent les dégâts exacts. Les cellules chevauchantes inchangées, y compris les cellules à dégâts nuls, sont réutilisées lorsque la zone change.

## GeneralDataTypes générés

**Module :** `Source.Configs.GeneralDataTypes`

Le générateur de données générales possède ce module et son stub. `Types` et les champs nommés exposent chaque `<TypeName>AttributeSet` généré. Les clés de type proviennent de `Enums.GeneralDataKey` ; les clés de membre proviennent du module `Enums.GeneralData.<TypeName>` correspondant.

`Create(typeName, memberID, memberData)` renvoie un `GlobalCore.AttributeSet`, en copiant en profondeur les champs du schéma et en définissant `ID`. Utilisez `Source.Data.CreateGeneralAttributeSet(typeName, memberID)` lorsque vous partez d’ID.
