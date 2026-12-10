# Composant ChildActor

Crée un acteur enfant à partir d’une référence de classe et le positionne par rapport à l’acteur qui le possède. Le modèle [Tour magique](<../../Modèles de jeu/Tour magique/Vue d’ensemble.md>) fournit ce composant pour afficher les dégâts subis par les ennemis.

`Source.MapActors.Enemy` déclare `childActorComp` (`Source.Components.ChildActorComponent`), ce qui le rend disponible pour les Blueprints Enemy et leurs descendants ; `Engine.Actor` natif ne déclare pas ce champ.

## Configuration

1. Ouvrez un Blueprint Enemy ou sélectionnez une instance Enemy sur une carte, puis ouvrez `childActorComp` sous **Composants** (voir [Composants d’acteur](<Vue d’ensemble.md#configuration>)).
2. Réglez `className` sur la référence complète de la classe d’acteur (Enemy utilise `Source.MapActors.EnemyDamageText` par défaut ; les enfants de Blueprint utilisent des chemins tels que `Data.Blueprints.Actors.Guard`). Laisser `className` vide ne crée aucun enfant.
3. Réglez `relativePosition` sur le décalage local de l’enfant par rapport à son propriétaire (par défaut `[0, 0]`).
4. Enregistrez le Blueprint ou la carte.

**Références API :** [ChildActorComponent](<../../Modèles de jeu/Tour magique/Classes Source/ChildActorComponent.md>) · [Enemy](<../../Modèles de jeu/Tour magique/Classes Source/Enemy.md>) · [EnemyDamageText](<../../Modèles de jeu/Tour magique/Classes Source/EnemyDamageText.md>)