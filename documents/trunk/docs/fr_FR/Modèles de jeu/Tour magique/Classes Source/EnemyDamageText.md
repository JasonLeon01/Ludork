# Source.MapActors.EnemyDamageText

`EnemyDamageText` est l’acteur enfant qui affiche sur la carte les dégâts prévus d’un ennemi lorsque le joueur possède l’objet requis.

**Source des métadonnées :** `Scripts/Source/MapActors/EnemyDamageText_meta.lua`

## EnemyDamageText

**Hérite de :** `Engine.Actor`

`EnemyDamageText.EnemyDamageHintLevel` est le paramètre runtime partagé contrôlé par `enemyDamageHintLevel` dans la [Configuration du gameplay](<../Configuration de gameplay et sauvegardes.md#configuration-gameplay-partagée>), qui documente ses valeurs d’énumération, sa valeur par défaut de script et son moment d’application.

L’affichage des dégâts suit la mise en veille et le réveil de l’ennemi. Il vérifie sa visibilité et prépare les dégâts prévus et le seuil critique avant la première image, même si un transfert suspend les mises à jour ordinaires.

### Propriétés

| Champ | Type | Valeur par défaut | Notes |
|---|---|---|---|
| `tickable` | `bool` | `true` | — |
| `collisionEnabled` | `bool` | `false` | — |
| `requiredItemID` | `string` | `"EnemyBook"` | Sélecteur d’énumération `Enums.GeneralData.Item`. |
| `textConfig` | `string` | `"Enemy/DamageReadout"` | Clé de configuration de texte pour l’affichage des dégâts. |
| `damageTextOffset` | `sf.Vector2f` | `sf.Vector2f(0, 0)` | Décalage supplémentaire par rapport au point d’attache de l’acteur enfant. Un décalage nul conserve la valeur `relativePosition` du composant. |

### Fonctions et événements

Les événements omettent le receveur implicite `self` (`Source.MapActors.EnemyDamageText`).

| Méthode | Paramètres | Retour | Notes |
|---|---|---|---|
| `onCreate` | — | — | Prépare le premier affichage des dégâts. |
| `onWorldWake` | `elapsedSeconds: float` | — | Actualise l’affichage au réveil de l’ennemi dans un monde composite. |
| `onTick` | `deltaTime: float` | — | Vérifie la visibilité et actualise les prévisions qui ont changé. |
