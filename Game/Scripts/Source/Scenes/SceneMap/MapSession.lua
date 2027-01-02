local Engine = require("Engine")
local GlobalCore = require("GlobalCore")
local GameSystem = require("Source.System")
local MapConstants = require("Source.Configs.MapConstants")
local MapBuilder = require("Source.SceneComponents.MapBuilder")
local LocaleCore = require("Source.Locale.Core")
local ChildActors = require("Source.Utils.GameInstance.ChildActors")

local Transition = GlobalCore.Transition

local MAP_TRANSITION_NAME = ""
local MAP_TRANSITION_TIME = 0.5

---@type table<Engine.Actor, Engine.BillboardItem[]>
local billboardSourceItems = setmetatable({}, { __mode = "k" })

---@param actor Engine.Actor
---@return Engine.BillboardComponent | nil
local function findBillboard(actor)
    for _, component in ipairs(actor.components) do
        if Class.isInstance(component, Engine.BillboardComponent) then
            ---@cast component Engine.BillboardComponent
            return component
        end
    end
    return nil
end

---@param gameMap GameMap
local function refreshBillboardLocales(gameMap)
    for _, actor in ipairs(gameMap:getAllActors()) do
        local component = findBillboard(actor)
        if component ~= nil then
            local source = billboardSourceItems[actor]
            if source == nil then
                source = component.items
                billboardSourceItems[actor] = source
            end
            local items = {}
            for index, item in ipairs(source) do
                items[index] = Engine.BillboardItem.new({
                    kind = item.kind,
                    text = item.kind == "text" and LocaleCore.ApplyStringLocaleFormat(item.text) or item.text,
                    fontSize = item.fontSize,
                    color = item.color,
                    image = item.image,
                })
            end
            component.items = items
        end
    end
end

---@class (partial) Source.Scenes.SceneMap.MapSession
local MapSession = {}

function MapSession:init(scene, environment, preparedEntry, builder)
    self._scene = scene
    self._environment = environment
    self._mapBuilder = builder or MapBuilder.new()
    self._preparedEntry = preparedEntry
    self._gameMap = nil
    self._mapFile = nil
    self._pendingWorldTransfer = nil
    self._mapTransferInProgress = false
end

function MapSession:getGameMap()
    return assert(self._gameMap, "Scene map is not loaded")
end

function MapSession:peekGameMap()
    return self._gameMap
end

function MapSession:getMapFile()
    return self._mapFile
end

function MapSession:getCurrentRegionMap()
    return self._mapFile or self._scene:getGameInstance():getCurrentMapPath() or GameSystem.GetStartMap()
end

function MapSession:replaceMap(mapPath, initialPosition)
    local instance = self._scene:getGameInstance()
    local prepared = self._preparedEntry
    self._preparedEntry = nil
    local mapFile
    ---@type Global.GameMap.MapData | Global.WorldGameMap.WorldMapData
    local mapData
    ---@type GameMap
    local gameMap
    if prepared ~= nil and prepared.file == mapPath then
        mapFile, mapData = prepared.file, prepared.data
        gameMap = self._mapBuilder:generateGameMap(mapData, nil, false, nil, prepared.tilemap, prepared.actors)
    else
        mapFile, mapData = self._mapBuilder:loadMapData(mapPath, self:getCurrentRegionMap())
        if mapData.type == MapConstants.WORLD_MAP_TYPE then
            ---@cast mapData Global.WorldGameMap.WorldMapData
            gameMap = self._mapBuilder:generateWorldGameMap(mapFile, mapData, instance, initialPosition)
        else
            ---@cast mapData Global.GameMap.MapData
            gameMap = self._mapBuilder:generateGameMap(mapData, nil, false)
        end
    end
    if self._gameMap ~= nil then
        self:releaseMap(self._gameMap)
    end
    self._gameMap = gameMap
    self._mapFile = mapFile
    gameMap:setScene(self._scene)
    instance:applyMapInfo(mapFile, initialPosition)
    if not gameMap:isWorldMap() then
        self._mapBuilder:applyPersistentState(gameMap, instance, mapFile)
    end
    local player = self._scene:getPlayer()
    ChildActors.PreparePlayer(player)
    gameMap:setPlayer(player)
    gameMap:spawnActor(player, "default")
    refreshBillboardLocales(gameMap)
    return mapFile, mapData
