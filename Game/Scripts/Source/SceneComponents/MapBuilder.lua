local cjson = require("cjson")
local Engine = require("Engine")
local GameMap = require("Global.GameMap")
local AutoTileRuntime = require("Global.GameMap.AutoTileRuntime")
local WorldGeometry = require("Global.WorldGeometry")
local PathPreviewComponent = require("Global.Components.PathPreviewComponent")
local PathRouteState = require("Global.Components.PathRouteState")
local Data = require("Global.Data")
local FloorMapPreview = require("Source.SceneComponents.FloorMapPreview")
local MapPath = require("Global.Utils.MapPath")
local MapClickAutoPath = require("Source.SceneComponents.MapClickAutoPath")
local MovementDangerPreviewComponent = require("Source.SceneComponents.MovementDangerPreviewComponent")
local MovementDangerState = require("Source.SceneComponents.MovementDangerState")
local WorldDirectoryValidator = require("Source.SceneComponents.WorldDirectoryValidator")
local MapDataParser = require("Source.SceneComponents.MapBuilder.MapDataParser")
local WorldActorRecords = require("Source.SceneComponents.MapBuilder.WorldActorRecords")
local MapBuilderWorldActors = require("Source.SceneComponents.MapBuilder.WorldActors")
local MapBuilderWorldRegion = require("Source.SceneComponents.MapBuilder.WorldRegion")
local MapBuilderWorldTiles = require("Source.SceneComponents.MapBuilder.WorldTiles")
local MapConstants = require("Source.Configs.MapConstants")
local MapDisplayName = require("Source.Utils.MapDisplayName")

local ResourceFileConstants = Engine.ResourceFileConstants

local DAMAGE_TEXT_CONFIG = "Global/DamageText"
local DAMAGE_TEXT_SPEED_CURVE = "Global/DamageTextSpeed"
local MAP_ENTRY_WORK_SECONDS = 0.032
---@class (partial) Source.SceneComponents.SceneMapBuilder
local SceneMapBuilder = {
    _TELEPOINT_MARKER_FILL_COLOUR = sf.Color.new(0, 255, 0, 64),
    _TELEPOINT_MARKER_OUTLINE_THICKNESS = 2.0
}

---@param data integer[] | nil
---@return sf.Color
function SceneMapBuilder.BuildAmbientLight(data)
    local values = data or { 255, 255, 255, 255 }
    ---@diagnostic disable-next-line: param-type-mismatch, the map schema supplies three or four colour channels
    return sf.Color.new(table.unpack(values))
end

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

---@diagnostic disable-next-line: unused
function SceneMapBuilder:resolveMapPath(mapPath, currentMap)
    local candidates = MapDataParser.GetPathCandidates(mapPath, currentMap)
    for _, candidate in ipairs(candidates) do
        if Engine.dataExists(SceneMapBuilder.GetMapDataPath(candidate)) then
            return candidate
        end
    end
    if bool(candidates) then
        return candidates[1]
    end
    return MapPath.Normalise(mapPath)
end

function SceneMapBuilder:loadMapData(mapPath, currentMap)
    local resolvedPath = self:resolveMapPath(mapPath, currentMap)
    local _, extension = os.path.splitext(resolvedPath)
    assert(extension:lower() == ResourceFileConstants.DATA_EXTENSION, "Unsupported map data format: " .. resolvedPath)
    local isWorldManifest = MapDataParser.IsWorldManifest(resolvedPath)
    if isWorldManifest then
        WorldDirectoryValidator.Validate(MapDataParser.DATA_ROOT, resolvedPath)
    end
    local data = Engine.loadData(SceneMapBuilder.GetMapDataPath(resolvedPath))
    ---@cast data table
    if isWorldManifest then
        assert(data.type == MapConstants.WORLD_MAP_TYPE, "_world.json must declare type as worldMap: " .. resolvedPath)
        MapDataParser.NormaliseWorld(data, resolvedPath)
        ---@cast data Global.WorldGameMap.WorldMapData
        MapDisplayName.Store(resolvedPath, data.worldName)
        return resolvedPath, data
    end
    assert(
        data.type ~= MapConstants.WORLD_MAP_TYPE,
        "worldMap data must use the fixed _world.json filename: " .. resolvedPath
    )
    ---@cast data Global.GameMap.SerializedMapData
    local map = MapDataParser.NormaliseMap(data, SceneMapBuilder.BuildAmbientLight)
    MapDisplayName.Store(resolvedPath, map.mapName)
    return resolvedPath, map
end

