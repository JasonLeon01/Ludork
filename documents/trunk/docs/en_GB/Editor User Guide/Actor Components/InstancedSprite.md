# Instanced Sprite Component

Use `Engine.InstancedSpriteComponent` to draw many sprites and identify each one during play. For example, one Actor can hold a row of trees and report which tree the player bumped into. The Actor can leave its own `texturePath` empty.

## Configure a group

1. In the [Actor component list](<Overview.md#configuration>), add `instancedSpriteComp` to the Blueprint or open it in **Actor Info** for a placed Actor.
2. Choose an image for `texture`. This image is the atlas shared by all entries. Leave `material` empty for the default appearance or assign a [shared material](<../Materials.md#create-and-assign>).
3. Choose **Add Instance**. In `textureRect`, select a region of the atlas or use **×** to restore **Whole texture**. Each region must fit inside the image.
4. Set `position` in the Actor’s local pixels, where the sprite’s `origin` (measured from the top-left corner of the selected region) is placed. Set `rotation` in clockwise degrees, `scale` per axis (negative values mirror that axis) and `color` including alpha.
5. Right-click an entry to duplicate, delete or reorder it. With the list focused, use `Insert` to append, `Ctrl+D` or `Command+D` to duplicate, and `Delete` to remove the selection. Confirm the group, then save and run **Export**.

The list numbers show drawing order. Later entries cover earlier ones. The group draws after the Actor’s main sprite in one draw call in the main colour pass. To draw a character between two rows of trees, put the rows on separate Actors and order their layers accordingly.

The group inherits the host’s hue, opacity and lighting weight. On ordinary maps with player cover enabled, only instances on higher layers whose transformed bounds intersect the player’s main sprite fade; each restores its own alpha once the player moves clear, and the host’s main sprite is checked separately. Composite worlds do not apply cover fading. Instances receive scene lighting, but do not cast shadows or appear in reflection captures.

## Overrides and interaction

A child Blueprint inherits an omitted component. Defining its own component replaces the preset. **Actor Info** can also add a group to just one placed Actor. Map overrides inherit omitted members, but editing the list replaces the entire list. Removing the last entry keeps an explicit empty list. Use **−** on the overridden component to restore the Blueprint or remove a map-only group.

Set `collisionEnabled` on the Actor to block movement through the group. Each visible sprite occupies the cells its transformed bounding box covers, including transparent pixels. A gap between two trees stays clear if neither occupies that cell. Turn off collision for pickups that the player can walk over.

Use the [stable instance IDs](<../../Lua and Blueprint Scripting/Global and Core Modules/Core Modules/Engine/Gameplay Types.md#instancedspritecomponent>) from hit results or `getInstanceIds()` to change individual sprites. List numbers can shift when another entry is deleted. Lua and Blueprint nodes can animate a sprite by changing its texture rectangle.

For an unconnected `instance` or `instances` input on an add or update node, open the value editor and enter the frame coordinates in pixels. The target atlas is chosen at runtime.
