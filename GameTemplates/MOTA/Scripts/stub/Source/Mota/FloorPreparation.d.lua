---@meta Source.Mota.FloorPreparation

---@class Source.Mota.FloorPreparation.Floor
---@field file       string
---@field read?      FileBatchJob
---@field data?      Global.GameMap.MapData
---@field requested? boolean
---@field requests   table<string, GlobalCore.TextureLoadRequest>
---@field tilemap?   Engine.Tilemap
---@field build?     Source.SceneComponents.SceneMapBuilder.ActorBatch

---@class Source.Mota.FloorPreparation
---@field private _current string | nil
---@field private _builder Source.SceneComponents.SceneMapBuilder
---@field private _floors  table<string, Source.Mota.FloorPreparation.Floor>
---@field private _warm    thread | nil
local FloorPreparation = {}

---@param builder Source.SceneComponents.SceneMapBuilder
---@return Source.Mota.FloorPreparation
function FloorPreparation.new(builder) end

---@param builder Source.SceneComponents.SceneMapBuilder
function FloorPreparation:init(builder) end

function FloorPreparation:clear() end

---@param current string
---@param maps    string[] | nil
function FloorPreparation:reset(current, maps) end

---@param current string
---@param maps    string[] | nil
function FloorPreparation:warm(current, maps) end

---@param file string
---@return Source.Mota.FloorPreparation.Floor | nil
function FloorPreparation:take(file) end

---@param floor     Source.Mota.FloorPreparation.Floor
---@param departing boolean
---@return Source.SceneComponents.SceneMapBuilder.PreparedEntry | nil
function FloorPreparation:advance(floor, departing) end

return FloorPreparation
