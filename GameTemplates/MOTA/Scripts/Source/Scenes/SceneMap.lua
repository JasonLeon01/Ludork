local Engine = require("Engine")
local GlobalCore = require("GlobalCore")
local PlayerChangeKind = require("Enums.PlayerChangeKind")
local MotaEventKey = require("Enums.MotaEventKey")
local MapSceneBase = require("Source.Scenes.MapSceneBase")
local GameplayScene = require("Source.Gameplay.GameplayScene")
local MapClickAutoPath = require("Source.SceneComponents.MapClickAutoPath")
local MapSession = require("Source.Mota.MapSession")
local Dialogue = require("Source.Scenes.SceneMap.Dialogue")
local Windows = require("Source.Scenes.SceneMap.Windows")
local RegionTitleController = require("Source.Scenes.SceneMap.RegionTitle.Controller")
local PlayerAttrHUD = require("Source.Windows.HUDPlayerAttr")
local TutorialController = require("Source.SceneComponents.Tutorial")

local Display = GlobalCore.Display
local SceneManager = GlobalCore.SceneManager
local Transition = GlobalCore.Transition
local Input = Engine.Input

---@param sceneRef Source.Scenes.SceneMap.SceneMap[]
---@param action   fun(scene: Source.Scenes.SceneMap.SceneMap): boolean
---@return fun(): boolean
local function bindSceneShortcut(sceneRef, action)
    return function ()
        local scene = sceneRef[1]
        if scene ~= nil and scene._maps:canQueueTransfer() then
            return action(scene)
        end
        return false
    end
end

---@class Source.Scenes.SceneMap.SceneMap: Source.Gameplay.GameplayScene
local Scene = {}

function Scene:_createMapServices()
    self._gameOverRequest = nil
    self._mapClickMoveBlockedUntilLateTick = false
    self._maps = MapSession.new(self, self._environment, self._preparedEntry)
    self._dialogue = Dialogue.new(self)
    self._windows = Windows.new(self)
    self._tutorials = TutorialController.new(self)
    ---@type Source.Scenes.SceneMap.SceneMap[]
    local sceneRef = setmetatable({ self }, { __mode = "v" })
    self._playerHUD = PlayerAttrHUD.new(
        self.inst,
        function ()
            local scene = sceneRef[1]
            if scene ~= nil and scene._maps:canQueueTransfer() then
                scene:openMenu()
            end
        end,
        {
            enemyBook = bindSceneShortcut(sceneRef, Scene.showEnemyBook),
            floorTeleporter = bindSceneShortcut(sceneRef, Scene.showFloorTeleporter),
            shopRecords = bindSceneShortcut(sceneRef, Scene.showShopRecords),
        }
    )
    self._regionTitleUI = RegionTitleController.new(Display.getGameSize())
    self._regionTitleUI:prepare()
    self._playerHUD:mount(assert(self:getUIManager()))
end

function Scene:cancelAutoPath()
    MapClickAutoPath.CancelForMap(self:getGameMap())
end

function Scene:_interruptGameClear(resumePlay)
    local session = self._gameClear
    if session == nil then
        return
    end
    session.operation:cancel()
    asyncio.cancel_task(session.task)
    self._gameClear = nil
    if resumePlay and self:canSubmitScore() then
        self.inst:beginPlayTime()
    end
end

function Scene:_cancelInteractions()
    self:_interruptGameClear(false)
    self:_updateVirtualJoystickMovement(false)
    MapSceneBase._cancelInteractions(self)
    self._gameOverRequest = nil
    self._dialogue:cancel()
    self._windows:cancelAsyncOperations()
    self._tutorials:cancel()
end

function Scene:_disposeMapServices()
    self._tutorials:dispose()
    self._maps:dispose()
    self._dialogue:dispose()
    self._windows:dispose()
    self._playerHUD:dispose()
    self._regionTitleUI:dispose()
end

function Scene:refreshLocale()
    MapSceneBase.refreshLocale(self)
    self._tutorials:refreshLocale()
    self._dialogue:refreshLocale()
    self._windows:refreshLocale()
end

function Scene:onTick(deltaTime)
    if self._gameClear ~= nil and not self:canSubmitScore() then
        self:_interruptGameClear(false)
    end
    self._tutorials:update()
    return MapSceneBase.onTick(self, deltaTime)
end

function Scene:_tickMap(deltaTime)
    self._dialogue:update()
    if LUDORK_ENABLE_VIRTUAL_JOYSTICK then
        self._playerHUD:setVirtualJoystickBounds(Input.getVirtualJoystickBounds())
    end
    if self._maps:isTransferInProgress() then
        self:_updateVirtualJoystickMovement(false)
        self:blockMapInput(1)
        return
    end
    self._mapClickMoveBlockedUntilLateTick = self:_isMapClickMoveBlocked()
    self:_updateVirtualJoystickMovement(not self._mapClickMoveBlockedUntilLateTick)
    MapSceneBase._tickMap(self, deltaTime)
    self._regionTitleUI:update(deltaTime)
    if self._maps:canQueueTransfer() and self._windows:canOpenMenu() and Scene.IsMenuOpenTriggered() then
        self:openMenu()
    end
