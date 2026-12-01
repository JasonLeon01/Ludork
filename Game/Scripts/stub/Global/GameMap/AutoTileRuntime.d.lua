---@meta Global.GameMap.AutoTileRuntime

---@class Global.GameMap.AutoTileRuntime.Module
local AutoTileRuntime = {}

---@param requests table<string, GlobalCore.TextureLoadRequest>
---@param path     string
---@param autoTile boolean
---@param priority integer
---@return GlobalCore.TextureLoadRequest
function AutoTileRuntime.RequestLayerTexture(requests, path, autoTile, priority) end

---@param texture sf.Texture | nil
---@return integer
function AutoTileRuntime.GetFrameCount(texture) end

return AutoTileRuntime
