local ConditionalActor = require("Source.MapActors.ConditionalActor")
local GlobalCore = require("GlobalCore")
local StairDirection = require("Enums.StairDirection")
local RegionDict = require("Source.Configs.RegionDict")
local GameSystem = require("Source.System")
local Teleporter = require("Source.MapActors.Teleporter")
local MapPath = require("Global.Utils.MapPath")
local MapConstants = require("Source.Configs.MapConstants")
local Base = require("Source.Scenes.SceneMap.MapSession")
local MapBuilder = require("Source.Mota.MapBuilder")

local Transition = GlobalCore.Transition
local MAP_TRANSFER_WORK_SECONDS = 0.004

---@class (partial) Source.Mota.MapSession
local MapSession = {}

function MapSession:init(scene, environment, preparedEntry)
    Base.init(self, scene, environment, preparedEntry, MapBuilder.new())
    self._pendingTeleporterTransfer = nil
    self._currentRegion = nil
    self._worldTransferMovement = nil
end

function MapSession:invalidateLoadedMap()
    Base.invalidateLoadedMap(self)
    self._currentRegion = nil
end

function MapSession:_queueWorldTransfer(targetMap, targetPosition)
    Base._queueWorldTransfer(self, targetMap, targetPosition)
    local player = self._scene:getPlayer()
    self._worldTransferMovement = { player = player, enabled = player:getMoveEnabled() }
end

function MapSession:_processWorldTransfer(transferData)
    self._worldTransferMovement = nil
    Base._processWorldTransfer(self, transferData)
end

function MapSession:cancelPendingTransfers()
    if self._pendingTeleporterTransfer ~= nil then
        self:_cancelTeleporterTransfer(
            self._pendingTeleporterTransfer.player, self._pendingTeleporterTransfer.moveEnabled
        )
    else
        local movement = self._worldTransferMovement
        self._worldTransferMovement = nil
        if movement ~= nil and not movement.player:isDestroyed() then
            movement.player:setMoveEnabled(movement.enabled)
        end
        Base.cancelPendingTransfers(self)
    end
end

function MapSession:processPendingTransfers()
    if self._pendingTeleporterTransfer ~= nil and Transition.isTransitionBackgroundFrozen() then
        if self._pendingTeleporterTransfer.preparation ~= nil then
            self._mapTransferInProgress = true
            return
        end
        self:_processTeleporterTransfer(self._pendingTeleporterTransfer)
    end
    Base.processPendingTransfers(self)
end

function MapSession:updateRegion()
    local region = MapSession.FindRegionForMap(assert(self._mapFile, "Scene map path is not loaded"))
    self._scene:getGameInstance():setCurrentRegion(region or "")
    if region == self._currentRegion then
        return nil
    end
    self._currentRegion = region
    return region
end

function MapSession:freezeTeleporterDepartureFrame()
    if self._pendingTeleporterTransfer ~= nil and not Transition.isTransitionBackgroundFrozen()
        and not Transition.isTransitionBackgroundFreezePending() then
        Transition.freezeTransitionBackground()
    end
end

function MapSession:resolveRegionMapPath(mapKey)
    return self._mapBuilder:resolveRegionMapPath(mapKey, self:getCurrentRegionMap())
end

function MapSession:buildFloorMapPreview(mapKey, telepoint, previewSize, previewScale, showTelepointMarker)
    return self._mapBuilder:buildFloorMapPreview(
        self._scene:getGameInstance(), self:getCurrentRegionMap(), mapKey, telepoint, previewSize, previewScale,
        showTelepointMarker, self:getGameMap()
    )
end

