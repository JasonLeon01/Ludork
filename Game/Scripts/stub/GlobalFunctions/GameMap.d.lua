---@meta GlobalFunctions.GameMap

--- Return the active map or composite world. Returns nil outside a map scene,
--- while its map is still being prepared or after the map has been released.
---@return GameMap | nil
function GameMap.GetCurrentGameMap() end

--- Read the layer switch on the active standalone map. Unknown layers raise an error.
---@param layerName string
---@return boolean visible
function GameMap.IsLayerVisible(layerName) end

--- Show or hide a layer on the active standalone map for this map instance.
--- Hidden layers do not draw, block movement or participate in spatial interactions.
--- Actors keep their individual visibility settings. Unknown layers raise an error.
---@param layerName string
---@param visible   boolean
function GameMap.SetLayerVisible(layerName, visible) end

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

return GameMap
