local TerrainOperations = require("Global.GameMap.TerrainOperations")
local TerrainChanges = require("Global.GameMap.TerrainChanges")
local TerrainValue = require("Global.GameMap.TerrainValue")

local TerrainEditing = {}

---@param owner     Global.GameMap.TerrainChanges.Owner
---@param layerName string
---@param groups    Global.GameMap.TerrainEditing.Group[]
local function applyGroups(owner, layerName, groups)
    local layer = owner:getTilemap():getLayer(layerName)
    if layer == nil or not bool(groups) then
        return false
    end
    local data, textures, frameCounts = TerrainOperations.ApplyGroups(layer, owner._autoTileResolver, groups)
    if data == nil then
        return false
    end
    owner:_replaceTerrainLayer(layerName, layer, data, textures, frameCounts)
    owner:markPassabilityDirty()
    local previous = layer
    for _, group in ipairs(groups) do
        if bool(group.positions) then
            TerrainChanges.Publish(owner, layerName, group.positions, group.tileID, previous)
            previous = assert(owner:getTilemap():getLayer(layerName))
        end
    end
    return true
end

function TerrainEditing.SetTiles(owner, layerName, positions, tileID)
    local group = { positions = positions, tileID = TerrainValue.Normalise(tileID) }
    if bool(positions) and applyGroups(owner, layerName, { group }) then
        return group.positions
    end
    return {}
end

function TerrainEditing.GroupDestructions(changes)
    ---@type Global.GameMap.TerrainEditing.Group[]
    local groups = {}
    for _, change in pairs(changes) do
        local tileID = TerrainValue.Normalise(change.tileID)
        local group = groups[#groups]
        if group == nil or group.tileID ~= tileID then
            group = { positions = {}, tileID = tileID }
            groups[#groups + 1] = group
        end
        group.positions[#group.positions + 1] = change.position
    end
    return groups
end

function TerrainEditing.ApplyDestructions(owner, terrainDestructions)
    for layerName, changes in pairs(terrainDestructions) do
        applyGroups(owner, layerName, TerrainEditing.GroupDestructions(changes))
    end
end

return TerrainEditing