end

function Scene:onLateTick(deltaTime)
    if self._maps:isTransferInProgress() then
        return super(Scene, self).onLateTick(deltaTime)
    end
    self._maps:collectAfterFloorChange()
    if self._mapClickMoveBlockedUntilLateTick or self:_isMapClickMoveBlocked() then
        Scene.ConsumeMapClickMoveInput()
        self._mapClickMoveBlockedUntilLateTick = false
    end
    if self._mapInputBlockFrames > 0 then
        Scene.ConsumeMapClickMoveInput()
    end
    return super(Scene, self).onLateTick(deltaTime)
end

function Scene:loadMap(mapPath, initialPosition)
    local mapFile = MapSceneBase.loadMap(self, mapPath, initialPosition)
    if self._maps:getMapFile() ~= mapFile then
        return assert(self._maps:getMapFile())
    end
    local region = self._maps:updateRegion()
    if region ~= nil then
        Scene.ShowRegionTitle(region)
    end
    Engine.publish(MotaEventKey.PlayerChanged, { owner = self.player, kind = PlayerChangeKind.Map })
    return mapFile
end

function Scene:_renderMap(deltaTime)
    self._maps:updateFloorPreparation()
    self._tutorials:updateUI(deltaTime)
    MapSceneBase._renderMap(self, deltaTime)
    self._maps:freezeTeleporterDepartureFrame()
end

function Scene:_bindPlayer()
    MapSceneBase._bindPlayer(self)
    self._windows:rebindPlayer()
    self._playerHUD:setInstance(self.inst)
end

function Scene:applyPrimaryPlayer()
    self:_cancelPendingRequests()
    self:_cancelInteractions()
    self:_bindPlayer()
    local mapPath = assert(self.inst:getCurrentMapPath(), "Primary player has no stored map")
    self:gotoMapAndPos(mapPath, self.player:getMapCell())
end

function Scene:_drawCommonTipOverlay()
    super(Scene, self)._drawCommonTipOverlay()
    if self._regionTitleUI:getVisible() then
        self._regionTitleUI:draw()
    end
    self._tutorials:draw()
end

function Scene.IsMenuOpenTriggered()
    return Input.isMouseButtonTriggered(sf.Mouse.Button.Right, true)
        or Input.isAnyJoystickButtonTriggered(Engine.JoystickButton.getMenu(), true)
end

function Scene.ConsumeMapClickMoveInput()
    Input.isMouseButtonTriggered(sf.Mouse.Button.Left, true)
    Input.isTouchTap(true)
    Input.isTouchTriggered(true)
end

function Scene:_isMapClickMoveBlocked()
    return self:isTutorialBlocking() or self:isDialogueBlocking()
        or self._windows:isBlocking() or self._mapInputBlockFrames > 0
end

function Scene:_updateVirtualJoystickMovement(mapInputEnabled)
    if LUDORK_ENABLE_VIRTUAL_JOYSTICK then
        Input.setVirtualJoystickMovementEnabled(mapInputEnabled and not self:isInputBlocked()
                and self.player:getMoveEnabled() and not self.player:getForbiddenMoving()
                and not Transition.isTransitionPending() and not Transition.isInTransition())
        self.player:setVirtualJoystickMoveOffset(Input.getVirtualJoystickMoveOffset())
    end
end

function Scene:isTutorialBlocking()
    return self._tutorials:isBlocking()
end

function Scene:isDialogueBlocking()
    return self._gameClear ~= nil or self._dialogue:isBlocking()
end

function Scene:canSubmitScore()
    return self:isGameplayRequestActive() and self._gameOverRequest == nil
        and not self.player:isDestroyed() and self.player.attributes.HP > 0
        and (self._gameClear == nil or self._gameClear.operation:getStatus() == Engine.AsyncOperation.PENDING)
end

function Scene:runGameClear(settle)
    if self._gameClear ~= nil then
        return self._gameClear.operation
    end
    local operation = Engine.AsyncOperation.new()
    if not self:canSubmitScore() then
        operation:cancel()
        return operation
    end
    local task = asyncio.create_required_task(function ()
        local enabled = self.player:getMoveEnabled()
        self.player:setMoveEnabled(false)
        local _ <close> = setmetatable({}, {
            __close = function ()
                self._gameClear = nil
                if not self.player:isDestroyed() then
                    self.player:setMoveEnabled(enabled)
                    self:blockMapInput(2)
                end
                if operation:getStatus() == Engine.AsyncOperation.PENDING then
                    operation:cancel()
                end
            end,
        })
        if self:canSubmitScore() then
            settle(self, self._windows, self._dialogue)
            if self:canSubmitScore() then
                operation:complete(true)
            end
        end
    end)
    self._gameClear = { operation = operation, task = task }
    return operation
end

