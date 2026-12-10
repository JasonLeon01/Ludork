---@meta Source.SceneComponents.MapBuilder.LayerTileset

local LayerTileset = {}

---@param requests table<string, GlobalCore.TextureLoadRequest>
---@param key      string
---@param priority integer
---@return Engine.Tileset
function LayerTileset.Request(requests, key, priority) end

---@return sf.Texture
function LayerTileset.GetEmptyTexture() end

return LayerTileset
