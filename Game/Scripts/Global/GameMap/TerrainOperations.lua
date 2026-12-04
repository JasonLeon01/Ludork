local GlobalCore = require("GlobalCore")
local AutoTileRuntime = require("Global.GameMap.AutoTileRuntime")
local TerrainValue = require("Global.GameMap.TerrainValue")

local TextureManager = GlobalCore.TextureManager

local TerrainOperations = {}

---@param layer    Engine.TileLayer
---@param position sf.Vector2i
---@return boolean
local function isPositionInLayer(layer, position)
    local size = layer:getGridSize()
    return position.x >= 0 and position.y >= 0 and position.x < size.x and position.y < size.y
end

---@param layer         Engine.TileLayer
---@param autoTileIndex Global.GameMap.TerrainTileID
---@param autoTilePool  Engine.AutoTile[] | nil
---@return string | nil
---@return Engine.AutoTile[] | nil
local function resolveAutoTileID(layer, autoTileIndex, autoTilePool)
    if autoTileIndex == nil then
        return nil, autoTilePool
    elseif Class.isInstance(autoTileIndex, "string") then
        ---@cast autoTileIndex string
        return bool(autoTileIndex) and autoTileIndex or nil, autoTilePool
    end
    ---@cast autoTileIndex integer
    local autoTileKey = layer:getAutoTileKey(autoTileIndex)
    if autoTileKey ~= nil then
        return autoTileKey, autoTilePool
    end
    autoTilePool = autoTilePool or layer:getAutoTilePool()
    if autoTileIndex >= 0 and autoTileIndex < #autoTilePool then
        local autoTile = autoTilePool[autoTileIndex + 1]
        ---@cast autoTile Engine.AutoTile
        return autoTile.name, autoTilePool
    end
    return nil, autoTilePool
end

---@param layer    Engine.TileLayer
---@param position sf.Vector2i
---@return Global.GameMap.TerrainTileID
local function getTileID(layer, position)
    local autoTiles = layer:getAutoTiles()
    local row = autoTiles and autoTiles[position.y + 1] or nil
    local autoTileID = resolveAutoTileID(layer, row ~= nil and row[position.x + 1] or nil, nil)
    return autoTileID or layer:get(position)
end

---@param autoTiles Global.GameMap.TerrainTileID[][]
---@param size      sf.Vector2u
local function ensureAutoTileGrid(autoTiles, size)
    while #autoTiles < size.y do
        autoTiles[#autoTiles + 1] = {}
    end
    for _, row in ipairs(autoTiles) do
        ---@cast row Global.GameMap.TerrainTileID[] & { n: integer | nil }
        row.n = math.max(row.n or 0, size.x)
    end
end

---@param tilemap   Engine.Tilemap
---@param layerName string
---@param position  sf.Vector2i
---@return Global.GameMap.TerrainTileID
function TerrainOperations.GetTile(tilemap, layerName, position)
    local layer = tilemap:getLayer(layerName)
    if layer == nil or not isPositionInLayer(layer, position) then
        return nil
    end
    return getTileID(layer, position)
end

---@param tilemap   Engine.Tilemap
---@param layerName string
---@param tileID    Global.GameMap.TerrainTileID
---@return sf.Vector2i[]
function TerrainOperations.GetTilePositions(tilemap, layerName, tileID)
    local layer = tilemap:getLayer(layerName)
    if layer == nil then
        return {}
    end
    local terrainTileID = TerrainValue.Normalise(tileID)
    local positions = {}
    local size = layer:getGridSize()
    local autoTiles = layer:getAutoTiles()
    ---@type Engine.AutoTile[] | nil
    local autoTilePool = nil
    local terrainPosition = sf.Vector2i.new()
    ---@cast terrainPosition sf.Vector2i
    for y = 0, size.y - 1 do
        local row = autoTiles and autoTiles[y + 1] or nil
        for x = 0, size.x - 1 do
            local currentTileID
            currentTileID, autoTilePool = resolveAutoTileID(layer, row ~= nil and row[x + 1] or nil, autoTilePool)
            if currentTileID == nil then
                terrainPosition.x = x
                terrainPosition.y = y
                currentTileID = layer:get(terrainPosition)
            end
            if currentTileID == terrainTileID then
                positions[#positions + 1] = sf.Vector2i.new(x, y)
            end
        end
    end
    return positions
end

---@param layer             Engine.TileLayer
---@param autoTileResolver? fun(name: string): Engine.AutoTile | nil
---@param groups            Global.GameMap.TerrainEditing.Group[]
---@return Engine.TileLayerData | nil
---@return sf.Texture[]
---@return integer[]
function TerrainOperations.ApplyGroups(layer, autoTileResolver, groups)
    local data = layer:getData()
    local tiles = data.tiles
    local autoTiles = data.autoTiles or {}
    local size = layer:getGridSize()
    ensureAutoTileGrid(autoTiles, size)
    local keys = data.autoTileKeys or {}
    local pool = data.autoTilePool
    if not bool(keys) then
        for _, autoTile in ipairs(pool) do
            keys[#keys + 1] = autoTile.name
        end
    end
    local indices = {}
    for index, key in ipairs(keys) do
        indices[key] = index - 1
    end
    local textures = layer:getAutoTileTextures()
    local frameCounts = layer:getAutoTileFrameCounts()
    local usedAutoTiles = false
    local changed = false
    local tileCount = layer:getTilesetTileCount()
    for _, group in ipairs(groups) do
        local positions = {}
        local tile = group.tileID
        local autoTileIndex = nil
        for _, position in ipairs(group.positions) do
            local x, y = position.x, position.y
            if x >= 0 and x < size.x and y >= 0 and y < size.y then
                local staticTile = nil
                if Class.isInstance(tile, "string") then
                    ---@cast tile string
                    usedAutoTiles = true
                    autoTileIndex = indices[tile]
                    if autoTileIndex == nil then
                        if autoTileResolver == nil then
                            error("AutoTile resolver is not configured", 2)
                        end
                        local autoTile = autoTileResolver(tile)
                        if autoTile == nil then
                            error("Autotile '" .. tile .. "' not found", 2)
                        end
                        pool[#pool + 1] = autoTile
                        keys[#keys + 1] = tile
                        autoTileIndex = #pool - 1
                        indices[tile] = autoTileIndex
                    end
                elseif tile ~= nil then
                    ---@cast tile integer
                    if tile < 0 or tile >= tileCount then
                        error("Tile ID " .. tile .. " is out of range for layer '" .. layer:getName() .. "'", 2)
                    end
                    staticTile = tile
                end
                local tileRow = assert(tiles[y + 1])
                local autoTileRow = assert(autoTiles[y + 1])
                tileRow[x + 1] = staticTile
                autoTileRow[x + 1] = autoTileIndex
                positions[#positions + 1] = position
                changed = true
            end
        end
        group.positions = positions
    end
    if not changed then
        return nil, textures, frameCounts
    end
    if usedAutoTiles then
        for index = #textures + 1, #pool do
            textures[index] = TextureManager.requestAutoTile(pool[index].fileName):resolve()
        end
        for index = #frameCounts + 1, #textures do
            frameCounts[index] = AutoTileRuntime.GetFrameCount(textures[index])
        end
        data.autoTilePool = pool
        data.autoTileKeys = keys
    end
    data.tiles = tiles
    data.autoTiles = autoTiles
    return data, textures, frameCounts
end

return TerrainOperations