---@param resolvedPath string
---@return string | nil
local function worldManifestForPath(resolvedPath)
    if MapDataParser.IsWorldManifest(resolvedPath) then
        return resolvedPath
    end
    local parent = os.path.dirname(resolvedPath)
    if bool(parent) then
        local candidate = MapPath.Normalise(os.path.join(parent, MapConstants.WORLD_MANIFEST_FILE))
        if Engine.dataExists(SceneMapBuilder.GetMapDataPath(candidate)) then
            return candidate
        end
    end
    return nil
end

function SceneMapBuilder:resolveMapDestination(mapPath, currentMap, position)
    local resolvedPath = self:resolveMapPath(mapPath, currentMap)
    local worldManifestPath = worldManifestForPath(resolvedPath)
    if worldManifestPath == nil then
        return resolvedPath, position, false, nil
    end
    local manifestFile, manifest = self:loadMapData(worldManifestPath, currentMap)
    ---@cast manifest Global.WorldGameMap.WorldMapData
    if resolvedPath == manifestFile then
        if position ~= nil then
            local worldBounds = { x = 0, y = 0, width = manifest.width, height = manifest.height }
            assert(
                WorldGeometry.RectContainsPosition(worldBounds, position),
                "World destination is outside world bounds: " .. manifestFile
            )
        end
        return manifestFile, position, false, nil
    end
    for _, region in ipairs(manifest.regions) do
        if region.path == resolvedPath then
            if position == nil then
                return manifestFile, nil, true, region
            end
            local childBounds = { x = 0, y = 0, width = region.width, height = region.height }
            assert(
                WorldGeometry.RectContainsPosition(childBounds, position),
                "World child destination is outside the child map: " .. resolvedPath
            )
            local worldPosition = sf.Vector2i.new(position.x + region.x, position.y + region.y)
            ---@cast worldPosition sf.Vector2i
            return manifestFile, worldPosition, true, region
        end
    end
    error("World child map is not placed in its manifest: " .. resolvedPath, 2)
end

function SceneMapBuilder.GetMapDataPath(mapPath)
    return MapDataParser.GetDataPath(mapPath)
end