end

function MapSession:refreshLocale()
    if self._gameMap ~= nil then
        refreshBillboardLocales(self._gameMap)
    end
end

function MapSession:invalidateLoadedMap()
    self._mapFile = nil
end

function MapSession:cancelActorOperations()
    if self._gameMap ~= nil then
        for _, actor in ipairs(self._gameMap:getAllActors()) do
            actor:cancelAsyncOperations()
        end
    end
end

function MapSession:isTransferInProgress()
    return self._mapTransferInProgress
end

function MapSession:cancelPendingTransfers()
    if self._pendingWorldTransfer ~= nil then
        self._pendingWorldTransfer = nil
        Transition.cancelTransitionBackgroundFreeze()
        Transition.cancelPendingTransition()
    end
    self._mapTransferInProgress = false
end

function MapSession:processPendingTransfers()
    if self._pendingWorldTransfer ~= nil and Transition.isTransitionBackgroundFrozen() then
        self:_processWorldTransfer(self._pendingWorldTransfer)
    end
end

function MapSession:dispose()
    self:cancelPendingTransfers()
    if self._gameMap ~= nil then
        self:releaseMap(self._gameMap)
        self._gameMap = nil
    end
end

function MapSession:_applyMapDestination(targetMap, targetPosition, blockTransition)
    if bool(targetMap) and self._mapFile ~= targetMap then
        local transferring = self:isTransferInProgress()
        self._scene:loadMap(targetMap, targetPosition or self._scene:getPlayer():getMapCell())
        -- Map creation may redirect or cancel the incoming transfer.
        if self._mapFile ~= targetMap or (transferring and not self:isTransferInProgress()) then
            return
        end
    end
    self._scene:getGameInstance():applyMapInfo(targetMap, targetPosition)
    if self._gameMap ~= nil and self._gameMap:isWorldMap() then
        assert(targetPosition ~= nil, "World map transfer requires a resolved target position: " .. targetMap)
        local worldMap = self:getGameMap()
        ---@cast worldMap Global.WorldGameMap.WorldGameMap
        worldMap:prepareViewportAt(targetPosition)
        self._environment:updateWorld(worldMap, self._scene:getPlayer(), 0, true)
    end
    if not blockTransition then
        MapSession.RequestTransition()
    end
end

function MapSession:canQueueTransfer()
    return self._pendingWorldTransfer == nil and not self._mapTransferInProgress
end

function MapSession:_queueWorldTransfer(targetMap, targetPosition)
    assert(self:canQueueTransfer(), "A map transfer is already pending")
    self._pendingWorldTransfer = {
        targetMap = targetMap,
        targetPosition = targetPosition:copy(),
    }
    self._mapTransferInProgress = true
    Transition.freezeTransitionBackground()
end

function MapSession:_processWorldTransfer(transferData)
    self._pendingWorldTransfer = nil
    self:_applyMapDestination(transferData.targetMap, transferData.targetPosition, false)
    self._mapTransferInProgress = false
end

