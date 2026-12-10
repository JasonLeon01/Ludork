local Engine = require("Engine")
local GameMap = require("Global.GameMap")
local WorldGeometry = require("Global.WorldGeometry")
local PathPreviewComponent = require("Global.Components.PathPreviewComponent")
local PathRouteState = require("Global.Components.PathRouteState")
local Data = require("Global.Data")
local FloorMapPreview = require("Source.SceneComponents.FloorMapPreview")
local MapClickAutoPath = require("Source.SceneComponents.MapClickAutoPath")
local MovementDangerPreviewComponent = require("Source.SceneComponents.MovementDangerPreviewComponent")
local MovementDangerState = require("Source.SceneComponents.MovementDangerState")
local MapConstants = require("Source.Configs.MapConstants")
local WorldActorRecords = require("Source.SceneComponents.MapBuilder.WorldActorRecords")
local MapBuilder = require("Source.SceneComponents.MapBuilder")

local DAMAGE_TEXT_CONFIG = "Global/DamageText"
local DAMAGE_TEXT_SPEED_CURVE = "Global/DamageTextSpeed"

---@class (partial) Source.Mota.MapBuilder
local SceneMapBuilder = {
    _TELEPOINT_MARKER_FILL_COLOUR = sf.Color.new(0, 255, 0, 64),
    _TELEPOINT_MARKER_OUTLINE_THICKNESS = 2.0,
}

function SceneMapBuilder:init()
    self._floorMapPreviews = {}
    self._floorMapPreviewConditions = {}
    self._floorMapPreviewConditionRevision = 0
end

function SceneMapBuilder:clearFloorMapPreviewCache()
    Data.ClearActorPreviewCache()
    self._floorMapPreviews = {}
    self._floorMapPreviewConditions = {}
    self._floorMapPreviewConditionRevision = self._floorMapPreviewConditionRevision + 1
end

function SceneMapBuilder:getFloorMapPreviewConditionRevision(inst)
    local variables = inst:getVariables()
    local changed = false
    for name, condition in pairs(self._floorMapPreviewConditions) do
        if condition.value ~= variables[name] then
            condition.value = variables[name]
            changed = true
        end
    end
    if changed then
        self._floorMapPreviewConditionRevision = self._floorMapPreviewConditionRevision + 1
    end
    return self._floorMapPreviewConditionRevision
end

function SceneMapBuilder:applyFloorMapPreviewConditions(preview, inst)
    local variables = inst:getVariables()
    preview:applyConditions(variables)
    for name in pairs(preview:getConditionVariables()) do
        self._floorMapPreviewConditions[name] = { value = variables[name] }
    end
end

