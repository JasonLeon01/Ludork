---@meta GlobalFunctions.GameMap

---@brief Find an actor by tag on the current map.
---
--- - @param tag The tag to search for.
--- - @return The matching actor, or nil if not found.
---@param tag string
---@return Engine.Actor | nil
function GameMap.GetActorByTag(tag) end

---@brief Get all actors on the current map.
---
--- - @return A flat list of all actors across all layers.
---@return Engine.Actor[]
function GameMap.GetAllActors() end

---@brief Get the primary player from the current scene.
---
--- - @return The primary Player instance, or nil if no active game scene.
---@return Source.MapActors.Player.Player | nil
function GameMap.GetPlayer() end

---@brief Get the tile position in front of the player.
---
--- - @return The tile position in front of the player, or nil if no active player exists.
---@return sf.Vector2i | nil
function GameMap.GetPlayerFrontPosition() end

return GameMap
