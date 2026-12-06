# Source.MapActors.EnemyDamageText

`EnemyDamageText` est l’acteur enfant qui affiche sur la carte les dégâts prévus d’un ennemi lorsque le joueur possède l’objet requis.

**Source des métadonnées :** `Scripts/Source/MapActors/EnemyDamageText_meta.lua`

## EnemyDamageText

**Hérite de :** `Engine.Actor`

`EnemyDamageText.EnemyDamageHintLevel` est le paramètre runtime partagé contrôlé par `enemyDamageHintLevel` dans la [Configuration du gameplay](<../Gameplay par défaut/Données d’exécution, configuration et sauvegardes.md#configuration-gameplay-partagée>), qui documente ses valeurs d’énumération, sa valeur par défaut de script et son moment d’application.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `tickable` | `bool` | `true` | — |
| `collisionEnabled` | `bool` | `false` | — |
| `requiredItemID` | `string` | `"EnemyBook"` | Sélecteur d’énumération `Enums.GeneralData.Item`. |
| `textConfig` | `string` | `"Enemy/DamageReadout"` | Clé de configuration de texte pour l’affichage des dégâts. |
| `damageTextOffset` | `sf.Vector2f` | `sf.Vector2f(0, 0)` | Décalage de rendu pour l’affichage des dégâts. |

### Fonctions et événements

Les événements omettent le receveur implicite `self` (`Source.MapActors.EnemyDamageText`).

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `onTick` | `deltaTime: float` | — | Événement. Sortie d’exécution par défaut. |