---@meta Source.Mota.MapBuilder

---@class Source.SceneComponents.SingleFloorMapPreview
---@field visibilityRevision integer
---@field content            Source.SceneComponents.FloorMapPreview
---@field mapData            Global.GameMap.MapData

---@class Source.SceneComponents.WorldFloorMapPreview
---@field visibilityRevision integer
---@field mapData            Global.WorldGameMap.WorldMapData
---@field regions            table<string, Source.SceneComponents.FloorMapPreview>

---@alias Source.SceneComponents.FloorMapPreviewCacheEntry Source.SceneComponents.SingleFloorMapPreview | Source.SceneComponents.WorldFloorMapPreview

---@class Source.SceneComponents.FloorMapPreviewCondition
---@field value Source.GameInstance.RecordValue | nil

---@class Source.Mota.MapBuilder: Source.SceneComponents.SceneMapBuilder
---@field new                                         fun(): Source.Mota.MapBuilder
---@field _floorMapPreviews                           table<string, Source.SceneComponents.FloorMapPreviewCacheEntry>
---@field _floorMapPreviewConditions                  table<string, Source.SceneComponents.FloorMapPreviewCondition>
---@field _floorMapPreviewConditionRevision           integer
---@field private _TELEPOINT_MARKER_FILL_COLOUR       sf.Color
---@field private _TELEPOINT_MARKER_OUTLINE_THICKNESS number
local SceneMapBuilder = {}

function SceneMapBuilder:init() end

function SceneMapBuilder:clearFloorMapPreviewCache() end

--- Refresh the snapshot of variables used by cached static previews and return its revision.
---@param inst Source.GameInstance.GameInstance
---@return integer
function SceneMapBuilder:getFloorMapPreviewConditionRevision(inst) end

--- Apply conditions to static preview records without lifecycle events or live subscriptions.
---@param preview Source.SceneComponents.FloorMapPreview
---@param inst    Source.GameInstance.GameInstance
function SceneMapBuilder:applyFloorMapPreviewConditions(preview, inst) end

---@brief Build a floor teleporter preview texture.
---
--- - @param inst Current game instance.
--- - @param currentMap Current map path used to resolve extension-less map keys.
--- - @param mapKey Region map key.
--- - @param telepoint Telepoint tile position, in world coordinates for a world manifest.
--- - @param previewSize Preview texture size in pixels.
--- - @param previewScale Preview map scale.
--- - @param showTelepointMarker Whether to draw the selected telepoint marker.
--- - @return Preview texture. Loading and rendering errors are propagated.
---@param inst                Source.GameInstance.GameInstance
---@param currentMap          string | nil
---@param mapKey              string
---@param telepoint           sf.Vector2u
---@param previewSize         integer
---@param previewScale        number
---@param showTelepointMarker boolean
---@param activeMap           GameMap | nil                    Current live map supplying visibility and terrain invalidation.
---@return sf.Texture
function SceneMapBuilder:buildFloorMapPreview(
    inst, currentMap, mapKey, telepoint, previewSize, previewScale, showTelepointMarker, activeMap
) end

return SceneMapBuilder
