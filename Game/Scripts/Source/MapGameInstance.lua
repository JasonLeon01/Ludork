local H5Mota = require("Global.H5Mota")
local GameVariables = require("Source.Configs.GameVariables")
local GameInstanceRecords = require("Source.Utils.GameInstance.Records")
local GameInstanceSaveCodec = require("Source.Utils.GameInstance.SaveCodec")
local GameInstanceWorldPersistence = require("Source.Utils.GameInstance.WorldPersistence")
local MapPath = require("Global.Utils.MapPath")
---@class (partial) Source.MapGameInstance
local MapGameInstance = {}

function MapGameInstance:init(skipDefaultPlayer)
    self._playerKeys = {}
    self._players = {}
    self._currentRegion = ""
    ---@type table<string, Source.GameInstance.RecordValue>
    self._variables = deepcopy(GameVariables)
    self._cachedMaps = {}
    self._cachedAddedActors = {}
    self._cachedActorPositions = {}
    self._cachedWorldMovedActors = {}
    self._cachedDestroyedActors = {}
    self._cachedTerrainDestructions = {}
    self._screenshot = nil
    self._newGame = not skipDefaultPlayer
    if skipDefaultPlayer then
        return
    end
    local Player = require("Source.MapActors.Player")
    local GameSystem = require("Source.System")

    self._currentRegion = GameSystem.GetStartRegion()
    local firstPlayer = Player.InitPlayer(GameSystem.GetStartPlayerClassPath())
    firstPlayer:setMapPosition(sf.Vector2f.new(GameSystem.GetStartPos():unpack()))
    GameInstanceRecords.AppendPlayer(self._players, self._playerKeys, firstPlayer)
    self._cachedMaps[GameInstanceRecords.RequirePlayerKey(firstPlayer)] = MapPath.Normalise(GameSystem.GetStartMap())
end

function MapGameInstance:beginPlayTime()
    if not H5Mota.IsEnabled() or self._timing then
        return
    end
    local hard = self._variables.H5MotaDifficulty
    if not Class.isInstance(hard, "string") then
        hard = ""
    end
    ---@cast hard string
    local ms = self._variables.H5MotaPlayMs
    if not math.isFinite(ms) then
        ms = 0
    end
    ---@cast ms number
    H5Mota.BeginGame(self._newGame, hard, math.max(0, math.floor(ms)))
    self._newGame = false
    self._timing = true
end

function MapGameInstance:endPlayTime()
    if self._timing then
        H5Mota.EndGame()
        self._variables.H5MotaPlayMs = H5Mota.GetPlayTime()
        self._timing = false
    end
end

function MapGameInstance:asDict(includeScreenshot)
    local screenshot
    if includeScreenshot ~= false then
        screenshot = self:getScreenshot()
    end
    local data = GameInstanceSaveCodec.Encode({
        playerKeys = self._playerKeys,
        players = self._players,
        currentRegion = self._currentRegion,
        variables = self._variables,
        currentMaps = self._cachedMaps,
        addedActors = self._cachedAddedActors,
        actorPositions = self._cachedActorPositions,
        worldMovedActors = self._cachedWorldMovedActors,
        destroyedActors = self._cachedDestroyedActors,
        terrainDestructions = self._cachedTerrainDestructions,
        screenshot = screenshot,
    })
    if self._timing then
        data.variables.H5MotaPlayMs = H5Mota.GetPlayTime()
    end
    return data
end

function MapGameInstance.FromDict(data)
    local ProjectInstance = require("Source.GameInstance")
    local instance = ProjectInstance.new(true)
    instance:restoreFromData(data)
    return instance
end

function MapGameInstance:restoreFromData(data)
    local state = GameInstanceSaveCodec.Decode(data)
    GameInstanceWorldPersistence.ValidateWorldActorRecordTags(state.addedActors, state.worldMovedActors)
    self._newGame = false
    self._playerKeys = state.playerKeys
    self._players = state.players
    self._currentRegion = state.currentRegion
    self._variables = state.variables
    self._cachedMaps = state.currentMaps
    self._cachedAddedActors = state.addedActors
    self._cachedActorPositions = state.actorPositions
    self._cachedWorldMovedActors = state.worldMovedActors
    self._cachedDestroyedActors = state.destroyedActors
    self._cachedTerrainDestructions = state.terrainDestructions
    self:setScreenshot(state.screenshot)
