---@alias LudorkServer.AOIMapId string | integer
---@alias LudorkServer.AOIPosition {mapId: LudorkServer.AOIMapId, x: integer, y: integer}
---@alias LudorkServer.AOICell {sessions: table<string, boolean>, count: integer}
---@alias LudorkServer.AOIMap {cells: table<string, LudorkServer.AOICell>, count: integer}

---@class LudorkServer.AOIImpl
---@field cellSize  number
---@field maps      table<LudorkServer.AOIMapId, LudorkServer.AOIMap>
---@field positions table<string, LudorkServer.AOIPosition | nil>
local AOI = {}
AOI.__index = AOI

function AOI.New(cellSize)
    assert(
        type(cellSize) == "number" and cellSize > 0 and cellSize < math.huge, "Cell size must be positive and finite."
    )
    return setmetatable({ cellSize = cellSize, maps = {}, positions = {} }, AOI)
end

---@param value    number
---@param cellSize number
---@return integer
local function coordinate(value, cellSize)
    assert(type(value) == "number", "Coordinates must be numbers.")
    local index = math.tointeger(math.floor(value / cellSize))
    assert(index and index > math.mininteger and index < math.maxinteger, "Cell coordinate out of range.")
    return index
end

local function cellKey(x, y)
    return x .. "," .. y
end

---@param grid      LudorkServer.AOIImpl
---@param sessionId string
---@param center    LudorkServer.AOIPosition | nil
---@param exclude   LudorkServer.AOIPosition | nil
---@return string[]
local function neighbors(grid, sessionId, center, exclude)
    local result = {}
    if not center then
        return result
    end
    local map = grid.maps[center.mapId]
    if not map then
        return result
    end
    for x = center.x - 1, center.x + 1 do
        for y = center.y - 1, center.y + 1 do
            if not exclude or exclude.mapId ~= center.mapId
                or x < exclude.x - 1 or x > exclude.x + 1
                or y < exclude.y - 1 or y > exclude.y + 1 then
                local cell = map.cells[cellKey(x, y)]
                if cell then
                    for id in pairs(cell.sessions) do
                        if id ~= sessionId then
                            result[#result + 1] = id
                        end
                    end
                end
            end
        end
    end
    return result
end

local function remove(grid, sessionId, position)
    local map = grid.maps[position.mapId]
    local key = cellKey(position.x, position.y)
    local cell = map.cells[key]
    cell.sessions[sessionId] = nil
    cell.count = cell.count - 1
    if cell.count == 0 then
        map.cells[key] = nil
    end
    map.count = map.count - 1
    if map.count == 0 then
        grid.maps[position.mapId] = nil
    end
    grid.positions[sessionId] = nil
end

function AOI:Update(sessionId, mapId, x, y)
    assert(type(sessionId) == "string" and #sessionId > 0, "A session ID is required.")
    if type(mapId) ~= "string" then
        assert(type(mapId) == "number" and math.type(mapId) == "integer", "A string or integer map ID is required.")
        mapId = assert(math.tointeger(mapId))
    end
    local position = { mapId = mapId, x = coordinate(x, self.cellSize), y = coordinate(y, self.cellSize) }
    local previous = self.positions[sessionId]
    if previous and previous.mapId == mapId and previous.x == position.x and previous.y == position.y then
        return {}, {}
    end
    local entered = neighbors(self, sessionId, position, previous)
    local left = neighbors(self, sessionId, previous, position)
    if previous then
        remove(self, sessionId, previous)
    end
    local map = self.maps[mapId] or { cells = {}, count = 0 }
    self.maps[mapId] = map
    local key = cellKey(position.x, position.y)
    local cell = map.cells[key] or { sessions = {}, count = 0 }
    map.cells[key] = cell
    cell.sessions[sessionId] = true
    cell.count = cell.count + 1
    map.count = map.count + 1
    self.positions[sessionId] = position
    return entered, left
end

function AOI:Nearby(sessionId)
    return neighbors(self, sessionId, self.positions[sessionId], nil)
end

function AOI:Remove(sessionId)
    local previous = self.positions[sessionId]
    local left = neighbors(self, sessionId, previous, nil)
    if previous then
        remove(self, sessionId, previous)
    end
    return left
end

return AOI