function MapSession:getFloorMapPreviewState(mapKey)
    local currentMap = self:getCurrentRegionMap()
    if self._previewPaths == nil or self._previewPaths.mapKey ~= mapKey or self._previewPaths.currentMap ~= currentMap then
        self._previewPaths = {
            mapKey = mapKey,
            currentMap = currentMap,
            mapPath = self._mapBuilder:resolveMapPath(mapKey, currentMap),
            currentPath = self._mapBuilder:resolveMapPath(currentMap, nil),
        }
    end
    local revision = self._previewPaths.mapPath == self._previewPaths.currentPath
        and self:getGameMap():getVisibilityRevision()
        or 0
    return self._previewPaths.mapPath, revision,
        self._mapBuilder:getFloorMapPreviewConditionRevision(self._scene:getGameInstance())
end

function MapSession:clearFloorMapPreviewCache()
    self._previewPaths = nil
    self._mapBuilder:clearFloorMapPreviewCache()
end

function MapSession.FindRegionForMap(mapFile)
    local currentName = MapSession.NormaliseRegionMapName(mapFile)
    local currentBaseName = os.path.basename(currentName)
    for region, regionMaps in pairs(RegionDict) do
        for _, regionMap in ipairs(regionMaps) do
            local regionMapName = MapSession.NormaliseRegionMapName(regionMap)
            if regionMapName == currentName
                or (not regionMapName:find("/", 1, true) and regionMapName == currentBaseName) then
                return region
            end
        end
    end
    return nil
end

function MapSession.NormaliseRegionMapName(mapPath)
    return (os.path.splitext(MapPath.Normalise(mapPath)))
end

function MapSession:canQueueTransfer()
    return self._pendingTeleporterTransfer == nil and Base.canQueueTransfer(self)
end

function MapSession:_canRequestTeleporterTransfer(teleporter)
    if not self._scene:isGameplayRequestActive() or not self:canQueueTransfer() or self._gameMap == nil
        or teleporter:isDestroyed() or not teleporter:isVisibleInHierarchy() or teleporter:getMap() ~= self._gameMap then
        return false
    end
    return self._gameMap:getPlayer() ~= nil and bool(self._mapFile)
end

function MapSession:requestFloorStep(teleporter, step)
    assert(step == 1 or step == -1, "Floor transfer step must be 1 or -1")
    if not self:_canRequestTeleporterTransfer(teleporter) then
        return false
    end
    ---@cast self._mapFile string
    local region = MapSession.FindRegionForMap(self._mapFile)
    local regionMaps = region ~= nil and RegionDict[region] or {}
    local currentIndex = Teleporter.FindCurrentMapIndex(regionMaps, self._mapFile)
    if currentIndex == nil then
        return false
    end
    local targetIndex = currentIndex + step
    if targetIndex < 1 or targetIndex > #regionMaps then
        return false
    end
    local targetMapKey = regionMaps[targetIndex]
    ---@cast targetMapKey string
    local anchorPosition = teleporter:getTeleportPosition()
    local targetMap = self:resolveRegionMapPath(targetMapKey)
    local targetStairDirection = step == 1 and StairDirection.Down or StairDirection.Up
    return self:_startTeleporterTransfer(teleporter, targetMap, anchorPosition, true, true, targetStairDirection)
end

function MapSession:requestMapTransfer(teleporter, mapPath, position, record)
    if not self:_canRequestTeleporterTransfer(teleporter) or not bool(mapPath) then
        return false
    end
    local targetMap, targetPosition = self._mapBuilder:resolveMapDestination(
        mapPath, self:getCurrentRegionMap(), position
    )
    assert(targetPosition ~= nil, "Teleporter transfer requires a target position")
    return self:_startTeleporterTransfer(teleporter, targetMap, targetPosition, false, record ~= false)
end