end

function MapGameInstance:getCurrentMapPath()
    return self._cachedMaps[self._playerKeys[1]]
end

function MapGameInstance:getCurrentRegion()
    return self._currentRegion
end

function MapGameInstance:setCurrentRegion(region)
    self._currentRegion = region
end

function MapGameInstance:setScreenshot(screenshot)
    self._screenshotWrites = nil
    self._committedScreenshot = nil
    self._screenshot = screenshot
end

---@param instance Source.GameInstance.GameInstance
local function collectScreenshotWrites(instance)
    if instance._screenshotWrites == nil then
        return
    end
    for index = #instance._screenshotWrites, 1, -1 do
        local request = instance._screenshotWrites[index]
        local status = request:getStatus()
        if status == "ready" then
            instance._committedScreenshot = request
            instance._screenshot = nil
            local remaining = {}
            for pending = index + 1, #instance._screenshotWrites do
                table.insert(remaining, instance._screenshotWrites[pending])
            end
            instance._screenshotWrites = remaining
            break
        elseif status == "failed" then
            table.remove(instance._screenshotWrites, index)
        end
    end
end

function MapGameInstance:trackSaveScreenshot(request)
    collectScreenshotWrites(self)
    self._screenshotWrites = self._screenshotWrites or {}
    table.insert(self._screenshotWrites, request)
end

function MapGameInstance:getScreenshot()
    collectScreenshotWrites(self)
    if self._committedScreenshot ~= nil then
        self._screenshot = self._committedScreenshot:getScreenshot()
        self._committedScreenshot = nil
    end
    return self._screenshot
end

function MapGameInstance:getVariables()
    return self._variables
end

function MapGameInstance:getVariable(name)
    return self._variables[name]
end

function MapGameInstance:setVariable(name, value)
    self._variables[name] = value
end

function MapGameInstance:getPlayer()
    return self._players[self._playerKeys[1]]
end

function MapGameInstance:setPlayer(playerKey)
    assert(self._players[playerKey] ~= nil, "Player does not exist: " .. tostring(playerKey))
    local index = table.index(self._playerKeys, playerKey)
    if index ~= nil then
        if index > 1 then
            table.remove(self._playerKeys, index)
            table.insert(self._playerKeys, 1, playerKey)
        end
        return
    end
    error("Player key is missing from playerKeys: " .. playerKey)
end

function MapGameInstance:setPlayerByClass(playerClass)
    for index, playerKey in ipairs(self._playerKeys) do
        local player = self:getPlayerByIndex(index - 1)
        if player:getClassPath() == playerClass then
            self:setPlayer(playerKey)
            return
        end
    end
    error("Player class is not in the party: " .. tostring(playerClass))
end

function MapGameInstance:getPlayers()
    return self._players
end

function MapGameInstance:getPlayerKeys()
    return self._playerKeys
end

function MapGameInstance:getPlayerByIndex(index)
    ---@diagnostic disable-next-line: return-type-mismatch, need-check-nil
    return self._players[self._playerKeys[index + 1]]
end

function MapGameInstance:getPlayerByTag(tag)
    for index in ipairs(self._playerKeys) do
        local player = self:getPlayerByIndex(index - 1)
        if player.tag == tag then
            return player
        end
    end
    return nil
end

function MapGameInstance:addPlayerByClass(playerClass, mapPath, position)
    assert(Class.isInstance(mapPath, "string") and bool(mapPath), "Added player map path must be a non-empty string")
    assert(position ~= nil, "Added player position is required")
    local Player = require("Source.MapActors.Player")
    local player = Player.InitPlayer(playerClass)
    player:setMapPosition(sf.Vector2f.new(position:unpack()))
    GameInstanceRecords.AppendPlayer(self._players, self._playerKeys, player)
    self._cachedMaps[GameInstanceRecords.RequirePlayerKey(player)] = MapPath.Normalise(mapPath)
end

