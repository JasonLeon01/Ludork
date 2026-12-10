# Vue d’ensemble des classes Source

Les classes Lua `Source.*` appartiennent au modèle Gameplay par défaut, sous `Scripts/Source/`. Utilisez le tableau ci-dessous pour consulter l’héritage, les responsabilités, les propriétés, les méthodes et les événements de chaque classe.

## Classes

| Classe | Hérite de | Responsabilité | Page |
|---|---|---|---|
| `Source.Battler` | — | Base de gameplay Lua de `Enemy` et `Player`, qui construisent chacun un ensemble d’attributs généré à partir des données générales | [Battler.md](<Battler.md>) |
| `Source.Components.ChildActorComponent` | `Engine.Component` | Déclare un nom de classe et une position relative pour un acteur enfant | [ChildActorComponent.md](<ChildActorComponent.md>) |
| `Source.MapActors.DoorBase` | `Source.MapActors.ConditionalActor` | Déclare les propriétés de collision, d’intervalle d’ouverture, de son de porte et d’état de la porte, ainsi que les nœuds d’ouverture et de fermeture | [DoorBase.md](<DoorBase.md>) |
| `Source.MapActors.Enemy` | `Source.MapActors.ConditionalActor`, `Source.Battler` | Acteur Battler à visibilité conditionnelle lié à un `ID` de données générales Enemy, avec un composant enfant de texte de dégâts et des événements de collision et de défaite | [Enemy.md](<Enemy.md>) |
| `Source.MapActors.EnemyDamageText` | `Engine.Actor` | Déclare l’objet requis, la configuration de texte et le décalage de l’affichage des dégâts de l’ennemi | [EnemyDamageText.md](<EnemyDamageText.md>) |
| `Source.MapActors.Equip` | `Source.MapActors.ConditionalActor` | Déclare l’identifiant de données générales et l’effet sonore de ramassage d’un acteur d’équipement | [Equip.md](<Equip.md>) |
| `Source.MapActors.Item` | `Source.MapActors.ConditionalActor` | Acteur de ramassage à visibilité conditionnelle qui construit un ensemble d’attributs d’objet à partir de `ID` et accorde `count` objets au joueur à la collision | [Item.md](<Item.md>) |
| `Source.MapActors.MotaActor` | `Global.BaseActor` | Base d’acteur de carte ajoutant les pas sur la grille, les itinéraires scriptés et la recherche de chemin A* à quatre directions | [MotaActor.md](<MotaActor.md>) |
| `Source.MapActors.Player` | `Source.MapActors.MotaActor`, `Engine.Character`, `Source.Battler` | Déclare les propriétés du Character ainsi que les commandes d’inventaire, d’équipement et d’attributs de l’acteur jouable | [Player.md](<Player.md>) |
| `Source.Gameplay` | Variable selon le module | Modules de gameplay du projet Game — scènes, acteurs, capacités et effets — construits sur `GlobalCore` | [Gameplay.md](<Gameplay.md>) |
| `Source.Scenes.SceneMap` | `Source.Gameplay.GameplayScene` | Déclare les commandes de gameplay, les fenêtres de dialogue, les points d’entrée de menu et les enregistrements de persistance d’une scène de carte | [SceneMap.md](<SceneMap.md>) |
| `Source.MapActors.Teleporter` | `Source.MapActors.ConditionalActor` | Déclare les propriétés de direction d’escalier, de décalage, de son, de transition et de temporisation, ainsi que les nœuds de transfert par escalier et de carte choisie | [Teleporter.md](<Teleporter.md>) |
| `Source.MapActors.ConditionalActor` | `Source.MapActors.MotaActor` | Déclare la variable de condition, l’opérateur et la valeur de comparaison qui contrôlent la visibilité de l’acteur | [ConditionalActor.md](<ConditionalActor.md>) |