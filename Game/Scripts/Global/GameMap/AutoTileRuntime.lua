local Engine = require("Engine")
local GlobalCore = require("GlobalCore")

local TextureManager = GlobalCore.TextureManager

local AutoTileRuntime = {}

---@param requests table<string, GlobalCore.TextureLoadRequest>
---@param path     string
---@param autoTile boolean
---@param priority integer
---@return GlobalCore.TextureLoadRequest
function AutoTileRuntime.RequestLayerTexture(requests, path, autoTile, priority)
    local key = autoTile and "autotile:" .. path or path
    local request = requests[key]
    if request == nil then
        request = autoTile and TextureManager.requestAutoTile(path, priority)
            or TextureManager.request(path, false, nil, false, priority)
        requests[key] = request
    end
    return request
end

---@param texture sf.Texture | nil
---@return integer
function AutoTileRuntime.GetFrameCount(texture)
    if texture == nil then
        return 1
    end
    local size = texture:getSize()
    local frames = Engine.GetCellSize() > 0 and math.floor(size.x / (3 * Engine.GetCellSize())) or 1
    return math.max(frames, 1)
end

return AutoTileRuntime
