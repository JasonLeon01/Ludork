# Instanced Sprite Component

Use `Engine.InstancedSpriteComponent` to draw many sprites and identify each one during play. For example, one Actor can hold a row of trees and report which tree the player bumped into. The Actor can leave its own `texturePath` empty.

## Configure a group

1. In the Blueprint’s [component list](<Overview.md#configuration>), add **Instanced Sprite Component** and name it `Trees`. Select `Trees` to edit its members below the list. Each Actor can have one such group.
2. Choose an image for `texture`. This image is the atlas shared by all entries. Leave `material` empty for the default appearance or assign a [shared material](<../Materials.md#create-and-assign>).
3. Choose **Add Instance**. In `textureRect`, select a region of the atlas or use **×** to restore **Whole texture**. Each region must fit inside the image.
4. Set `position` in the Actor’s local pixels, where the sprite’s `origin` (measured from the top-left corner of the selected region) is placed. Set `rotation` in clockwise degrees, `scale` per axis (negative values mirror that axis) and `color` including alpha.
5. Right-click an entry to duplicate, delete or reorder it. With the list focused, use `Insert` to append, `Ctrl+D` or `Command+D` to duplicate, and `Delete` to remove the selection. Save the Blueprint and run **Export**.

The list numbers show drawing order. Later entries cover earlier ones. The group draws after the Actor’s main sprite in one draw call in the main colour pass. To draw a character between two rows of trees, put the rows on separate Actors and order their layers accordingly.

The group inherits the host’s hue, opacity and lighting weight. On ordinary maps with player cover enabled, only instances on higher layers whose transformed bounds intersect the player’s main sprite fade; each restores its own alpha once the player moves clear, and the host’s main sprite is checked separately. Composite worlds do not apply cover fading. Instances receive scene lighting, but do not cast shadows or appear in reflection captures.

When the host’s main sprite animates in the Blueprint or map preview, a matching group follows the same frame column. Use the same number of columns in both images, with no partial column. Give every instance an explicit `textureRect` with the same frame size and starting column as the host. Each instance keeps its own row. For a four-frame creature, for example, each body part can occupy a different row in a four-column atlas.

The preview leaves the group still if the layout differs or the host animation is off. Live Debug shows the frames reported by the game. To synchronise the group during play, update its rectangles from the host’s current frame in a Blueprint or Lua.

## Overrides and interaction

A child Blueprint can override members of the inherited group. In **Actor Info**, select the existing group to edit one placed Actor. Neither a map instance nor game code can add, replace or remove the component. You can still add, remove and edit the sprites inside it.

Editing `instances` replaces the entire list. Deleting the last entry keeps the component. The built-in type defaults to an empty list, so the declaring Blueprint omits `attrs.instances` and disables its reset button. Clearing an inherited list on a child Blueprint or map instance saves an explicit `[]` override. The list stays empty when the parent adds sprites. Reset the member to inherit the list again.

Changing `material` clears the previous material parameters. Set `materialParameters` on the component independently of the Actor’s material. A parameter you set on a different material stays with that material even if its value matches the one on the parent’s material.

If the material changes elsewhere while you are editing its parameters in **Actor Info**, the editor rejects the pending edit, alerts you and refreshes the panel. With several Actors selected, a change to any one of their materials cancels the whole edit. Check the current material before entering the value again.

The editor checks the group together with overrides on child Blueprints and placed Actors. If a smaller atlas would leave an overridden frame outside the image, adjust or reset that frame first. Export also checks groups declared in Lua class metadata, even if a Blueprint has no local components.

Set `collisionEnabled` on the Actor to block movement through the group. Each visible sprite occupies the cells its transformed bounding box covers, including transparent pixels. A gap between two trees stays clear if neither occupies that cell. Turn off collision for pickups that the player can walk over.

Use the [stable instance IDs](<../../Lua and Blueprint Scripting/Global and Core Modules/Core Modules/Engine/Gameplay Types.md#instancedspritecomponent>) from hit results or `getInstanceIds()` to change individual sprites. List numbers can shift when another entry is deleted. Lua and Blueprint nodes can animate a sprite by changing its texture rectangle.

Pass the exact group name, for example `Trees`, to **Find Component by Name**. Connect its `component` output to [**Cast To InstancedSpriteComponent**](<../../Lua and Blueprint Scripting/Blueprint Scripting/Execution Flow Events and Variables.md#typed-connections>). Connect `result` to **Is Valid Value** and to the `self` input of **Add Instance**. Use **IF** to run **Add Instance** only when the result is valid. Update the lookup if you rename the group.

For an unconnected `instance` or `instances` input on an add or update node, open the value editor and enter the frame coordinates in pixels. The target atlas is chosen at runtime.