function MapSession:gotoMapAndPos(mapPath, pos, blockTransition)
    local targetMap = mapPath
    local targetPosition = pos
    if bool(mapPath) then
        local isChildEntry
        targetMap, targetPosition, isChildEntry = self._mapBuilder:resolveMapDestination(
            mapPath, self:getCurrentRegionMap(), pos
        )
        if targetPosition == nil and bool(isChildEntry) and self._gameMap ~= nil and self._gameMap:isWorldMap()
            and self._mapFile == targetMap then
            targetPosition = self._scene:getPlayer():getMapCell()
            local worldSize = self._gameMap:getSize()
            assert(targetPosition.x >= 0 and targetPosition.y >= 0
                    and targetPosition.x < worldSize.x and targetPosition.y < worldSize.y,
                "Current world position is outside the destination world")
        elseif targetPosition == nil
            and (bool(isChildEntry) or os.path.basename(targetMap) == MapConstants.WORLD_MANIFEST_FILE) then
            targetMap, targetPosition = self._mapBuilder:resolveMapDestination(
                mapPath, self:getCurrentRegionMap(), self._scene:getPlayer():getMapCell()
            )
        end
    end
    ---@cast targetMap string
    local isWorldTarget = bool(targetMap) and os.path.basename(targetMap) == MapConstants.WORLD_MANIFEST_FILE
    if isWorldTarget and not blockTransition and not Transition.isTransitionBackgroundFrozen() then
        assert(targetPosition ~= nil, "World map transfer requires a resolved target position: " .. targetMap)
        self:_queueWorldTransfer(targetMap, targetPosition)
        return
    end
    self:_applyMapDestination(targetMap, targetPosition, blockTransition == true)
end

function MapSession:recordAddedActor(actor)
    local layerName = self:getGameMap():getActorLayer(actor)
    if layerName ~= nil then
        assert(self._mapFile ~= nil, "Scene map path is not loaded")
        self._scene:getGameInstance():recordAddedActor(self._mapFile, actor, layerName)
    end
end

function MapSession:recordActorPosition(actor, position)
    assert(self._mapFile ~= nil, "Scene map path is not loaded")
    self._scene:getGameInstance():recordActorPosition(self._mapFile, actor, position)
    local gameMap = self:getGameMap()
    if gameMap:isWorldMap() then
        local worldMap = gameMap
        ---@cast worldMap Global.WorldGameMap.WorldGameMap
        worldMap:recordWorldActorPosition(actor, position)
    end
end

function MapSession:recordDestroyedActor(actor)
    assert(self._mapFile ~= nil, "Scene map path is not loaded")
    self._scene:getGameInstance():recordDestroyedActor(self._mapFile, actor)
end

function MapSession:recordDestroyedActorTag(actorTag)
    assert(self._mapFile ~= nil, "Scene map path is not loaded")
    if not self._scene:getGameInstance():recordDestroyedActorTag(self._mapFile, actorTag) then
        return
    end
    local gameMap = self:getGameMap()
    if not gameMap:isWorldMap() then
        return
    end
    local worldMap = gameMap
    ---@cast worldMap Global.WorldGameMap.WorldGameMap
    self:suppressWorldActor(worldMap, actorTag)
end

function MapSession:recordTerrainDestructions(layerName, positions)
    if not bool(positions) then
        return
    end
    assert(self._mapFile ~= nil, "Scene map path is not loaded")
    local gameMap = self:getGameMap()
    for _, position in ipairs(positions) do
        if gameMap:isWorldMap() then
            local worldMap = gameMap
            ---@cast worldMap Global.WorldGameMap.WorldGameMap
            local region, localPosition = worldMap:getRegionPosition(position)
            if region ~= nil then
                ---@cast localPosition sf.Vector2i
                self
                    ._scene
                    :getGameInstance()
                    :recordTerrainDestruction(region.path, layerName, localPosition, worldMap:getTerrainTile(
                        layerName, position
                    ))
            end
        else
            self
                ._scene
                :getGameInstance()
                :recordTerrainDestruction(self._mapFile, layerName, position, gameMap:getTerrainTile(
                    layerName, position
                ))
        end
    end
end

function MapSession.StartPreparedTransition()
    Transition.setTransition(nil, MAP_TRANSITION_TIME)
end

function MapSession.RequestTransition()
    Transition.requestTransition(MAP_TRANSITION_NAME, MAP_TRANSITION_TIME)
end

---@diagnostic disable-next-line: unused
function MapSession:releaseMap(gameMap)
    gameMap:disposeStreaming()
end

---@diagnostic disable-next-line: unused
function MapSession:suppressWorldActor(worldMap, actorTag)
    worldMap:suppressActorTag(actorTag)
end

return class(MapSession)
