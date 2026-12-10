local Engine = require("Engine")
local GlobalCore = require("GlobalCore")
local AutoTileRuntime = require("Global.GameMap.AutoTileRuntime")
local RegionTerrain = require("Global.GameMap.RegionTerrain")
local WorldGeometry = require("Global.WorldGeometry")
local WorldMapConstants = require("Global.WorldMapConstants")
local Data = require("Global.Data")
local LayerTileset = require("Source.SceneComponents.MapBuilder.LayerTileset")
local MapDataParser = require("Source.SceneComponents.MapBuilder.MapDataParser")
local MapConstants = require("Source.Configs.MapConstants")

local TILE_CHUNK_INDEX_YIELD_INTERVAL = 32

---@enum Source.SceneComponents.MapBuilder.WorldRegionBuildState.ActorDescriptorKind
local ActorDescriptorKind = {
    AUTHORED = "authored",
    ADDED = "added",
    MOVED = "moved",
}

---@enum Source.SceneComponents.MapBuilder.WorldRegionBuildState.BuildStage
local BuildStage = {
    IDLE = WorldMapConstants.IDLE_BUILD_STAGE,
    INITIALISE = "initialise",
    TERRAIN_OVERRIDES = "terrainOverrides",
    SCAN_AUTOTILES = "scanAutotiles",
    INDEX_TERRAIN_AUTOTILES = "indexTerrainAutotiles",
    CREATE_TILE_LAYER_DATA = "createTileLayerData",
    LOAD_AUTOTILE_TEXTURE = "loadAutotileTexture",
    LOAD_TILESET_TEXTURE = "loadTilesetTexture",
    WAIT_TEXTURE = "waitTexture",
    REQUEST_TILE_CHUNK = "requestTileChunk",
    WAIT_TILE_CHUNK = "waitTileChunk",
    CONSTRUCT_TILE_LAYER = "constructTileLayer",
    CREATE_TILE_SCRATCH = "createTileScratch",
    INDEX_TILE_CHUNKS = "indexTileChunks",
    WRITE_TILE_BLOCK = "writeTileBlock",
    BUILD_PRIORITY_TILE_CHUNK = "buildPriorityTileChunk",
    CREATE_TILE_LAYER = "createTileLayer",
    CREATE_TERRAIN = "createTerrain",
    INDEX_DESTROYED_TAG = "indexDestroyedTag",
    INDEX_MOVED_ACTOR = "indexMovedActor",
    PREPARE_AUTHORED_ACTOR = "prepareAuthoredActor",
    VALIDATE_MOVED_ACTOR = "validateMovedActor",
    ACTOR_ROOT = "actorRoot",
    BUILD_ACTOR = "buildActor",
    READY_PAYLOAD = "readyPayload",
    ACTOR_PHASE_COMPLETE = "actorPhaseComplete",
    WRITE_BACKGROUND_TILE_BLOCK = "writeBackgroundTileBlock",
    BUILD_BACKGROUND_TILE_CHUNK = "buildBackgroundTileChunk",
    COMPLETE = "complete",
}

local TextureLoadRequest = GlobalCore.TextureLoadRequest
local WORLD_REGION_FIXED_CACHE_BYTES = WorldMapConstants.REGION_FIXED_CACHE_BYTES
local WORLD_REGION_LAYER_CELL_CACHE_BYTES = WorldMapConstants.REGION_LAYER_CELL_CACHE_BYTES
local WORLD_REGION_ACTOR_CACHE_BYTES = 16 * 1024
local WORLD_REGION_BUILD_CHUNK_SIZE = WorldMapConstants.REGION_BUILD_CHUNK_SIZE
local WORLD_TILE_GRAPHICS_CHUNK_SIZE = WorldMapConstants.SPATIAL_CHUNK_SIZE
---@type table<Global.WorldGameMap.WorldMapData, Source.SceneComponents.WorldLayerValidationState>
local worldLayerValidationStates = setmetatable({}, { __mode = "k" })

local WorldRegionBuildState = {}

---@param request GlobalCore.TextureLoadRequest
---@return sf.Texture
---@async
local function loadRequestedTexture(request)
    while request:getStatus() == TextureLoadRequest.PENDING do
        coroutine.yield(BuildStage.WAIT_TEXTURE)
    end
    return request:getTexture()
end