function MapSession:_startTeleporterTransfer(
    teleporter, targetMap, targetPosition, findNearest, record, targetStairDirection
)
    local player = self:getGameMap():getPlayer()
    assert(player ~= nil, "Teleporter transfer requires a player")
    ---@cast player Source.MapActors.Player.Player
    local moveEnabled = player:getMoveEnabled()
    player:setMoveEnabled(false)
    if not self:requestTeleporterTransfer(
        targetMap, targetPosition, moveEnabled, findNearest, record, targetStairDirection
    ) then
        player:setMoveEnabled(moveEnabled)
        return false
    end
    if record then
        local sourcePosition = teleporter:getTeleportPosition()
        local sourceTelepoint = sf.Vector2u.new(sourcePosition.x, sourcePosition.y)
        ---@cast sourceTelepoint sf.Vector2u
        self._scene:getGameInstance():recordTelepoint(assert(self._mapFile), sourceTelepoint, teleporter:getMapTag())
    end
    GameSystem.PlaySE(teleporter.stairSE)
    return true
end

function MapSession:requestTeleporterTransfer(
    targetMap, targetPosition, moveEnabled, findNearest, record, targetStairDirection
)
    if not self:canQueueTransfer() then
        return false
    end
    local savedPosition = targetPosition:copy()
    ---@type Source.Mota.MapSession.PendingTeleporterTransfer
    local pending = {
        player = self._scene:getPlayer(),
        targetMap = targetMap,
        targetPosition = savedPosition,
        moveEnabled = moveEnabled,
        findNearest = findNearest,
        record = record,
        targetStairDirection = targetStairDirection,
    }
    self._pendingTeleporterTransfer = pending
    if PLATFORM == "web" and targetMap ~= self._mapFile
        and os.path.basename(targetMap) ~= MapConstants.WORLD_MANIFEST_FILE then
        ---@async
        local function prepareTransfer()
            pending.prepared = self._mapBuilder:prepareInitialMap(targetMap, MAP_TRANSFER_WORK_SECONDS)
            pending.preparation = nil
        end
        pending.preparation = asyncio.create_required_task(prepareTransfer)
    end
    return true
end

function MapSession:_processTeleporterTransfer(transferData)
    self._pendingTeleporterTransfer = nil
    self._mapTransferInProgress = true
    local targetMap = transferData.targetMap
    local targetPos = transferData.targetPosition
    local moveEnabled = bool(transferData.moveEnabled)
    if self._mapFile ~= targetMap then
        self._preparedEntry = transferData.prepared
    end
    transferData.prepared = nil
    self:gotoMapAndPos(targetMap, targetPos, true)
    local targetGameMap = self:getGameMap()
    local targetPlayer = targetGameMap:getPlayer()
    if targetPlayer == nil then
        self:_cancelTeleporterTransfer(transferData.player, moveEnabled)
        self._mapTransferInProgress = false
        return
    end

    local targetTag = ""
    if transferData.findNearest then
        local targetTeleporter = Teleporter.FindNearestTeleporter(
            targetGameMap:getAllActors(), targetPlayer:getMapCell(), transferData.targetStairDirection
        )
        if targetTeleporter == nil then
            self:_cancelTeleporterTransfer(transferData.player, moveEnabled)
            self._mapTransferInProgress = false
            return
        end
        targetPos = targetTeleporter:getTeleportPosition()
        targetTag = targetTeleporter:getMapTag()
    end
    self:gotoMapAndPos(targetMap, targetPos)
    if transferData.record and self._mapFile ~= nil then
        local savedTelepoint = sf.Vector2u.new(targetPos.x, targetPos.y)
        ---@cast savedTelepoint sf.Vector2u
        self._scene:getGameInstance():recordTelepoint(self._mapFile, savedTelepoint, targetTag)
    end
    ---@cast targetPlayer Source.MapActors.Player.Player
    targetPlayer:setMoveEnabled(moveEnabled)
    self._mapTransferInProgress = false
end