function SceneMapBuilder:buildFloorMapPreview(
    inst, currentMap, mapKey, telepoint, previewSize, previewScale, showTelepointMarker, activeMap
)
    self:getFloorMapPreviewConditionRevision(inst)
    local mapPath = self:resolveMapPath(mapKey, currentMap)
    local isCurrentMap = currentMap ~= nil and mapPath == self:resolveMapPath(currentMap, nil)
    local visibilityRevision = isCurrentMap and activeMap ~= nil and activeMap:getVisibilityRevision() or 0
    local cached = self._floorMapPreviews[mapPath]
    if cached ~= nil and cached.visibilityRevision ~= visibilityRevision then
        self._floorMapPreviews[mapPath] = nil
    end
    if self._floorMapPreviews[mapPath] == nil then
        local resolvedPath, mapData = self:loadMapData(mapPath, currentMap)
        mapPath = resolvedPath
        if mapData.type == MapConstants.WORLD_MAP_TYPE then
            ---@cast mapData Global.WorldGameMap.WorldMapData
            self._floorMapPreviews[mapPath] = {
                mapData = mapData,
                regions = {},
                visibilityRevision = visibilityRevision,
            }
        else
            ---@cast mapData Global.GameMap.MapData
            local tilemap = nil
            if isCurrentMap and activeMap ~= nil and not activeMap:isWorldMap() then
                local layers = {}
                for _, name in ipairs(activeMap:getTilemap():getLayerNameList()) do
                    local layer = assert(activeMap:getTilemap():getLayer(name))
                    layers[#layers + 1] = layer:rebuild(
                        layer:getData(), layer:getAutoTileTextures(), layer:getAutoTileFrameCounts()
                    )
                end
                tilemap = Engine.Tilemap.new(layers)
            end
            local copiedTerrain = tilemap ~= nil
            tilemap = tilemap
                or MapBuilder.GenerateTilemap(mapData.layers, mapData.layerOrder, mapData.width, mapData.height)
            local content = FloorMapPreview.new(tilemap, mapData, {
                addedActors = inst:getAddedActors(mapPath),
                actorPositions = inst:getActorPositions(mapPath),
                destroyedActors = inst:getDestroyedActors(mapPath),
                excludedActors = {},
            })
            local hideDisconnectedRegions = GameMap.HideDisconnectedRegions
            if isCurrentMap and activeMap ~= nil then
                hideDisconnectedRegions = activeMap:getHideDisconnectedRegions()
            end
            content:setHideDisconnectedRegions(hideDisconnectedRegions)
            if not copiedTerrain then
                content:applyTerrainDestructions(inst:getTerrainDestructions(mapPath))
            end
            self._floorMapPreviews[mapPath] = {
                content = content,
                mapData = mapData,
                visibilityRevision = visibilityRevision,
            }
        end
    end
    local scale = previewScale > 0.0 and previewScale or 1.0
    local targetSize = sf.Vector2u.new(previewSize, previewSize)
    ---@cast targetSize sf.Vector2u
    local target = sf.RenderTexture.new(targetSize)
    target:clear(sf.Color.Transparent)
    local viewSize = sf.Vector2f.new(previewSize / scale, previewSize / scale)
    local mapPixelSize = sf.Vector2f.new(
        self._floorMapPreviews[mapPath].mapData.width * Engine.GetCellSize(),
        self._floorMapPreviews[mapPath].mapData.height * Engine.GetCellSize()
    )
    local centre = sf.Vector2f.new(
        mapPixelSize.x >= viewSize.x and viewSize.x / 2.0 or mapPixelSize.x / 2.0,
        mapPixelSize.y >= viewSize.y and viewSize.y / 2.0 or mapPixelSize.y / 2.0
    )
    local telepointCentre = sf.Vector2f.new(
        (telepoint.x + 0.5) * Engine.GetCellSize(), (telepoint.y + 0.5) * Engine.GetCellSize()
    )
    local halfView = viewSize / 2.0
    if telepointCentre.x < centre.x - halfView.x or telepointCentre.x > centre.x + halfView.x
        or telepointCentre.y < centre.y - halfView.y or telepointCentre.y > centre.y + halfView.y then
        centre = telepointCentre
    end
    centre.x = mapPixelSize.x >= viewSize.x and math.clamp(centre.x, halfView.x, mapPixelSize.x - halfView.x)
        or mapPixelSize.x / 2.0
    centre.y = mapPixelSize.y >= viewSize.y and math.clamp(centre.y, halfView.y, mapPixelSize.y - halfView.y)
        or mapPixelSize.y / 2.0
    target:setView(sf.View.new(centre, viewSize))
    local states = Engine.CanvasRenderStates()
    local preview = self._floorMapPreviews[mapPath]
    if preview.mapData.type == MapConstants.WORLD_MAP_TYPE then
        ---@cast preview Source.SceneComponents.WorldFloorMapPreview
        ---@cast preview.mapData Global.WorldGameMap.WorldMapData
        local visibleLeft = math.floor((centre.x - halfView.x) / Engine.GetCellSize())
        local visibleTop = math.floor((centre.y - halfView.y) / Engine.GetCellSize())
        local visibleRight = math.ceil((centre.x + halfView.x) / Engine.GetCellSize())
        local visibleBottom = math.ceil((centre.y + halfView.y) / Engine.GetCellSize())
        local visibleRect = {
            x = visibleLeft,
            y = visibleTop,
            width = visibleRight - visibleLeft,
            height = visibleBottom - visibleTop,
        }
        local movedActors = WorldActorRecords.CollectMoved(preview.mapData, inst, mapPath)
        local movedActorTags = {}
        for _, actorRecord in ipairs(movedActors) do
            movedActorTags[#movedActorTags + 1] = actorRecord.tag
        end
        for _, region in ipairs(preview.mapData.regions) do
            if WorldGeometry.RectIntersects(region, visibleRect) then
                if preview.regions[region.path] == nil then
                    local _, regionData = self:loadMapData(region.path, mapPath)
                    assert(
                        regionData.type ~= MapConstants.WORLD_MAP_TYPE,
                        "World preview child cannot be a world manifest: " .. region.path
                    )
                    ---@cast regionData Global.GameMap.MapData
                    local persistedActors = {}
                    for _, actorRecord in ipairs(WorldActorRecords.SelectAdded(preview.mapData, inst, mapPath, region)) do
                        ---@type Source.GameInstance.AddedActorRecord
                        local localRecord = copy(actorRecord)
                        local localX = actorRecord.position.x - region.x
                        local localY = actorRecord.position.y - region.y
                        ---@cast localX integer
                        ---@cast localY integer
                        local localPosition = sf.Vector2i.new(localX, localY)
                        ---@cast localPosition sf.Vector2i
                        localRecord.position = localPosition
                        persistedActors[#persistedActors + 1] = localRecord
                    end
                    for _, actorRecord in ipairs(self:selectWorldMovedActors(movedActors, region)) do
                        ---@type Source.GameInstance.AddedActorRecord
                        local localRecord = copy(actorRecord)
                        local localX = actorRecord.position.x - region.x
                        local localY = actorRecord.position.y - region.y
                        ---@cast localX integer
                        ---@cast localY integer
                        local localPosition = sf.Vector2i.new(localX, localY)
                        ---@cast localPosition sf.Vector2i
                        localRecord.position = localPosition
                        persistedActors[#persistedActors + 1] = localRecord
                    end
                    local localActorPositions = {}
                    for tag, position in pairs(inst:getActorPositions(mapPath)) do
                        local localX = position.x - region.x
                        local localY = position.y - region.y
                        ---@cast localX integer
                        ---@cast localY integer
                        localActorPositions[tag] = sf.Vector2i.new(localX, localY)
                    end
                    local tilemap = MapBuilder.GenerateTilemap(
                        regionData.layers, regionData.layerOrder, regionData.width, regionData.height
                    )
                    local content = FloorMapPreview.new(tilemap, regionData, {
                        addedActors = persistedActors,
                        actorPositions = localActorPositions,
                        destroyedActors = inst:getDestroyedActors(mapPath),
                        excludedActors = movedActorTags,
                    })
                    content:setHideDisconnectedRegions(false)
                    content:applyTerrainDestructions(inst:getTerrainDestructions(region.path))
                    preview.regions[region.path] = content
                end
                local regionStates = Engine.CanvasRenderStates()
                regionStates.transform:translate(
                    sf.Vector2f.new(region.x * Engine.GetCellSize(), region.y * Engine.GetCellSize())
                )
                self:applyFloorMapPreviewConditions(preview.regions[region.path], inst)
                preview.regions[region.path]:drawMapContent(target, regionStates)
            end
        end
    else
        ---@cast preview Source.SceneComponents.SingleFloorMapPreview
        local observer = sf.Vector2i.new(telepoint.x, telepoint.y)
        ---@cast observer sf.Vector2i
        if isCurrentMap then
            observer = inst:getPlayer():getMapCell()
        end
        preview.content:setVisibilityObserver(observer)
        self:applyFloorMapPreviewConditions(preview.content, inst)
        preview.content:drawMapContent(target, states)
    end
    if showTelepointMarker then
        local marker = sf.RectangleShape.new(sf.Vector2f.new(Engine.GetCellSize(), Engine.GetCellSize()))
        marker:setPosition(sf.Vector2f.new(telepoint.x * Engine.GetCellSize(), telepoint.y * Engine.GetCellSize()))
        marker:setFillColor(SceneMapBuilder._TELEPOINT_MARKER_FILL_COLOUR)
        marker:setOutlineColor(sf.Color.Green)
        marker:setOutlineThickness(SceneMapBuilder._TELEPOINT_MARKER_OUTLINE_THICKNESS)
        target:draw(marker, states)
    end
    target:display()
    local result = sf.Texture.new(targetSize)
    result:update(target:getTexture())
    result:setSmooth(false)
    return result
end

---@param gameMap GameMap
---@diagnostic disable-next-line: unused
function SceneMapBuilder:_configureInteractiveMap(gameMap)
    local pathRouteState = PathRouteState.new()
    local movementDangerState = MovementDangerState.new(gameMap)
    gameMap:addComponent(movementDangerState)
    gameMap:addComponent(MovementDangerPreviewComponent.new(gameMap, movementDangerState))
    gameMap:addComponent(MapClickAutoPath.new(gameMap, pathRouteState, movementDangerState))
    gameMap:addComponent(PathPreviewComponent.new(gameMap, pathRouteState))
    gameMap:setDamageTextConfig(Data.GetPlainTextConfig(DAMAGE_TEXT_CONFIG))
    gameMap:setDamageTextSpeedCurve(Data.GetCurve(DAMAGE_TEXT_SPEED_CURVE))
end

return class(SceneMapBuilder, MapBuilder)