---@param layers    Source.SceneComponents.WorldLayerBuildState[]
---@param chunks    Global.WorldGeometry.CellRect[]
---@param first     integer
---@param last      integer
---@param priority  integer
---@param stage     Source.SceneComponents.MapBuilder.WorldRegionBuildState.BuildStage
---@param resources Source.SceneComponents.MapBuilder.WorldRegionBuildState.Resources
---@async
local function buildWorldChunks(layers, chunks, first, last, priority, stage, resources)
    local count = last - first + 1
    local total = count * #layers
    local workerCount = asyncio.file_worker_count()
    local nextRequest = 0
    ---@param index integer
    local function location(index)
        local chunk = assert(chunks[first + index % count])
        return assert(layers[1 + index // count]).tileLayer,
            chunk.x // WORLD_TILE_GRAPHICS_CHUNK_SIZE, chunk.y // WORLD_TILE_GRAPHICS_CHUNK_SIZE
    end
    for index = 0, total - 1 do
        local limit = math.min(total, index + workerCount)
        while nextRequest < limit do
            local layer, x, y = location(nextRequest)
            if not layer:isChunkBuilt(x, y) then
                layer:requestChunkBuild(x, y, priority)
                coroutine.yield(BuildStage.REQUEST_TILE_CHUNK)
            end
            nextRequest = nextRequest + 1
        end
        local layer, x, y = location(index)
        if not layer:isChunkBuilt(x, y) then
            while not layer:publishChunkBuild(x, y, resources.waitForGeometry) do
                layer:requestChunkBuild(x, y, priority)
                coroutine.yield(BuildStage.WAIT_TILE_CHUNK)
            end
            coroutine.yield(stage)
        end
    end
end

---@param worldData  Global.WorldGameMap.WorldMapData
---@param validation Source.SceneComponents.WorldLayerValidationState
---@return string[]
local function mergeValidatedLayerOrders(worldData, validation)
    local outgoing = {}
    local incoming = {}
    local priority = {}
    local nextPriority = 1
    for _, region in ipairs(worldData.regions) do
        local layerOrder = assert(validation.layerOrders[region.index])
        for _, layerName in ipairs(layerOrder) do
            if outgoing[layerName] == nil then
                outgoing[layerName] = {}
                incoming[layerName] = 0
                priority[layerName] = nextPriority
                nextPriority = nextPriority + 1
            end
        end
        for earlier = 1, #layerOrder do
            for later = earlier + 1, #layerOrder do
                local from = layerOrder[earlier]
                local target = layerOrder[later]
                if not outgoing[from][target] then
                    outgoing[from][target] = true
                    incoming[target] = incoming[target] + 1
                end
            end
        end
    end
    local result = {}
    local emitted = {}
    while #result < nextPriority - 1 do
        local nextLayer = nil
        local selectedPriority = math.huge
        for layerName, count in pairs(incoming) do
            if count == 0 and not emitted[layerName] and priority[layerName] < selectedPriority then
                nextLayer = layerName
                selectedPriority = priority[layerName]
            end
        end
        assert(nextLayer ~= nil, "Placed child maps contain conflicting layer orders")
        emitted[nextLayer] = true
        result[#result + 1] = nextLayer
        for target in pairs(outgoing[nextLayer]) do
            incoming[target] = incoming[target] - 1
        end
    end
    return result
end

---@param worldData Global.WorldGameMap.WorldMapData
---@param region    Global.WorldGameMap.WorldRegionData
---@param data      Global.GameMap.SerializedMapData
local function validateWorldRegionData(worldData, region, data)
    assert(
        data.type ~= MapConstants.WORLD_MAP_TYPE, "World child map cannot be another world manifest: " .. region.path
    )
    assert(
        data.width == region.width and data.height == region.height,
        "World child map size does not match placement rect: " .. region.path
    )
    ---@type table<string, integer>
    local worldLayerIndices = {}
    for index, layerName in ipairs(worldData.layerOrder) do
        worldLayerIndices[layerName] = index
    end
    local previousIndex = 0
    for _, layerName in ipairs(data.layerOrder) do
        local worldIndex = worldLayerIndices[layerName]
        assert(worldIndex ~= nil, "World child layer is missing from world layerOrder: " .. layerName)
        assert(worldIndex > previousIndex, "World child layer order conflicts with world layerOrder: " .. region.path)
        previousIndex = worldIndex
    end
    local validation = worldLayerValidationStates[worldData]
    if validation == nil then
        validation = { layerOrders = {}, loadedRegionCount = 0 }
        worldLayerValidationStates[worldData] = validation
    end
    if validation.layerOrders[region.index] == nil then
        validation.loadedRegionCount = validation.loadedRegionCount + 1
    end
    validation.layerOrders[region.index] = copy(data.layerOrder)
    if validation.loadedRegionCount == #worldData.regions then
        local mergedLayerOrder = mergeValidatedLayerOrders(worldData, validation)
        assert(
            #worldData.layerOrder == #mergedLayerOrder,
            "World layerOrder must equal the stable topological merge of placed child maps"
        )
        for index, layerName in ipairs(worldData.layerOrder) do
            assert(
                layerName == mergedLayerOrder[index],
                "World layerOrder must equal the stable topological merge of placed child maps"
            )
        end
    end
end

---@param builder        Source.SceneComponents.SceneMapBuilder
---@param worldData      Global.WorldGameMap.WorldMapData
---@param region         Global.WorldGameMap.WorldRegionData
---@param data           Global.GameMap.SerializedMapData
---@param inst           Source.GameInstance.GameInstance
---@param worldPath      string
---@param addedActors    Source.GameInstance.AddedActorRecord[]
---@param movedActors    Source.GameInstance.WorldMovedActorRecord[]
---@param priorityRect   Global.WorldGeometry.CellRect | nil
---@param terrainLayers? table<string, Engine.WorldTerrainLayer>
---@param resources      Source.SceneComponents.MapBuilder.WorldRegionBuildState.Resources
---@return thread
local function createWorldRegionBuildCoroutine(
    builder, worldData, region, data, inst, worldPath, addedActors, movedActors, priorityRect, resources, terrainLayers
)
    return coroutine.create(function ()
        MapDataParser.ValidateMapData(data)
        validateWorldRegionData(worldData, region, data)
        local ambientLight = builder.BuildAmbientLight(data.ambientLight)
        local serializedActors = data.actors or {}
        coroutine.yield(BuildStage.INITIALISE)

        local rowMajorChunks, priorityChunks, priorityDataChunkCount = builder:createWorldRegionChunks(
            region, data.width, data.height, priorityRect
        )
        local nativeChunks, priorityNativeChunkCount = builder:createWorldTileGraphicsChunks(
            region, data.width, data.height, priorityRect
        )
        ---@cast nativeChunks Global.WorldGeometry.CellRect[]
        ---@async
        local function yieldTerrainOverrideStep()
            coroutine.yield(BuildStage.TERRAIN_OVERRIDES)
        end
        local terrainOverrides = builder:createWorldTerrainOverrides(
            data, inst:getTerrainDestructions(region.path), yieldTerrainOverrideStep
        )
        local tilemap = Engine.Tilemap.new({})
        ---@type Source.SceneComponents.WorldLayerBuildState[]
        local layerBuildStates = {}
        ---@type Source.SceneComponents.MapBuilder.WorldRegionBuildState.LayerResources[]
        local layerResources = {}
        for _, layerKey in ipairs(data.layerOrder) do
            local layerData = data.layers[layerKey]
            local layerTileset = LayerTileset.Request(resources.requests, layerData.layerTileset, resources.priority)
            local rawAutoTiles = layerData.autoTiles
            local layerTerrainOverrides = terrainOverrides[layerKey] or {}
            local autoTilePool = {}
            local autoTileIndexByKey = {}
            ---@param key string
            local function indexAutoTile(key)
                if autoTileIndexByKey[key] == nil then
                    local autoTile = Data.GetAutoTile(key)
                    autoTilePool[#autoTilePool + 1] = autoTile
                    autoTileIndexByKey[key] = #autoTilePool - 1
                    AutoTileRuntime.RequestLayerTexture(resources.requests, autoTile.fileName, true, resources.priority)
                end
            end
            local nativeTerrain = terrainLayers ~= nil and terrainLayers[layerKey] or nil
            if nativeTerrain ~= nil then
                for index, key in ipairs(nativeTerrain:getAutoTileKeys()) do
                    if Data.HasAutoTile(key) then
                        indexAutoTile(key)
                    end
                    if index % TILE_CHUNK_INDEX_YIELD_INTERVAL == 0 then
                        coroutine.yield(BuildStage.SCAN_AUTOTILES)
                    end
                end
            elseif rawAutoTiles ~= nil then
                for _, chunk in ipairs(rowMajorChunks) do
                    for y = chunk.y + 1, chunk.y + chunk.height do
                        local rawRow = rawAutoTiles[y]
                        for x = chunk.x + 1, chunk.x + chunk.width do
                            local cell = rawRow ~= nil and rawRow[x] or nil
                            if Class.isInstance(cell, "string") then
                                ---@cast cell string
                                if bool(cell) and Data.HasAutoTile(cell) then
                                    indexAutoTile(cell)
                                end
                            end
                        end
                    end
                    coroutine.yield(BuildStage.SCAN_AUTOTILES)
                end
            end
            for _, row in pairs(layerTerrainOverrides) do
                for _, terrainOverride in pairs(row) do
                    local tileID = terrainOverride.tileID
                    if Class.isInstance(tileID, "string") then
                        ---@cast tileID string
                        indexAutoTile(tileID)
                    end
                end
                coroutine.yield(BuildStage.INDEX_TERRAIN_AUTOTILES)
            end
            local autoTileKeys = {}
            for key, index in pairs(autoTileIndexByKey) do
                autoTileKeys[index + 1] = key
            end
            if nativeTerrain ~= nil then
                nativeTerrain:setAutoTilePool(autoTileKeys)
                for y, row in pairs(layerTerrainOverrides) do
                    for x, entry in pairs(row) do
                        local tileID = entry.tileID
                        if Class.isInstance(tileID, "string") then
                            ---@cast tileID string
                            nativeTerrain:setOverride(x - 1, y - 1, nil, autoTileIndexByKey[tileID])
                        else
                            ---@cast tileID integer | nil
                            nativeTerrain:setOverride(x - 1, y - 1, tileID, nil)
                        end
                    end
                    coroutine.yield(BuildStage.TERRAIN_OVERRIDES)
                end
            end
            local tileLayerData = Engine.TileLayerData.new(
                layerData.layerName, layerTileset, nativeTerrain == nil and data.width or 0,
                nativeTerrain == nil and data.height or 0, autoTilePool, autoTileKeys,
                tostring(layerData.material or "")
            )
            tileLayerData.layerTilesetKey = layerData.layerTileset
            layerResources[#layerResources + 1] = {
                layerData = layerData,
                nativeTerrain = nativeTerrain,
                layerTileset = layerTileset,
                tileLayerData = tileLayerData,
                layerTerrainOverrides = layerTerrainOverrides,
                autoTilePool = autoTilePool,
                autoTileIndexByKey = autoTileIndexByKey,
            }
            coroutine.yield(BuildStage.CREATE_TILE_LAYER_DATA)
        end
        for _, layerResource in ipairs(layerResources) do
            local layerData = layerResource.layerData
            local layerTileset = layerResource.layerTileset
            local tileLayerData = layerResource.tileLayerData
            local autoTilePool = layerResource.autoTilePool
            local autoTileTextures = {}
            local autoTileFrameCounts = {}
            for index, entry in ipairs(autoTilePool) do
                local texture = loadRequestedTexture(
                    AutoTileRuntime.RequestLayerTexture(resources.requests, entry.fileName, true, resources.priority)
                )
                autoTileTextures[index] = texture
                autoTileFrameCounts[index] = AutoTileRuntime.GetFrameCount(texture)
                coroutine.yield(BuildStage.LOAD_AUTOTILE_TEXTURE)
            end
            local tilesetTexture = tileLayerData.layerTilesetKey == "" and LayerTileset.GetEmptyTexture()
                or loadRequestedTexture(resources.requests[tileLayerData.layerTileset.fileName])
            coroutine.yield(BuildStage.LOAD_TILESET_TEXTURE)
            local tileLayer
            if layerResource.nativeTerrain ~= nil then
                tileLayer = layerResource.nativeTerrain:createTileLayer(
                    tileLayerData, tilesetTexture, autoTileTextures, autoTileFrameCounts
                )
            else
                tileLayer = Engine.TileLayer.new(
                    tileLayerData, tilesetTexture, autoTileTextures, autoTileFrameCounts, true, true
                )
            end
            resources.layers[#resources.layers + 1] = tileLayer
            coroutine.yield(BuildStage.CONSTRUCT_TILE_LAYER)
            local tileBlock, autoTileBlock
            if layerResource.nativeTerrain == nil then
                tileBlock = { n = WORLD_REGION_BUILD_CHUNK_SIZE }
                autoTileBlock = { n = WORLD_REGION_BUILD_CHUNK_SIZE }
                for blockY = 1, WORLD_REGION_BUILD_CHUNK_SIZE do
                    tileBlock[blockY] = { n = WORLD_REGION_BUILD_CHUNK_SIZE }
                    autoTileBlock[blockY] = { n = WORLD_REGION_BUILD_CHUNK_SIZE }
                end
                coroutine.yield(BuildStage.CREATE_TILE_SCRATCH)
            end
            local dataChunksByKey = {}
            for index, chunk in ipairs(rowMajorChunks) do
                dataChunksByKey[WorldGeometry.GridKey(chunk.x, chunk.y)] = chunk
                if index % TILE_CHUNK_INDEX_YIELD_INTERVAL == 0 then
                    coroutine.yield(BuildStage.INDEX_TILE_CHUNKS)
                end
            end
            ---@type Source.SceneComponents.WorldLayerBuildState
            local layerBuildState = {
                tileLayer = tileLayer,
                layerData = layerData,
                nativeTerrain = layerResource.nativeTerrain,
                layerTileset = layerTileset,
                rawAutoTiles = layerData.autoTiles,
                layerTerrainOverrides = layerResource.layerTerrainOverrides,
                autoTileIndexByKey = layerResource.autoTileIndexByKey,
                autoTilePoolSize = #autoTilePool,
                tileBlock = tileBlock,
                autoTileBlock = autoTileBlock,
                dataChunksByKey = dataChunksByKey,
                writtenDataChunks = {},
                width = data.width,
                height = data.height,
            }
            for chunkIndex = 1, priorityDataChunkCount do
                builder:writeWorldLayerDataChunk(layerBuildState, assert(priorityChunks[chunkIndex]))
                coroutine.yield(BuildStage.WRITE_TILE_BLOCK)
            end
            tilemap:addLayer(tileLayer)
            layerBuildStates[#layerBuildStates + 1] = layerBuildState
            coroutine.yield(BuildStage.CREATE_TILE_LAYER)
        end
        buildWorldChunks(
            layerBuildStates, nativeChunks, 1, priorityNativeChunkCount, 1, BuildStage.BUILD_PRIORITY_TILE_CHUNK,
            resources
        )
        resources.requests = {}

        local terrain = RegionTerrain.new(tilemap, Data.GetAutoTile)
        coroutine.yield(BuildStage.CREATE_TERRAIN)

        local classVarChanges = data.BPClassVarChanged
        local destroyedActors = {}
        for _, tag in ipairs(inst:getDestroyedActors(worldPath)) do
            destroyedActors[tag] = true
            coroutine.yield(BuildStage.INDEX_DESTROYED_TAG)
        end
        local actorPositions = inst:getActorPositions(worldPath)
        ---@type table<string, Source.GameInstance.WorldMovedActorRecord>
        local movedActorsByTag = {}
        local definitionTags = {}
        local definitionRegions = {}
        for _, record in ipairs(movedActors) do
            movedActorsByTag[record.tag] = record
            coroutine.yield(BuildStage.INDEX_MOVED_ACTOR)
        end
        ---@type table<string, Engine.Actor[]>
        local actors = {}
        ---@type Source.SceneComponents.WorldActorDescriptor[]
        local priorityActorDescriptors = {}
        ---@type Source.SceneComponents.WorldActorDescriptor[]
        local backgroundActorDescriptors = {}
        local actorsByTag = {}
        ---@param position sf.Vector2i
        ---@return boolean
        local function isPriorityPosition(position)
            return priorityRect == nil or WorldGeometry.RectContainsPosition(priorityRect, position)
        end
        ---@param descriptor Source.SceneComponents.WorldActorDescriptor
        local function appendActorDescriptor(descriptor)
            if isPriorityPosition(descriptor.position) then
                priorityActorDescriptors[#priorityActorDescriptors + 1] = descriptor
            else
                backgroundActorDescriptors[#backgroundActorDescriptors + 1] = descriptor
            end
        end
        for _, layerName in ipairs(data.layerOrder) do
            actors[layerName] = {}
            for _, actorData in ipairs(serializedActors[layerName] or {}) do
                local normalised = MapDataParser.NormaliseActorData(actorData)
                local rootTag = tostring(normalised.tag or "")
                definitionTags[rootTag] = true
                local movedRecord = movedActorsByTag[rootTag]
                if movedRecord ~= nil then
                    assert(
                        movedRecord.definitionRegion == region.path,
                        "Moved world Actor definitionRegion does not match authored placement: " .. rootTag
                    )
                else
                    local worldPosition = sf.Vector2i.new(
                        normalised.position.x + region.x, normalised.position.y + region.y
                    )
                    ---@cast worldPosition sf.Vector2i
                    appendActorDescriptor({
                        kind = ActorDescriptorKind.AUTHORED,
                        layer = layerName,
                        normalised = normalised,
                        position = actorPositions[rootTag] or worldPosition,
                    })
                end
                coroutine.yield(BuildStage.PREPARE_AUTHORED_ACTOR)
            end
        end
        for _, record in ipairs(movedActors) do
            if record.definitionRegion == region.path then
                assert(
                    definitionTags[record.tag],
                    "Moved world Actor definition tag is not an authored root in " .. region.path .. ": " .. record.tag
                )
            end
            coroutine.yield(BuildStage.VALIDATE_MOVED_ACTOR)
        end
        for _, actorRecord in ipairs(addedActors) do
            assert(not definitionTags[actorRecord.tag], "Duplicate restored world MapTag: " .. actorRecord.tag)
            appendActorDescriptor({
                kind = ActorDescriptorKind.ADDED,
                layer = actorRecord.layer,
                record = actorRecord,
                position = actorRecord.position,
            })
        end
        for _, actorRecord in ipairs(builder:selectWorldMovedActors(movedActors, region)) do
            appendActorDescriptor({
                kind = ActorDescriptorKind.MOVED,
                layer = actorRecord.layer,
                record = actorRecord,
                position = actorRecord.position,
            })
        end
        ---@param path string
        ---@return sf.Texture
        ---@async
        local function loadActorTexture(path)
            return loadRequestedTexture(
                AutoTileRuntime.RequestLayerTexture(resources.requests, path, false, resources.priority)
            )
        end
        ---@param descriptor Source.SceneComponents.WorldActorDescriptor
        ---@param background boolean
        ---@async
        local function buildActorDescriptor(descriptor, background)
            local actor = nil
            if descriptor.kind == ActorDescriptorKind.AUTHORED then
                ---@cast descriptor Source.SceneComponents.WorldAuthoredActorDescriptor
                local normalised = descriptor.normalised
                local actorChanges = classVarChanges ~= nil and classVarChanges[tostring(normalised.tag or "")] or nil
                actor = Data.GenActorFromData(normalised, descriptor.layer, actorChanges, loadActorTexture)
                if actor ~= nil and builder:pruneDestroyedActorTree(actor, destroyedActors) then
                    local worldPosition = sf.Vector2i.new(
                        normalised.position.x + region.x, normalised.position.y + region.y
                    )
                    ---@cast worldPosition sf.Vector2i
                    actor:setMapPosition(sf.Vector2f.new(worldPosition:unpack()))
                    for _, listed in ipairs(actor:collectTree()) do
                        local savedPosition = actorPositions[listed:getMapTag()]
                        if savedPosition ~= nil then
                            listed:setMapPosition(sf.Vector2f.new(savedPosition:unpack()))
                        end
                    end
                    definitionRegions[actor] = region.path
                else
                    actor = nil
                end
            elseif descriptor.kind == ActorDescriptorKind.ADDED then
                ---@cast descriptor Source.SceneComponents.WorldAddedActorDescriptor
                assert(
                    actorsByTag[descriptor.record.tag] == nil,
                    "Duplicate restored world MapTag: " .. descriptor.record.tag
                )
                actor = builder:generatePersistedActor(
                    descriptor.record, actorPositions, destroyedActors, false, loadActorTexture
                )
            else
                ---@cast descriptor Source.SceneComponents.WorldMovedActorDescriptor
                assert(
                    actorsByTag[descriptor.record.tag] == nil,
                    "Duplicate restored world MapTag: " .. descriptor.record.tag
                )
                actor = assert(
                    builder:generatePersistedActor(
                        descriptor.record, actorPositions, destroyedActors, true, loadActorTexture
                    ), "Failed to restore moved world Actor: " .. descriptor.record.tag
                )
                definitionRegions[actor] = descriptor.record.definitionRegion
            end
            if actor ~= nil then
                local roots = actors[descriptor.layer] or {}
                actors[descriptor.layer] = roots
                roots[#roots + 1] = actor
                builder:indexActorTreeByTag(actorsByTag, actor)
                if background then
                    coroutine.yield(BuildStage.ACTOR_ROOT, actor, descriptor.layer)
                end
            end
            coroutine.yield(BuildStage.BUILD_ACTOR)
        end
        for _, descriptor in ipairs(priorityActorDescriptors) do
            buildActorDescriptor(descriptor, false)
        end
        ---@type Global.WorldGameMap.WorldRegionEnvironmentData
        local environmentData = {
            ambientLight = ambientLight,
            bgm = data.bgm,
            bgs = data.bgs,
            bgmFilter = data.bgmFilter,
            bgsFilter = data.bgsFilter,
            fog = MapDataParser.BuildFog(data.fog),
        }
        ---@type Global.WorldGameMap.RegionPayload
        local payload = {
            tilemap = tilemap,
            terrain = terrain,
            actors = actors,
            mapData = environmentData,
            actorSet = {},
            definitionRegions = definitionRegions,
            actorRoots = {},
            activeRoots = {},
            estimatedRuntimeBytes = WORLD_REGION_FIXED_CACHE_BYTES + data.width * data.height
                    * #data.layerOrder * WORLD_REGION_LAYER_CELL_CACHE_BYTES
                + (#priorityActorDescriptors + #backgroundActorDescriptors) * WORLD_REGION_ACTOR_CACHE_BYTES,
        }
        coroutine.yield(BuildStage.READY_PAYLOAD, payload, layerBuildStates)
        for _, descriptor in ipairs(backgroundActorDescriptors) do
            buildActorDescriptor(descriptor, true)
        end
        resources.requests = {}
        coroutine.yield(BuildStage.ACTOR_PHASE_COMPLETE)
        for _, layerBuildState in ipairs(layerBuildStates) do
            for chunkIndex = priorityDataChunkCount + 1, #priorityChunks do
                builder:writeWorldLayerDataChunk(layerBuildState, priorityChunks[chunkIndex])
                coroutine.yield(BuildStage.WRITE_BACKGROUND_TILE_BLOCK)
            end
        end
        buildWorldChunks(
            layerBuildStates, nativeChunks, priorityNativeChunkCount + 1, #nativeChunks, 0,
            BuildStage.BUILD_BACKGROUND_TILE_CHUNK, resources
        )
        return BuildStage.COMPLETE, payload
    end)
end

---@diagnostic disable-next-line: unused
---@param worldData      Global.WorldGameMap.WorldMapData
---@param region         Global.WorldGameMap.WorldRegionData
---@param data           Global.GameMap.SerializedMapData
---@param inst           Source.GameInstance.GameInstance
---@param worldPath      string
---@param addedActors    Source.GameInstance.AddedActorRecord[]
---@param movedActors    Source.GameInstance.WorldMovedActorRecord[]
---@param priorityRect   Global.WorldGeometry.CellRect | nil
---@param terrainLayers? table<string, Engine.WorldTerrainLayer>
---@return Source.SceneComponents.MapBuilder.WorldRegionBuildState.State
function WorldRegionBuildState.Create(
    builder, worldData, region, data, inst, worldPath, addedActors, movedActors, priorityRect, terrainLayers
)
    ---@type Source.SceneComponents.MapBuilder.WorldRegionBuildState.Resources
    local resources = { requests = {}, priority = 0, layers = {}, waitForGeometry = false }
    local cancelled = false
    local buildThread = createWorldRegionBuildCoroutine(
        builder, worldData, region, data, inst, worldPath, addedActors, movedActors, priorityRect, resources,
        terrainLayers
    )
    ---@type Source.SceneComponents.MapBuilder.WorldRegionBuildState.State
    local state
    local function advance(deadline, stopAfterActorPhase)
        assert(not cancelled, "Cannot advance a cancelled world region builder")
        state.lastStepMaximumStage = BuildStage.IDLE
        state.lastStepMaximumMilliseconds = 0.0
        state.lastStepResumeCount = 0
        if state.completed or perfCounter() >= deadline then
            return state.payload
        end
        state.waitingForResources = false
        state.waitingForGeometry = false
        resources.waitForGeometry = deadline == math.huge
        repeat
            local started = perfCounter()
            local succeeded, stage, eventValue, eventMetadata = coroutine.resume(buildThread)
            local elapsedMilliseconds = (perfCounter() - started) * 1000.0
            if not succeeded then
                error(stage, 0)
            end
            ---@cast stage string
            state.currentStage = stage
            state.currentStepMilliseconds = elapsedMilliseconds
            state.lastStepResumeCount = state.lastStepResumeCount + 1
            if elapsedMilliseconds > state.lastStepMaximumMilliseconds then
                state.lastStepMaximumStage = stage
                state.lastStepMaximumMilliseconds = elapsedMilliseconds
            end
            state.maximumStepMilliseconds = math.max(state.maximumStepMilliseconds, elapsedMilliseconds)
            state.stageMaximumMilliseconds[stage] = math.max(
                state.stageMaximumMilliseconds[stage] or 0.0, elapsedMilliseconds
            )
            if stage == BuildStage.WAIT_TILE_CHUNK then
                state.waitingForGeometry = true
                return nil
            end
            if stage == BuildStage.WAIT_TEXTURE then
                state.waitingForResources = true
                return nil
            end
            if coroutine.status(buildThread) == "dead" then
                assert(stage == BuildStage.COMPLETE, "World region builder ended without a complete event")
                ---@cast eventValue Global.WorldGameMap.RegionPayload
                state.payload = eventValue
                state.completed = true
                return eventValue
            end
            if stage == BuildStage.READY_PAYLOAD then
                ---@cast eventValue Global.WorldGameMap.RegionPayload
                ---@cast eventMetadata Source.SceneComponents.WorldLayerBuildState[]
                state.payload = eventValue
                state.layerBuildStates = eventMetadata
                state.ready = true
                return state.payload
            end
            if stage == BuildStage.ACTOR_ROOT then
                ---@cast eventValue Engine.Actor
                ---@cast eventMetadata string
                state.readyActorRoots[#state.readyActorRoots + 1] = {
                    actorRoot = eventValue,
                    actorLayer = eventMetadata,
                }
                return nil
            end
            if stage == BuildStage.ACTOR_PHASE_COMPLETE then
                state.actorPhaseComplete = true
                if stopAfterActorPhase then
                    return nil
                end
            end
            if stage == BuildStage.BUILD_PRIORITY_TILE_CHUNK or stage == BuildStage.BUILD_BACKGROUND_TILE_CHUNK then
                state.geometryRevision = state.geometryRevision + 1
            end
        until perfCounter() >= deadline
        return nil
    end
    ---@param rect Global.WorldGeometry.CellRect
    local function chunkRange(rect)
        local left = math.max(0, rect.x - region.x)
        local top = math.max(0, rect.y - region.y)
        local right = math.min(data.width, rect.x + rect.width - region.x)
        local bottom = math.min(data.height, rect.y + rect.height - region.y)
        if left >= right or top >= bottom then
            return 0, 0, 0, 0
        end
        local x = left // WORLD_TILE_GRAPHICS_CHUNK_SIZE
        local y = top // WORLD_TILE_GRAPHICS_CHUNK_SIZE
        return x,
            y, (right - 1) // WORLD_TILE_GRAPHICS_CHUNK_SIZE - x + 1,
            (bottom - 1) // WORLD_TILE_GRAPHICS_CHUNK_SIZE - y + 1
    end
    state = {
        completed = false,
        ready = false,
        waitingForResources = false,
        geometryRevision = 0,
        actorPhaseComplete = false,
        readyActorRoots = {},
        maximumStepMilliseconds = 0.0,
        stageMaximumMilliseconds = {},
        currentStage = BuildStage.IDLE,
        currentStepMilliseconds = 0.0,
        lastStepMaximumStage = BuildStage.IDLE,
        lastStepMaximumMilliseconds = 0.0,
        lastStepResumeCount = 0,
        setResourcePriority = function (priority)
            if resources.priority == priority then
                return
            end
            resources.priority = priority
            for _, request in pairs(resources.requests) do
                request:setPriority(priority)
            end
        end,
        resolvePendingResources = function ()
            assert(not cancelled, "Cannot resolve resources for a cancelled world region builder")
            for _, request in pairs(resources.requests) do
                request:resolve()
            end
            state.waitingForResources = false
        end,
        cancel = function ()
            if cancelled then
                return
            end
            cancelled = true
            for _, request in pairs(resources.requests) do
                request:cancel()
            end
            resources.requests = {}
            for _, layer in ipairs(resources.layers) do
                layer:cancelChunkBuilds()
            end
            resources.layers = {}
            coroutine.close(buildThread)
            state.waitingForResources = false
            state.layerBuildStates = nil
            state.payload = nil
            state.readyActorRoots = {}
            state.readyActorRootIndex = nil
            state.queuedRootLayers = nil
            state.actorPublishQueue = nil
            state.actorPublishRoot = nil
        end,
        areActorsReady = function ()
            return state.actorPhaseComplete and not bool(state.readyActorRoots) and state.actorPublishQueue == nil
        end,
        prepareActors = function (deadline)
            if state.actorPhaseComplete then
                return true
            end
            advance(deadline, true)
            return state.actorPhaseComplete
        end,
        isCellReady = function (position)
            if state.layerBuildStates == nil or not state.actorPhaseComplete
                or bool(state.readyActorRoots) or state.actorPublishQueue ~= nil then
                return false
            end
            local localX = position.x - region.x
            local localY = position.y - region.y
            if localX < 0 or localY < 0 or localX >= data.width or localY >= data.height then
                return false
            end
            local localPosition = sf.Vector2i.new(localX, localY)
            ---@cast localPosition sf.Vector2i
            for _, layerBuildState in ipairs(state.layerBuildStates) do
                if not layerBuildState.tileLayer:isCellBuilt(localPosition) then
                    return false
                end
            end
            return true
        end,
        isRectReady = function (rect)
            if state.layerBuildStates == nil or not state.actorPhaseComplete
                or bool(state.readyActorRoots) or state.actorPublishQueue ~= nil then
                return false
            end
            local left, top, columns, rows = chunkRange(rect)
            for _, layerState in ipairs(state.layerBuildStates) do
                for y = top, top + rows - 1 do
                    for x = left, left + columns - 1 do
                        if not layerState.tileLayer:isChunkBuilt(x, y) then
                            return false
                        end
                    end
                end
            end
            return true
        end,
        prepareRect = function (rect, deadline)
            if state.layerBuildStates == nil then
                return false
            end
            if not state.actorPhaseComplete or bool(state.readyActorRoots) or state.actorPublishQueue ~= nil then
                advance(deadline, true)
                if not state.actorPhaseComplete or bool(state.readyActorRoots) or state.actorPublishQueue ~= nil then
                    return false
                end
            end
            local left, top, columns, rows = chunkRange(rect)
            local count = rows * columns
            local total = count * #state.layerBuildStates
            local workerCount = asyncio.file_worker_count()
            local nextRequest = 0
            ---@param index integer
            local function location(index)
                local offset = index % count
                return assert(state.layerBuildStates[1 + index // count]),
                    left + offset % columns, top + offset // columns
            end
            for index = 0, total - 1 do
                while nextRequest < math.min(total, index + workerCount) do
                    local layerState, x, y = location(nextRequest)
                    if not layerState.tileLayer:isChunkBuilt(x, y) then
                        local cellX = x * WORLD_TILE_GRAPHICS_CHUNK_SIZE
                        local cellY = y * WORLD_TILE_GRAPHICS_CHUNK_SIZE
                        local chunk = {
                            x = cellX,
                            y = cellY,
                            width = math.min(WORLD_TILE_GRAPHICS_CHUNK_SIZE, data.width - cellX),
                            height = math.min(WORLD_TILE_GRAPHICS_CHUNK_SIZE, data.height - cellY),
                        }
                        if perfCounter() >= deadline
                            or not builder:prepareWorldLayerNativeChunk(layerState, chunk, deadline) then
                            return false
                        end
                        layerState.tileLayer:requestChunkBuild(x, y, 2)
                    end
                    nextRequest = nextRequest + 1
                end
                local layerState, x, y = location(index)
                if not layerState.tileLayer:isChunkBuilt(x, y) then
                    if perfCounter() >= deadline
                        or not layerState.tileLayer:publishChunkBuild(x, y, deadline == math.huge) then
                        return false
                    end
                    state.geometryRevision = state.geometryRevision + 1
                end
            end
            return true
        end,
        step = function (deadline)
            return advance(deadline, false)
        end,
    }
    return state
end

return WorldRegionBuildState
