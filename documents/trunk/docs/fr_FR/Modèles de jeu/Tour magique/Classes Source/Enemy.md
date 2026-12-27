# Source.MapActors.Enemy

`Enemy` est un acteur Battler à visibilité conditionnelle lié à une entrée de données générales Enemy. Il déclare un composant enfant de texte de dégâts, des indicateurs d’animation et des modifications de variables après le combat, et expose les événements `onCollision` et `onDefeat`.

**Source des métadonnées :** `Scripts/Source/MapActors/Enemy_meta.lua`

**Hérite de :** `Source.MapActors.ConditionalActor`, `Source.Battler` (voir [Source.MapActors.ConditionalActor](<ConditionalActor.md>) pour les conditions de visibilité héritées).

`Enemy` déclare un [`ChildActorComponent`](<../../../Scripts Lua et Blueprint/Classes Source/ChildActorComponent.md>) nommé `DamageText` qui crée par défaut un [affichage des dégâts](<EnemyDamageText.md>). Les Blueprints enfants en héritent. Laissez son `className` vide pour désactiver cet affichage. Les autres composants enfant se règlent séparément.

L’éditeur de Blueprint synthétise un aperçu en lecture seule de `Source.Configs.GeneralDataTypes.EnemyAttributeSet` pour `attributes`. L’aperçu n’est pas sérialisé dans le JSON du Blueprint.

## Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `ID` | `string` | `"FILL_IT_BY_YOURSELF"` | Sélecteur d’énumération `Enums.GeneralData.Enemy`. |
| `collisionEnabled` | `bool` | `true` | — |
| `animatable` | `bool` | `true` | — |
| `animateWithoutMoving` | `bool` | `true` | — |
| `afterBattleVarChanges` | `Dict[string, Tuple[string, any]]` | `{}` | Sélecteur de variable de jeu numérique et sélecteur d’opérateur fixe. |

Le paramètre runtime partagé `DefeatShatterEffectEnabled` est contrôlé par `enemyDefeatShatterEffectEnabled` dans la [Configuration du gameplay](<../Configuration de gameplay et sauvegardes.md#configuration-gameplay-partagée>). Le champ `attributes` contient l’ensemble d’attributs Enemy généré.

`Enemy` hérite de la valeur par défaut `tickable = false` de `Engine.Actor`.

## Fonctions et événements

Les événements omettent le receveur implicite `self` (`Source.MapActors.Enemy`).

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `onCollision` | `other: Engine.Actor[]` | — | Événement. Sortie d’exécution par défaut. |
| `onDefeat` | — | — | Événement. Sortie d’exécution par défaut. |

`init(texture?, rect?, tag?)` construit l’ensemble d’attributs, le système de capacités, la capacité Mota et les effets spéciaux configurés. La collision prévalide le combat et le règlement requis avant de valider les dégâts de riposte. En cas de défaite, l’effet Game Over préparé est appliqué à l’issue du [délai d’attaque](<../Acteurs, ennemis, objets et équipements.md#ennemis>).

En cas de victoire, après le même délai, le hook `onDefeat` du Blueprint de l’acteur s’exécute avant la destruction obligatoire, Reborn/les butins, les récompenses et les états. Ces valeurs proviennent de l’instantané préparé, et `afterBattleVarChanges` est évalué après le hook. Les données générales Enemy n’ont pas de graphe de membre `onDefeat`.
