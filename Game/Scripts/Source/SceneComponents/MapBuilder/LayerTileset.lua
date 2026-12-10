local Engine = require("Engine")
local Data = require("Global.Data")
local AutoTileRuntime = require("Global.GameMap.AutoTileRuntime")

local LayerTileset = {}
---@type sf.Texture | nil
local emptyTexture

function LayerTileset.Request(requests, key, priority)
    if key == "" then
        return Engine.Tileset.new()
    end
    local tileset = Data.GetTileset(key)
    AutoTileRuntime.RequestLayerTexture(requests, tileset.fileName, false, priority)
    return tileset
end

function LayerTileset.GetEmptyTexture()
    if emptyTexture == nil then
        local size = sf.Vector2u.new(1, 1)
        ---@cast size sf.Vector2u
        emptyTexture = sf.Texture.new(sf.Image.new(size, sf.Color.Transparent))
    end
    return emptyTexture
end

return LayerTileset
