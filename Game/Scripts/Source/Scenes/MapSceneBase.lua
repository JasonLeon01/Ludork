local Engine = require("Engine")
local GlobalCore = require("GlobalCore")
local GlobalFunctions = require("GlobalFunctions")
local EventKey = require("Enums.EventKey")
local Logging = require("Global.Utils.Logging")
local GameSystem = require("Source.System")
local MapBuilder = require("Source.SceneComponents.MapBuilder")
local MapSession = require("Source.Scenes.SceneMap.MapSession")
local SaveWindows = require("Source.Scenes.SceneMap.SaveWindows")
local Environment = require("Source.Scenes.SceneMap.Environment")

local SceneBase = GlobalCore.SceneBase
local Graphics = GlobalCore.Graphics
local SceneManager = GlobalCore.SceneManager
local Transition = GlobalCore.Transition
local Input = Engine.Input
local ManagerFunctions = GlobalFunctions.Manager

---@class (partial) Source.Scenes.MapSceneBase
local Scene = {}

function Scene:setInst(inst)
    self.inst = inst
end

---@async
function Scene:prepareInitialMap()
    local startMap = self.inst:getCurrentMapPath() or GameSystem.GetStartMap()
    self._preparedEntry = MapBuilder.new():prepareInitialMap(startMap)
end

---@param visible boolean
local function setVirtualJoystickVisible(visible)
    local joystick = VIRTUAL_JOYSTICK_OBJ
    if joystick ~= nil then
        joystick:setVisible(visible)
    end
end

function Scene:onEnter()
    setVirtualJoystickVisible(true)
    self._environment:enter(self:getGameMap(), self.player)
    self.inst:beginPlayTime()
    Transition.setTransition()
end

function Scene:onFixedTick(fixedDelta)
    if not self._maps:isTransferInProgress() then
        self:getGameMap():onFixedTick(fixedDelta)
    end
    return super(Scene, self).onFixedTick(fixedDelta)
end

function Scene:onInput()
    if not self._maps:canQueueTransfer() or self:isInputBlocked() or not (Input.isKeyPressed() or Input.isKeyReleased()) then
        return
    end
    local HotKey = require("Source.Configs.HotKey")

    for key, hotKeyConfig in pairs(HotKey) do
        if Class.isInstance(self, hotKeyConfig.Scene) and hotKeyConfig.Filter ~= nil
            and table.contains(hotKeyConfig.Filter, "casual") then
            ---@cast self Source.Scenes.SceneMap.SceneMap
            local functionWhenPressed = hotKeyConfig.FunctionWhenPressed
            if functionWhenPressed ~= nil and Input.getKeyPressed(key, false) then
                if functionWhenPressed(self) then
                    Input.getKeyPressed(key, true)
                end
            end
            local functionWhenReleased = hotKeyConfig.FunctionWhenReleased
            if functionWhenReleased ~= nil and Input.getKeyReleased(key, false) then
                if functionWhenReleased(self) then
                    Input.getKeyReleased(key, true)
                end
            end
        end
    end
end

function Scene:_drawSceneAnims()
    local animSnapshot = self:getAnims()
    if not bool(animSnapshot) then
        return
    end
    local gameMap = self:getGameMap()
    Graphics.setWindowMapView(gameMap:getMapViewRect())
    for _, anim in ipairs(animSnapshot) do
        local worldPosition = anim:getPosition()
        local drawPosition = gameMap:worldToMapViewPosition(worldPosition)
        anim:setPosition(drawPosition)
        Graphics.draw(anim)
        anim:setPosition(worldPosition)
    end
    Graphics.setWindowDefaultView()
end

function Scene:blockMapInput(frames)
    self._mapInputBlockFrames = math.max(self._mapInputBlockFrames, frames or 1)
end

function Scene:isGameplayRequestActive()
    return self._gameplayRequestsActive and SceneManager.getScene() == self
end

function Scene:getGameInstance()
    return self.inst
end

function Scene:getPlayer()
    return self.player
end

function Scene:peekGameMap()
    if not Class.hasOwnField(self, "_maps") then
        return nil
    end
    return self._maps:peekGameMap()
end

function Scene:getGameMap()
    return self._maps:getGameMap()
end

function Scene:gotoMapAndPos(mapPath, pos, blockTransition)
    return self._maps:gotoMapAndPos(mapPath, pos, blockTransition)
end

function Scene:recordAddedActor(actor)
    return self._maps:recordAddedActor(actor)
end

function Scene:recordActorPosition(actor, position)
    return self._maps:recordActorPosition(actor, position)
end

function Scene:recordDestroyedActor(actor)
    return self._maps:recordDestroyedActor(actor)
end

function Scene:recordDestroyedActorTag(actorTag)
    return self._maps:recordDestroyedActorTag(actorTag)
end

function Scene:recordTerrainDestructions(layerName, positions)
    return self._maps:recordTerrainDestructions(layerName, positions)
