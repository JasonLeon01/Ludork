---@meta Global.GameMap.TerrainEditing

---@class Global.GameMap.TerrainEditing.Group
---@field positions sf.Vector2i[]
---@field tileID    Global.GameMap.TerrainTileID

---@class Global.GameMap.TerrainEditing.Module
local TerrainEditing = {}

--- Replace changed terrain, invalidate passability, then notify the owner's subscriber.
---@param owner     Global.GameMap.TerrainChanges.Owner
---@param layerName string
---@param positions sf.Vector2i[]
---@param tileID    Global.GameMap.TerrainTileID
---@return sf.Vector2i[]
function TerrainEditing.SetTiles(owner, layerName, positions, tileID) end

---@param changes table<string, { position: sf.Vector2i, tileID: Global.GameMap.TerrainTileID }>
---@return Global.GameMap.TerrainEditing.Group[]
function TerrainEditing.GroupDestructions(changes) end

--- Replay saved changes in one layer replacement per affected layer.
---@param owner               Global.GameMap.TerrainChanges.Owner
---@param terrainDestructions table<string, table<string, { position: sf.Vector2i, tileID: Global.GameMap.TerrainTileID }>>
function TerrainEditing.ApplyDestructions(owner, terrainDestructions) end

return TerrainEditing