function SceneMapBuilder.GenerateTilemap(data, layerOrder, width, height)
    local mapWidth = width
    local mapHeight = height
    local layerDataList = {}
    ---@type table<string, GlobalCore.TextureLoadRequest>
    local requests = {}
    for _, layerKey in ipairs(layerOrder) do
        local layerData = data[layerKey]
        local name = layerData.layerName
        local layerTileset = Data.GetTileset(layerData.layerTileset)
        AutoTileRuntime.RequestLayerTexture(requests, layerTileset.fileName, false, 0)
        local layerTiles = layerData.tiles
        local tiles = {}
        for y = 1, mapHeight do
            local row = { n = mapWidth }
            local rawTileRow = assert(layerTiles[y], "Map tile grid row is missing")
            for x = 1, mapWidth do
                local tile = rawTileRow[x]
                if tile ~= cjson.null then
                    row[x] = tile
                end
            end
            tiles[y] = row
        end

        local rawAutoTiles = layerData.autoTiles
        local autoTilePool = {}
        local autoTileIndexByKey = {}
        local autoTileGrid = {}
        if rawAutoTiles ~= nil then
            for y = 1, mapHeight do
                local row = { n = mapWidth }
                local rawRow = rawAutoTiles[y]
                for x = 1, mapWidth do
                    local cell = rawRow ~= nil and rawRow[x] or nil
                    local cellIndex = Class.isInstance(cell, "number") and math.tointeger(cell) or nil
                    if Class.isInstance(cell, "string") then
                        ---@cast cell string
                        if bool(cell) and Data.HasAutoTile(cell) then
                            if autoTileIndexByKey[cell] == nil then
                                local autoTile = Data.GetAutoTile(cell)
                                AutoTileRuntime.RequestLayerTexture(requests, autoTile.fileName, true, 0)
                                autoTilePool[#autoTilePool + 1] = autoTile
                                autoTileIndexByKey[cell] = #autoTilePool - 1
                            end
                            row[x] = autoTileIndexByKey[cell]
                        end
                    elseif cellIndex ~= nil and cellIndex >= 0 and cellIndex < #autoTilePool then
                        row[x] = cellIndex
                    end
                end
                autoTileGrid[y] = row
            end
        else
            for y = 1, mapHeight do
                local row = { n = mapWidth }
                autoTileGrid[y] = row
            end
        end

        local autoTileKeys = {}
        for key, index in pairs(autoTileIndexByKey) do
            autoTileKeys[index + 1] = key
        end
        local tileLayerData = Engine.TileLayerData.new(
            name, layerTileset, tiles, autoTileGrid, autoTilePool, autoTileKeys, tostring(layerData.material or "")
        )
        tileLayerData.layerTilesetKey = layerData.layerTileset
        layerDataList[#layerDataList + 1] = tileLayerData
    end
    local mapLayers = {}
    for _, tileLayerData in ipairs(layerDataList) do
        local autoTileTextures = {}
        local autoTileFrameCounts = {}
        for index, entry in ipairs(tileLayerData.autoTilePool) do
            local texture = AutoTileRuntime.RequestLayerTexture(requests, entry.fileName, true, 0):resolve()
            autoTileTextures[index] = texture
            autoTileFrameCounts[index] = AutoTileRuntime.GetFrameCount(texture)
        end
        mapLayers[#mapLayers + 1] = Engine.TileLayer.new(
            tileLayerData, requests[tileLayerData.layerTileset.fileName]:resolve(), autoTileTextures,
            autoTileFrameCounts
        )
    end
    return Engine.Tilemap.new(mapLayers)
end

function SceneMapBuilder.GenerateActors(data, checkpoint)
    local classVarChanges = data.BPClassVarChanged
    local actors = {}
    for _, layerName in ipairs(data.layerOrder) do
        local layerActors = {}
        actors[layerName] = layerActors
        for _, actorData in ipairs(data.actors[layerName] or {}) do
            if checkpoint ~= nil then
                checkpoint()
            end
            local actorChanges = nil
            if classVarChanges ~= nil then
                actorChanges = classVarChanges[tostring(actorData.tag or "")]
            end
            local actor = Data.GenActorFromData(actorData, layerName, actorChanges)
            if actor ~= nil then
                layerActors[#layerActors + 1] = actor
            end
        end
    end
    return actors
end

---@async
function SceneMapBuilder:prepareInitialMap(mapPath, workSeconds)
    local resolved = self:resolveMapPath(mapPath, mapPath)
    if worldManifestForPath(resolved) ~= nil then
        return nil
    end

    local budget = workSeconds or MAP_ENTRY_WORK_SECONDS
    local deadline = perfCounter() + budget
    local function checkpoint()
        if perfCounter() >= deadline then
            asyncio.sleep(0.0)
            deadline = perfCounter() + budget
        end
    end

    local file, data = self:loadMapData(resolved, mapPath)
    assert(data.type ~= MapConstants.WORLD_MAP_TYPE)
    ---@cast data Global.GameMap.MapData
    checkpoint()
    local tilemap = SceneMapBuilder.GenerateTilemap(data.layers, data.layerOrder, data.width, data.height)
    local actors = SceneMapBuilder.GenerateActors(data, checkpoint)
    checkpoint()
    return { file = file, data = data, actors = actors, tilemap = tilemap }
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

---@diagnostic disable-next-line: unused
function SceneMapBuilder:generateGameMap(data, camera, emitCreateEvents, previewOnly, tilemap, preparedActors)
    if emitCreateEvents == nil then
        emitCreateEvents = true
    end
    tilemap = tilemap or SceneMapBuilder.GenerateTilemap(data.layers, data.layerOrder, data.width, data.height)
    local result = GameMap.new(data.mapName, tilemap, camera, previewOnly)
    result:setAutoTileResolver(Data.GetAutoTile)
    if not previewOnly then
        self:_configureInteractiveMap(result)
        result:setAmbientLight(data.ambientLight)
    end
    local actors = preparedActors or SceneMapBuilder.GenerateActors(data)
    result:beginActorBatch()
    for _, layerName in ipairs(data.layerOrder) do
        for _, actor in ipairs(actors[layerName]) do
            result:spawnActor(actor, layerName, false)
        end
    end
    result:endActorBatch()
    if emitCreateEvents then
        result:initialiseActorsAndComponents()
    end
    return result
end

---@diagnostic disable-next-line: unused
function SceneMapBuilder:applyAddedActors(gameMap, addedActors, emitCreateEvents)
    if not bool(addedActors) then
        return
    end
    if emitCreateEvents == nil then
        emitCreateEvents = true
    end
    ---@type table<string, Engine.Actor>
    local actorsByTag = {}
    for _, actor in ipairs(gameMap:getAllActors()) do
        local actorTag = actor:getMapTag()
        if actorTag ~= nil and actorsByTag[actorTag] == nil then
            actorsByTag[actorTag] = actor
        end
    end
    local addedAny = false
    gameMap:beginActorBatch()
    for _, actorRecord in ipairs(addedActors) do
        if actorsByTag[actorRecord.tag] == nil then
            local actor = Data.GenActorFromClassPath(actorRecord.bp, actorRecord.tag, actorRecord.classVarChanges)
            if actor ~= nil then
                actor:setMapPosition(sf.Vector2f.new(actorRecord.position:unpack()))
                gameMap:spawnActor(actor, actorRecord.layer, false)
                self:indexActorTreeByTag(actorsByTag, actor)
                addedAny = true
            end
        end
    end
    gameMap:endActorBatch()
    if addedAny and emitCreateEvents then
        gameMap:initialiseActorsAndComponents()
    end
end

function SceneMapBuilder:applyPersistentState(gameMap, inst, mapFile)
    gameMap:applyTerrainDestructions(inst:getTerrainDestructions(mapFile))
    self:applyAddedActors(gameMap, inst:getAddedActors(mapFile), false)
    gameMap:applyActorPositions(inst:getActorPositions(mapFile))
    gameMap:removeActorsByTags(inst:getDestroyedActors(mapFile))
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
                visibilityRevision = visibilityRevision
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
                or SceneMapBuilder.GenerateTilemap(mapData.layers, mapData.layerOrder, mapData.width, mapData.height)
            local content = FloorMapPreview.new(tilemap, mapData, {
                addedActors = inst:getAddedActors(mapPath),
                actorPositions = inst:getActorPositions(mapPath),
                destroyedActors = inst:getDestroyedActors(mapPath),
                excludedActors = {}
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
                visibilityRevision = visibilityRevision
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
            height = visibleBottom - visibleTop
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
                    local tilemap = SceneMapBuilder.GenerateTilemap(
                        regionData.layers, regionData.layerOrder, regionData.width, regionData.height
                    )
                    local content = FloorMapPreview.new(tilemap, regionData, {
                        addedActors = persistedActors,
                        actorPositions = localActorPositions,
                        destroyedActors = inst:getDestroyedActors(mapPath),
                        excludedActors = movedActorTags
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

function SceneMapBuilder:resolveRegionMapPath(mapKey, currentMap)
    return self:resolveMapPath(mapKey, currentMap)
end

function SceneMapBuilder:selectWorldMovedActors(records, targetRegion)
    return MapBuilderWorldActors.SelectWorldMovedActors(self, records, targetRegion)
end

function SceneMapBuilder:pruneDestroyedActorTree(actor, destroyedActors)
    return MapBuilderWorldActors.PruneDestroyedActorTree(self, actor, destroyedActors)
end

---@param actorRecord          Source.GameInstance.AddedActorRecord | Source.GameInstance.WorldMovedActorRecord
---@param actorPositions       table<string, sf.Vector2i>
---@param destroyedActors      table<string, boolean>
---@param preserveRootPosition boolean
---@return Engine.Actor | nil
---@param loadTexture?         fun(path: string): sf.Texture
function SceneMapBuilder:generatePersistedActor(
    actorRecord, actorPositions, destroyedActors, preserveRootPosition, loadTexture
)
    return MapBuilderWorldActors.GeneratePersistedActor(
        self, actorRecord, actorPositions, destroyedActors, preserveRootPosition, loadTexture
    )
end

function SceneMapBuilder:_applyHoleWorldMovedActors(gameMap, movedActors, actorPositions, destroyedActors)
    return MapBuilderWorldActors.ApplyHoleWorldMovedActors(self, gameMap, movedActors, actorPositions, destroyedActors)
end

function SceneMapBuilder:generateWorldGameMap(worldPath, worldData, inst, initialPosition)
    return MapBuilderWorldActors.GenerateWorldGameMap(self, worldPath, worldData, inst, initialPosition)
end

function SceneMapBuilder:indexActorTreeByTag(actorsByTag, root)
    return MapBuilderWorldActors.IndexActorTreeByTag(self, actorsByTag, root)
end

function SceneMapBuilder:createWorldRegionBuildState(
    worldData, region, data, inst, worldPath, addedActors, movedActors, priorityRect, terrain
)
    return MapBuilderWorldRegion.CreateWorldRegionBuildState(
        self, worldData, region, data, inst, worldPath, addedActors, movedActors, priorityRect, terrain
    )
end

function SceneMapBuilder:createWorldRegionChunks(region, width, height, priorityRect)
    return MapBuilderWorldTiles.CreateWorldRegionChunks(self, region, width, height, priorityRect)
end

function SceneMapBuilder:createWorldTileGraphicsChunks(region, width, height, priorityRect)
    return MapBuilderWorldTiles.CreateWorldTileGraphicsChunks(self, region, width, height, priorityRect)
end

---@async
function SceneMapBuilder:createWorldTerrainOverrides(data, terrainDestructions, yieldStep)
    return MapBuilderWorldTiles.CreateWorldTerrainOverrides(self, data, terrainDestructions, yieldStep)
end

function SceneMapBuilder:writeWorldLayerDataChunk(layerState, chunk)
    return MapBuilderWorldTiles.WriteWorldLayerDataChunk(self, layerState, chunk)
end

function SceneMapBuilder:prepareWorldLayerNativeChunk(layerState, chunk, deadline)
    return MapBuilderWorldTiles.PrepareWorldLayerNativeChunk(self, layerState, chunk, deadline)
end

return class(SceneMapBuilder)