end

function Scene:openSaveUI()
    return self._windows:openSaveUI()
end

function Scene:openLoadUI()
    return self._windows:openLoadUI()
end

function Scene:playBgm(bgm, bgmFilter)
    return self._environment:playBgm(bgm, bgmFilter)
end

function Scene:setBgmFilter(attr, value)
    return self._environment:setBgmFilter(attr, value)
end

function Scene:setBgsFilter(attr, value)
    return self._environment:setBgsFilter(attr, value)
end

function Scene:onCreate()
    self._gameplayRequestsActive = true
    self._mapInputBlockFrames = 0
    local uiManager = assert(self:getUIManager(), "Scene map UI manager is unavailable")
    uiManager:setFocusNavigationEnabled(true)
    self.player = self.inst:getPlayer()
    self._environment = Environment.new()
    self:_createMapServices()
    self._preparedEntry = nil
    ---@type Source.Scenes.MapSceneBase[]
    local sceneRef = setmetatable({ self }, { __mode = "v" })
    self._localeChangedToken = Engine.subscribe(EventKey.LocaleChanged, function ()
        local scene = sceneRef[1]
        if scene ~= nil then
            scene:refreshLocale()
        end
    end)
    local startMap = self.inst:getCurrentMapPath() or GameSystem.GetStartMap()
    self:gotoMapAndPos(startMap, nil, true)
end

function Scene:_createMapServices()
    self._maps = MapSession.new(self, self._environment, self._preparedEntry)
    self._windows = SaveWindows.new(self)
end

function Scene:_cancelInteractions()
    self:cancelTimers()
    self._maps:cancelActorOperations()
end

function Scene:_cancelPendingRequests()
    self._windows:cancelPendingRequests()
    self._maps:cancelPendingTransfers()
end

function Scene:onQuit()
    setVirtualJoystickVisible(false)
    self.inst:endPlayTime()
    self:_cancelPendingRequests()
    self:_cancelInteractions()
    ManagerFunctions.stopVoice()
    self._environment:quit()
end

function Scene:onDestroy()
    self:_cancelPendingRequests()
    self:_cancelInteractions()
    self._gameplayRequestsActive = false
    if self._localeChangedToken ~= nil then
        Engine.unsubscribe(self._localeChangedToken)
        self._localeChangedToken = nil
    end
    ManagerFunctions.stopVoice()
    self:_disposeMapServices()
    self._environment:dispose()
end

function Scene:_disposeMapServices()
    self._maps:dispose()
    self._windows:dispose()
end

function Scene:refreshLocale()
    self._maps:refreshLocale()
end

function Scene:onTick(deltaTime)
    self._environment:updateAudio(deltaTime)
    self:_tickMap(deltaTime)
    return super(Scene, self).onTick(deltaTime)
end

function Scene:_tickMap(deltaTime)
    if self._maps:isTransferInProgress() then
        return
    end
    local gameMap = self:getGameMap()
    gameMap:onTick(deltaTime)
    gameMap:updateAutoTileAnimation(deltaTime)
    self._environment:updateWorld(gameMap, self.player, deltaTime)
end

function Scene:onLateTick(deltaTime)
    if not self._maps:isTransferInProgress() then
        if self._mapInputBlockFrames > 0 then
            self._mapInputBlockFrames = self._mapInputBlockFrames - 1
        end
        self:getGameMap():onLateTick(deltaTime)
    end
    return super(Scene, self).onLateTick(deltaTime)
end

function Scene:loadMap(mapPath, initialPosition)
    self:_cancelInteractions()
    Logging.info("Loading map: %s", mapPath)
    local startTime = perfCounter()
    local mapFile, mapData = self._maps:replaceMap(mapPath, initialPosition)
    if self._maps:getMapFile() == mapFile then
        self._environment:applyMap(self:getGameMap(), mapData)
    end
    Logging.info("Loaded map %s in %.3fs", mapFile, perfCounter() - startTime)
    return mapFile
end

function Scene:_renderMap(_deltaTime)
    self:getGameMap():show()
end

function Scene:_renderHandle(deltaTime)
    self:_renderMap(deltaTime)
    super(Scene, self)._renderHandle(deltaTime)
    local renderedMap = self:getGameMap()
    self._maps:processPendingTransfers()
    if not self._maps:isTransferInProgress() and self:getGameMap() == renderedMap then
        self._windows:afterRender()
    end
end

function Scene:applyLoadedGame(inst)
    self:_cancelPendingRequests()
    self:_cancelInteractions()
    self.inst:endPlayTime()
    self.inst = inst
    self:_bindPlayer()
    self:gotoMapAndPos(inst:getCurrentMapPath() or GameSystem.GetStartMap(), self.player:getMapCell())
    inst:beginPlayTime()
end

function Scene:_bindPlayer()
    self.player = self.inst:getPlayer()
    self._maps:invalidateLoadedMap()
end

return class(Scene, SceneBase)