function MapSession:_cancelTeleporterTransfer(player, moveEnabled)
    if self._pendingTeleporterTransfer ~= nil then
        if self._pendingTeleporterTransfer.preparation ~= nil then
            asyncio.cancel_task(self._pendingTeleporterTransfer.preparation)
        end
        self._pendingTeleporterTransfer.prepared = nil
    end
    self._pendingTeleporterTransfer = nil
    self._pendingWorldTransfer = nil
    self._mapTransferInProgress = false
    if not player:isDestroyed() then
        player:setMoveEnabled(moveEnabled)
    end
    Transition.cancelTransitionBackgroundFreeze()
    Transition.cancelPendingTransition()
end

function MapSession:tryCenterSymmetricTeleport()
    local gameMap = self:getGameMap()
    local player = gameMap:getPlayer()
    if player == nil then
        return false
    end
    local size = gameMap:getSize()
    local position = player:getMapCell()
    local targetPosition = sf.Vector2i.new(size.x - 1 - position.x, size.y - 1 - position.y)
    ---@cast targetPosition sf.Vector2i
    if not gameMap:isPassable(player, targetPosition) then
        return false
    end
    player:setMapPosition(sf.Vector2f.new(targetPosition:unpack()))
    gameMap:updateActorOccupancy(player)
    return true
end

function MapSession:tryAdjacentFloorSamePos(step)
    local gameMap = self:getGameMap()
    local player = gameMap:getPlayer()
    if player == nil then
        return false
    end
    if not bool(self._mapFile) then
        return false
    end
    local sourceMap = assert(self._mapFile)
    ---@type string[]
    local regionMaps = RegionDict[self._scene:getGameInstance():getCurrentRegion()] or {}
    local currentIndex = Teleporter.FindCurrentMapIndex(regionMaps, sourceMap)
    if currentIndex == nil then
        return false
    end
    local targetIndex = currentIndex + step
    if targetIndex < 1 or targetIndex > #regionMaps then
        return false
    end

    local targetMapKey = assert(regionMaps[targetIndex], "Adjacent region map index is unavailable")
    local targetMap = self:resolveRegionMapPath(targetMapKey)
    local sourcePosition = player:getMapCell()
    local targetPosition = sf.Vector2i.new(sourcePosition.x, sourcePosition.y)
    ---@cast targetPosition sf.Vector2i
    if not self:_isMapPositionPassable(targetMap, player, targetPosition) then
        return false
    end

    self:gotoMapAndPos(targetMap, targetPosition, true)
    local targetGameMap = self:getGameMap()
    local targetPlayer = targetGameMap:getPlayer()
    if targetPlayer == nil or not targetGameMap:isPassable(targetPlayer, targetPosition) then
        self:gotoMapAndPos(sourceMap, sourcePosition, true)
        return false
    end
    Base.RequestTransition()
    return true
end

function MapSession:_isMapPositionPassable(mapPath, actor, position)
    local mapFile, mapData = self._mapBuilder:loadMapData(mapPath, self:getCurrentRegionMap())
    assert(
        mapData.type ~= MapConstants.WORLD_MAP_TYPE,
        "Floor passability preview does not support world manifests: " .. mapFile
    )
    ---@cast mapData Global.GameMap.MapData
    local gameMap = self._mapBuilder:generateGameMap(mapData, nil, false, true)
    self._mapBuilder:applyPersistentState(gameMap, self._scene:getGameInstance(), mapFile)
    return gameMap:isPassable(actor, position)
end

function MapSession:releaseMap(gameMap)
    ConditionalActor.ReleaseMapMonitors(gameMap)
    Base.releaseMap(self, gameMap)
end

function MapSession:suppressWorldActor(worldMap, actorTag)
    local actor = worldMap:getActorByTag(actorTag)
    if actor ~= nil then
        for _, listed in ipairs(actor:collectTree()) do
            if Class.isInstance(listed, ConditionalActor) then
                ---@cast listed Source.MapActors.ConditionalActor
                listed:releaseConditionMonitor()
            end
        end
    end
    Base.suppressWorldActor(self, worldMap, actorTag)
end

return class(MapSession, Base)
