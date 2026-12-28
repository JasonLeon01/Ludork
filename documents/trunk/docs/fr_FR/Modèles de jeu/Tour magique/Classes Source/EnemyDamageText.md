# Source.MapActors.EnemyDamageText

`EnemyDamageText` est l’acteur enfant qui affiche sur la carte les dégâts prévus d’un ennemi lorsque le joueur possède l’objet requis.

**Source des métadonnées :** `Scripts/Source/MapActors/EnemyDamageText_meta.lua`

## EnemyDamageText

**Hérite de :** `Engine.Actor`

Lisez le niveau partagé dans `EnemyDamageText.EnemyDamageHintLevel`. Pour le modifier en cours de jeu, appelez `EnemyDamageText.SetEnemyDamageHintLevel(level)` avec une valeur de `Enums.DamageHintLevel`. Une affectation directe au champ ne prévient pas les indicateurs actifs. Les niveaux et les réglages initiaux figurent dans la [configuration du gameplay](<../Configuration de gameplay et sauvegardes.md#configuration-gameplay-partagée>).

L’indicateur s’abonne aux changements à sa création et au réveil de l’ennemi. Si son calque et ceux de ses ancêtres sont visibles, il prépare immédiatement les dégâts prévus et le seuil critique, même si un transfert suspend les mises à jour ordinaires. Si l’un de ces calques est masqué, l’indicateur attend que tous soient visibles pour s’actualiser juste avant le premier rendu.

Un changement de joueur, d’inventaire, d’attributs de combat, de parent, de visibilité, de dimensions du rectangle de texture, d’échelle de rendu ou de niveau d’aide déclenche une [actualisation avant le rendu](<../../../Scripts Lua et Blueprint/Modules globaux et Core/Global APIs/GameMap.md#notifications-de-changement-sur-la-carte>). Chaque indicateur concerné s’actualise une seule fois avec les dernières valeurs. Si l’actualisation d’un indicateur échoue, les autres continuent à s’actualiser et une nouvelle tentative a lieu au prochain rendu de la carte.

Si vous redéfinissez les événements du cycle de vie, appelez l’implémentation de la classe parente pour gérer les abonnements. Dans le modèle Tour magique, `MapSession:releaseMap(gameMap)` appelle `EnemyDamageUpdates.ReleaseMap(gameMap)` pour détacher les indicateurs de la carte. Le retrait du dernier indicateur annule l’actualisation en attente pour cette carte.

### Propriétés

Lorsque l’indicateur est actif, affectez des valeurs complètes à `requiredItemID` et à `damageTextOffset`. Affecter `nil` à l’un de ces champs provoque une erreur.

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `tickable` | `bool` | `false` | L’indicateur réagit aux changements. Une sous-classe qui implémente `onTick`, `onLateTick` ou `onFixedTick` doit définir explicitement `tickable = true` pour recevoir ces événements. |
| `collisionEnabled` | `bool` | `false` | — |
| `requiredItemID` | `string` | `"EnemyBook"` | Choisissez une clé de `Enums.GeneralData.Item`. Toute nouvelle clé entraîne une vérification de la visibilité avant le rendu. |
| `textConfig` | `string` | `"Enemy/DamageReadout"` | Clé de configuration de texte pour l’affichage des dégâts. |
| `damageTextOffset` | `sf.Vector2f` | `sf.Vector2f.new(0, 0)` | Modifier seulement `x` ou `y` sur le vecteur existant ne produit aucune notification. Le vecteur nul rétablit la position d’attache. |

### Fonctions et événements

Les événements omettent le receveur implicite `self` (`Source.MapActors.EnemyDamageText`).

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `onCreate` | — | — | S’abonne aux changements et prépare l’affichage initial si ses calques sont visibles, sinon diffère jusqu’à ce qu’ils redeviennent visibles. |
| `onWorldWake` | `elapsedSeconds: float` | — | Rétablit les abonnements et actualise immédiatement si ses calques sont visibles, sinon diffère jusqu’à leur réaffichage, au réveil de l’ennemi dans un monde composite. |
| `onWorldSleep` | — | — | Suspend les notifications jusqu’au prochain réveil. |
| `onDestroy` | — | — | Met fin aux abonnements. |
