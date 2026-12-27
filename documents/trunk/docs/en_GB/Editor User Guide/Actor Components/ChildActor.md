# ChildActor Component

Every template includes [`Source.Components.ChildActorComponent`](<../../Lua and Blueprint Scripting/Source Classes/ChildActorComponent.md>). Each component can spawn one child Actor on the owner’s layer. For example, a guard can have two lanterns of the same class on opposite sides.

## Configuration

1. In the [component list](<Overview.md#configuration>), add **Child Actor Component** and give it a name such as `LeftLantern`.
2. Set `className` to the Actor class, for example `Data.Blueprints.Actors.Lantern`. An empty value spawns no child.
3. Set `relativePosition` in local pixels, for example `[-12, 0]`. Its default is `[0, 0]`.
4. For the other lantern, copy and paste the component, rename it `RightLantern` and set the offset to `[12, 0]`.

A chain of child classes cannot lead back to an ancestor. In Magic Tower, [`Enemy`](<../../Game Templates/Magic Tower/Source Classes/Enemy.md>) already has a `DamageText` component whose default class is [`Source.MapActors.EnemyDamageText`](<../../Game Templates/Magic Tower/Source Classes/EnemyDamageText.md>).
