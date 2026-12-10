---@meta Source.PlayerBlueprint

local PlayerBlueprint = {}

---@param playerPath string
---@return Source.MapActors.Player.Player
function PlayerBlueprint.Create(playerPath) end

---@param player Engine.Actor
---@param position integer[]
function PlayerBlueprint.RestorePosition(player, position) end

return PlayerBlueprint
