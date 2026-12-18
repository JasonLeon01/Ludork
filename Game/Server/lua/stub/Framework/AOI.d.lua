---@meta Framework.AOI

---@class LudorkServer.AOI
local AOI = {}

--- Create a grid with square cells of this positive, finite side length in map units.
---@param cellSize number
---@return LudorkServer.AOI
function AOI.New(cellSize) end

--- Insert or move one session. Coordinates round down to cells, including negative coordinates.
--- Each result lists other sessions in cells that entered or left this session's 3×3 neighborhood.
--- String and integer map IDs are distinct. No events are sent automatically.
---@param sessionId string
---@param mapId     string | integer
---@param x         number
---@param y         number
---@return string[] entered
---@return string[] left
function AOI:Update(sessionId, mapId, x, y) end

--- List other sessions in this cell and its eight neighbors on the same map, in unspecified order.
--- Unknown sessions return an empty array. The result can be passed to context:Multicast.
---@param sessionId string
---@return string[]
function AOI:Nearby(sessionId) end

--- Remove a session and return its former neighbors. Repeating removal returns an empty array.
---@param sessionId string
---@return string[] left
function AOI:Remove(sessionId) end

return AOI
