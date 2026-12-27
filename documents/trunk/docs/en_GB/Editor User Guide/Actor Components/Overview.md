# Actor Components

In an Actor Blueprint, select **Actor** at the top of **Components** to edit the Actor’s variables. Select a component below it to edit just its members in the same space. All components appear directly below the root, including those that create child Actors.

| Component | Per Actor | Purpose |
|---|---|---|
| [Billboard Component](<Billboard.md>) | Up to one | Stack images and text above the Actor |
| [Light Component](<Light.md>) | Up to one | Move a point light with the Actor |
| [Emitter Component](<Emitter.md>) | Several | Position and control particle effects independently |
| [Instanced Sprite Component](<InstancedSprite.md>) | Up to one | Draw sprites from one atlas and identify each one on contact |
| [Child Actor Component](<ChildActor.md>) | Several | Spawn a child Actor at a local offset |

## Configuration

Choose **Add Component** and select a type. The editor uses the type name, for example `EmitterComponent`, and appends a number when needed. Names are case-sensitive and unique across all components of the Actor, including inherited ones. For example, name two emitters `Smoke` and `Sparks` to adjust each effect separately.

Right-click a component to open its menu. With focus in the component list, use `Ctrl+C` and `Ctrl+V` (`⌘C` and `⌘V` on macOS) to copy and paste. The copy includes inherited values. Pasting saves only the differences from the component type’s defaults in the destination project. Only those members have an active reset button. If the name is taken, pasting appends a suffix such as `_2`.

Right-clicking the Actor root or empty space disables **Copy**, **Rename** and **Delete**. Adding or pasting a second Light, Billboard or Instanced Sprite component is unavailable even if the first one is inherited.

- **Rename** (`F2`) updates matching overrides in child Blueprints and maps. Review scripts and graph inputs that refer to the old name as text. Existing saves can also refer to the old name.
- **Delete** (`Delete` or `Backspace`) removes the component. If child Blueprints or map instances override it, review the affected resources. Confirming removes those overrides as well. Undo in the declaring Blueprint restores the component and its overrides together. If a resource they reference has since moved or been deleted, restore it at its original location before retrying Undo.

## Inherited and instance values

Rename or delete a component in the Blueprint that declares it. Child Blueprints can override individual members. A placed Actor inherits those values until you override them in **Actor Info**. Select the root or an existing component there to edit its values. Only the Blueprint defines the list.

In the Blueprint that declares a component, setting a member to its type’s default removes that member from `attrs` and disables its reset button. This also applies to an empty value if the type explicitly declares it as the default. Without a declared default, a permitted `null` stays in the data.

In a child Blueprint or on a map instance, entering the inherited value for an ordinary member removes the override. For example, if the parent’s light radius is `16`, changing the child’s radius from `32` back to `16` makes it follow later changes to the parent. An empty list, a permitted `null` or cleared material parameters keep their override even when the parent is already empty. Use the member’s reset button to resume inheritance.

In the Blueprint editor, use **Open Material** on an Instanced Sprite component to edit the assigned shared material. If no material is assigned, **+** creates one. These buttons are unavailable in **Actor Info**.

In **Actor Info**, **Reset All** clears the instance’s Actor and component overrides. Save changes to the affected documents and run **Export** after editing a Blueprint.

For stored definitions see [component data](<../../Lua and Blueprint Scripting/Blueprint Scripting/Metadata Schema and Decorators.md#named-actor-components>). At runtime, use the [component API](<../../Lua and Blueprint Scripting/Global and Core Modules/Core Modules/Engine/Gameplay Types.md#component>) to find an existing component by name.