function MapGameInstance:removePlayerByClass(playerClass)
    if #self._playerKeys <= 1 then
        return
    end
    for index, playerKey in ipairs(self._playerKeys) do
        local player = self:getPlayerByIndex(index - 1)
        if player:getClassPath() == playerClass then
            table.remove(self._playerKeys, index)
            self._players[playerKey] = nil
            self._cachedMaps[playerKey] = nil
            return
        end
    end
end

function MapGameInstance:applyMapInfo(mapPath, position)
    if bool(mapPath) then
        self._cachedMaps[self._playerKeys[1]] = MapPath.Normalise(mapPath)
    end
    if position ~= nil then
        self:getPlayer():setMapPosition(sf.Vector2f.new(position:unpack()))
    end
end

function MapGameInstance:recordAddedActor(mapPath, actor, layerName)
    local actorRecord = GameInstanceRecords.BuildAddedActorRecord(actor, layerName)
    if actorRecord == nil then
        return
    end
    mapPath = MapPath.Normalise(mapPath)
    local records = self._cachedAddedActors[mapPath] or {}
    self._cachedAddedActors[mapPath] = records
    GameInstanceRecords.UpsertTaggedRecord(records, actorRecord)
end

function MapGameInstance:recordTerrainDestruction(mapPath, layerName, position, tileID)
    GameInstanceRecords.StoreTerrainChange(
        self._cachedTerrainDestructions, MapPath.Normalise(mapPath), layerName, position, tileID
    )
end

function MapGameInstance:getTerrainDestructions(mapPath)
    mapPath = MapPath.Normalise(mapPath)
    return self._cachedTerrainDestructions[mapPath] or {}
end

---@param actor            Engine.Actor
---@param definitionRegion string
---@param currentRegion    string
---@param layerName        string
---@param actorPosition    sf.Vector2i
---@return Source.GameInstance.WorldMovedActorRecord | nil
---@diagnostic disable-next-line: unused
function MapGameInstance:_buildWorldMovedActorRecord(actor, definitionRegion, currentRegion, layerName, actorPosition)
    return GameInstanceRecords.BuildWorldMovedActorRecord(
        actor, definitionRegion, currentRegion, layerName, actorPosition
    )
end

function MapGameInstance:getAddedActors(mapPath)
    return GameInstanceWorldPersistence.GetAddedActors(self, mapPath)
end

function MapGameInstance:recordAddedActorPosition(mapPath, actor, actorPosition)
    return GameInstanceWorldPersistence.RecordAddedActorPosition(self, mapPath, actor, actorPosition)
end

function MapGameInstance:recordActorPosition(mapPath, actor, actorPosition)
    return GameInstanceWorldPersistence.RecordActorPosition(self, mapPath, actor, actorPosition)
end

function MapGameInstance:getActorPositions(mapPath)
    return GameInstanceWorldPersistence.GetActorPositions(self, mapPath)
end

function MapGameInstance:recordWorldMovedActor(
    worldPath, actor, definitionRegion, currentRegion, layerName, actorPosition
)
    return GameInstanceWorldPersistence.RecordWorldMovedActor(
        self, worldPath, actor, definitionRegion, currentRegion, layerName, actorPosition
    )
end

function MapGameInstance:removeWorldMovedActor(worldPath, actorTag)
    return GameInstanceWorldPersistence.RemoveWorldMovedActor(self, worldPath, actorTag)
end

function MapGameInstance:getWorldMovedActors(worldPath)
    return GameInstanceWorldPersistence.GetWorldMovedActors(self, worldPath)
end

function MapGameInstance:_validateWorldActorRecordTags()
    return GameInstanceWorldPersistence.ValidateWorldActorRecordTags(
        self._cachedAddedActors, self._cachedWorldMovedActors
    )
end

function MapGameInstance:recordDestroyedActorTag(mapPath, actorTag)
    return GameInstanceWorldPersistence.RecordDestroyedActorTag(self, mapPath, actorTag)
end

function MapGameInstance:recordDestroyedActor(mapPath, actor)
    return GameInstanceWorldPersistence.RecordDestroyedActor(self, mapPath, actor)
end

function MapGameInstance:getDestroyedActors(mapPath)
    return GameInstanceWorldPersistence.GetDestroyedActors(self, mapPath)
end

return class(MapGameInstance)
