# Composant ChildActor

Tous les modèles incluent [`Source.Components.ChildActorComponent`](<../../Scripts Lua et Blueprint/Classes Source/ChildActorComponent.md>). Chaque composant peut créer un acteur enfant sur le calque de son propriétaire. Un garde peut par exemple porter deux lanternes de la même classe, une de chaque côté.

## Configuration

1. Dans la [liste des composants](<Vue d’ensemble.md#configuration>), ajoutez **Composant d’acteur enfant** et nommez-le `LeftLantern`.
2. Dans `className`, indiquez la classe d’acteur, par exemple `Data.Blueprints.Actors.Lantern`. Une valeur vide empêche la création de l’enfant.
3. Définissez le décalage `relativePosition` en pixels locaux, par exemple `[-12, 0]`. La valeur par défaut est `[0, 0]`.
4. Copiez et collez le composant, renommez-le `RightLantern` et réglez son décalage sur `[12, 0]` pour la seconde lanterne.

La chaîne de classes enfant ne peut pas revenir à un ancêtre. Dans Tour magique, [`Enemy`](<../../Modèles de jeu/Tour magique/Classes Source/Enemy.md>) possède déjà le composant `DamageText`, qui crée par défaut un acteur de classe [`Source.MapActors.EnemyDamageText`](<../../Modèles de jeu/Tour magique/Classes Source/EnemyDamageText.md>).
