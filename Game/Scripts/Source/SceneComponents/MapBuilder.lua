local cjson = require("cjson")
local Engine = require("Engine")
local GameMap = require("Global.GameMap")
local AutoTileRuntime = require("Global.GameMap.AutoTileRuntime")
local WorldGeometry = require("Global.WorldGeometry")
local Data = require("Global.Data")
local FileBatch = require("Global.Utils.FileBatch")
local MapPath = require("Global.Utils.MapPath")
local WorldDirectoryValidator = require("Source.SceneComponents.WorldDirectoryValidator")
local LayerTileset = require("Source.SceneComponents.MapBuilder.LayerTileset")
local MapDataParser = require("Source.SceneComponents.MapBuilder.MapDataParser")
local MapBuilderWorldActors = require("Source.SceneComponents.MapBuilder.WorldActors")
local MapBuilderWorldRegion = require("Source.SceneComponents.MapBuilder.WorldRegion")
local MapBuilderWorldTiles = require("Source.SceneComponents.MapBuilder.WorldTiles")
local MapConstants = require("Source.Configs.MapConstants")
local MapDisplayName = require("Source.Utils.MapDisplayName")
local ChildActors = require("Source.Utils.GameInstance.ChildActors")

local ResourceFileConstants = Engine.ResourceFileConstants

local MAP_ENTRY_WORK_SECONDS = 0.032
---@class (partial) Source.SceneComponents.SceneMapBuilder
local SceneMapBuilder = {}

---@param data integer[] | nil
---@return sf.Color
function SceneMapBuilder.BuildAmbientLight(data)
    local values = data or { 255, 255, 255, 255 }
    ---@diagnostic disable-next-line: param-type-mismatch, the map schema supplies three or four colour channels
    return sf.Color.new(table.unpack(values))
end

---@diagnostic disable-next-line: unused
function SceneMapBuilder:resolveMapPath(mapPath, currentMap)
    local candidates = MapDataParser.GetPathCandidates(mapPath, currentMap)
    -- A single candidate is also the result when the file is missing.
    if #candidates == 1 then
        return candidates[1]
    end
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

function SceneMapBuilder:loadMapData(mapPath, currentMap, conversion)
    local resolvedPath = self:resolveMapPath(mapPath, currentMap)
    local _, extension = os.path.splitext(resolvedPath)
    assert(extension:lower() == ResourceFileConstants.DATA_EXTENSION, "Unsupported map data format: " .. resolvedPath)
    local isWorldManifest = MapDataParser.IsWorldManifest(resolvedPath)
    if isWorldManifest then
        WorldDirectoryValidator.Validate(MapDataParser.DATA_ROOT, resolvedPath)
    end
    local data
    if conversion ~= nil then
        data = FileBatch.ReadData(conversion)
    else
        data = Engine.loadData(SceneMapBuilder.GetMapDataPath(resolvedPath))
    end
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

function SceneMapBuilder.GenerateTilemap(data, layerOrder, width, height, beforeResolve)
    local mapWidth = width
    local mapHeight = height
    local layerDataList = {}
    ---@type table<string, GlobalCore.TextureLoadRequest>
    local requests = {}
    for _, layerKey in ipairs(layerOrder) do
        local layerData = data[layerKey]
        local name = layerData.layerName
        local layerTileset = LayerTileset.Request(requests, layerData.layerTileset, 0)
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
            name, layerTileset, tiles, autoTileGrid, autoTilePool, autoTileKeys
        )
        tileLayerData.layerTilesetKey = layerData.layerTileset
        layerDataList[#layerDataList + 1] = tileLayerData
    end
    if beforeResolve ~= nil then
        beforeResolve(requests)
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
        local texture = tileLayerData.layerTilesetKey == "" and LayerTileset.GetEmptyTexture()
            or requests[tileLayerData.layerTileset.fileName]:resolve()
        mapLayers[#mapLayers + 1] = Engine.TileLayer.new(tileLayerData, texture, autoTileTextures, autoTileFrameCounts)
    end
    return Engine.Tilemap.new(mapLayers)
end

function SceneMapBuilder.CreateActorBatch(data)
    local classVarChanges = data.BPClassVarChanged
    local actors = {}
    local layerIndex, actorIndex = 1, 1
    return function (deadline)
        local progressed = false
        while layerIndex <= #data.layerOrder do
            local layerName = assert(data.layerOrder[layerIndex])
            local layerActors = actors[layerName] or {}
            actors[layerName] = layerActors
            ---@type Global.Data.ActorData[]
            local placements = data.actors[layerName] or {}
            while actorIndex <= #placements do
                if progressed and deadline ~= nil and perfCounter() >= deadline then
                    return nil
                end
                ---@type Global.Data.ActorData
                local placement = assert(placements[actorIndex])
                local changes = classVarChanges and classVarChanges[tostring(placement.tag or "")]
                local actor = Data.GenActorFromData(placement, layerName, changes)
                if actor ~= nil then
                    layerActors[#layerActors + 1] = actor
                end
                actorIndex = actorIndex + 1
                progressed = true
            end
            layerIndex, actorIndex = layerIndex + 1, 1
        end
        return actors
    end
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
    checkpoint()
    local buildActors = SceneMapBuilder.CreateActorBatch(data)
    local actors = buildActors(deadline)
    while actors == nil do
        checkpoint()
        actors = buildActors(deadline)
    end
    checkpoint()
    return { file = file, data = data, actors = actors, tilemap = tilemap }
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
    local actors = preparedActors or assert(SceneMapBuilder.CreateActorBatch(data)())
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
    ChildActors.BindMap(gameMap, inst, mapFile)
    gameMap:applyTerrainDestructions(inst:getTerrainDestructions(mapFile))
    self:applyAddedActors(gameMap, inst:getAddedActors(mapFile), false)
    gameMap:applyActorPositions(inst:getActorPositions(mapFile))
    gameMap:removeActorsByTags(inst:getDestroyedActors(mapFile))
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

---@diagnostic disable-next-line: unused
function SceneMapBuilder:_configureInteractiveMap(gameMap) end

return class(SceneMapBuilder)