function Scene:requestGameOver(player, delay)
    assert(math.isFinite(delay) and delay >= 0, "Game over delay must be finite and non-negative")
    local gameMap = self._maps:peekGameMap()
    if not self:isGameplayRequestActive() or gameMap == nil or player ~= self.player or gameMap:getPlayer() ~= player
        or player:isDestroyed() or player:getMap() ~= gameMap or self._gameOverRequest ~= nil then
        return
    end
    local request = { player = player, gameMap = gameMap }
    self._gameOverRequest = request
    self:_interruptGameClear(false)
    local function finishGameOver()
        if not self:isGameplayRequestActive() or self._gameOverRequest ~= request or self.player ~= request.player
            or self._maps:peekGameMap() ~= request.gameMap or request.gameMap:getPlayer() ~= request.player
            or request.player:isDestroyed() or request.player:getMap() ~= request.gameMap then
            return
        end
        local SceneGameOver = require("Source.Scenes.SceneGameOver")

        self._gameplayRequestsActive = false
        self._gameOverRequest = nil
        SceneManager.setScene(SceneGameOver.new())
    end
    if delay == 0 then
        finishGameOver()
    else
        self:addTimer(delay, finishGameOver)
    end
end

function Scene:showMessage(name, message, refActor, localeArgs)
    return self:showMessageWithContext(name, message, refActor, localeArgs, Dialogue.CaptureLocalVars())
end

function Scene:showMessageWithContext(name, message, refActor, localeArgs, localVars)
    self:_interruptGameClear(true)
    return self._dialogue:showMessage(name, message, refActor, localeArgs, localVars)
end

function Scene:showVoiceMessage(name, message, voiceFileName, refActor, minDistance, spatial)
    return self:showVoiceMessageWithContext(
        name, message, voiceFileName, refActor, minDistance, spatial, Dialogue.CaptureLocalVars()
    )
end

function Scene:showVoiceMessageWithContext(name, message, voiceFileName, refActor, minDistance, spatial, localVars)
    self:_interruptGameClear(true)
    return self._dialogue:showVoiceMessage(name, message, voiceFileName, refActor, minDistance, spatial, localVars)
end

function Scene:showSelection(name, options, refActor, allowCancel, localeArgs)
    return self:showSelectionWithContext(name, options, refActor, allowCancel, localeArgs, Dialogue.CaptureLocalVars())
end

function Scene:showSelectionWithContext(name, options, refActor, allowCancel, localeArgs, localVars)
    self:_interruptGameClear(true)
    return self._dialogue:showSelection(name, options, refActor, allowCancel, localeArgs, localVars)
end

function Scene:requestFloorStep(teleporter, step)
    return self._maps:requestFloorStep(teleporter, step)
end

function Scene:requestMapTransfer(teleporter, mapPath, position, record)
    return self._maps:requestMapTransfer(teleporter, mapPath, position, record)
end

function Scene:requestTeleporterTransfer(
    targetMap, targetPosition, moveEnabled, findNearest, record, targetStairDirection
)
    return self._maps:requestTeleporterTransfer(
        targetMap, targetPosition, moveEnabled, findNearest, record, targetStairDirection
    )
end

function Scene:tryCenterSymmetricTeleport()
    return self._maps:tryCenterSymmetricTeleport()
end

function Scene:tryAdjacentFloorSamePos(step)
    return self._maps:tryAdjacentFloorSamePos(step)
end

function Scene:resolveRegionMapPath(mapKey)
    return self._maps:resolveRegionMapPath(mapKey)
end

function Scene:buildFloorMapPreview(mapKey, telepoint, previewSize, previewScale, showTelepointMarker)
    return self._maps:buildFloorMapPreview(mapKey, telepoint, previewSize, previewScale, showTelepointMarker)
end

function Scene:clearFloorMapPreviewCache()
    return self._maps:clearFloorMapPreviewCache()
end

function Scene:showEnemyBook()
    return self._windows:showEnemyBook()
end

function Scene:showFloorTeleporter()
    return self._windows:showFloorTeleporter()
end

function Scene:showShopRecords()
    return self._windows:showShopRecords()
end

function Scene:openMenu()
    return self._windows:openMenu()
end

function Scene:openItemUI()
    return self._windows:openItemUI()
end

function Scene:openEquipUI()
    return self._windows:openEquipUI()
end

function Scene:quickSave()
    return self._windows:quickSave()
end

function Scene:quickLoad()
    return self._windows:quickLoad()
end

function Scene:openPlayerName()
    return self._windows:openPlayerName()
end

function Scene:openShop(buyItemIDs, canSell, actor)
    return self._windows:openShop(buyItemIDs, canSell, actor)
end

function Scene:openAttrShop(actor, shopName, shopDescription, abilities, priceRef, priceIncrement, moneyName)
    return self._windows:openAttrShop(actor, shopName, shopDescription, abilities, priceRef, priceIncrement, moneyName)
end

function Scene:getFloorMapPreviewRevision(mapKey)
    return self._maps:getFloorMapPreviewState(mapKey)
end

function Scene.FindRegionForMap(mapFile)
    return MapSession.FindRegionForMap(mapFile)
end

function Scene.NormaliseRegionMapName(mapPath)
    return MapSession.NormaliseRegionMapName(mapPath)
end

function Scene.ShowRegionTitle(region)
    RegionTitleController.Publish({
        region = region,
    })
end

return class(Scene, GameplayScene)
