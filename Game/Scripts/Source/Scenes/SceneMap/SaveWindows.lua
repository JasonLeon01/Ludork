local GlobalCore = require("GlobalCore")
local Logging = require("Global.Utils.Logging")
local LazyWindow = require("Internal.UIBase.LazyWindow")
local GameSystem = require("Source.System")
local SaveLoadMode = require("Enums.SaveLoadMode")
local WindowTransitionProfile = require("Enums.WindowTransitionProfile")

local Graphics = GlobalCore.Graphics

---@class (partial) Source.Scenes.SceneMap.SaveWindows
local Windows = {}

function Windows.CaptureScreenSnapshot()
    local clock = sf.Clock.new()
    local canvas = Graphics.getCanvas()
    local sourceTexture = canvas:getTexture()
    local sourceSize = sourceTexture:getSize()
    if sourceSize.x == 0 or sourceSize.y == 0 then
        GameSystem.SetSavedScreenImage(nil)
        return
    end
    local scale = math.min(224 / sourceSize.x, 168 / sourceSize.y, 1)
    local previewSize = sf.Vector2u.new(
        math.max(1, math.floor(sourceSize.x * scale)), math.max(1, math.floor(sourceSize.y * scale))
    )
    ---@cast previewSize sf.Vector2u
    local scaled = sf.RenderTexture.new(previewSize)
    scaled:clear(sf.Color.Black)
    local sprite = sf.Sprite.new(sourceTexture)
    sprite:setScale(sf.Vector2f.new(previewSize.x / sourceSize.x, previewSize.y / sourceSize.y))
    scaled:draw(sprite)
    scaled:display()
    GameSystem.SetSavedScreenImage(scaled:getTexture():copyToImage())
    Logging.info("Save screenshot capture: %.2f ms", clock:getElapsedTime():asMicroseconds() / 1000)
end

function Windows:init(scene, saveGroup)
    self._scene = scene
    self._pendingSaveLoadOpen = nil
    self._saveLoadMovement = nil
    local manager = assert(scene:getUIManager(), "Scene map UI manager is unavailable")
    if saveGroup == nil then
        saveGroup = GlobalCore.FocusGroup.new("save-slot")
        manager:registerFocusGroup(saveGroup)
    end
    self._windowSaveLoad = LazyWindow.new(function ()
        local constructionClock = sf.Clock.new()
        local WindowSaveLoad = require("Source.Windows.WindowSaveLoad")

        local window = WindowSaveLoad.new(
            false,
            function ()
                return self._scene:getGameInstance()
            end,
            function (reason)
                self:onSaveLoadClose(reason)
            end,
            function (inst)
                self._scene:applyLoadedGame(inst)
            end
        )
        window:setZOrder(1)
        local slot = window:getSlotWindow()
        saveGroup:addItem(slot)
        saveGroup.activeOwner = slot
        window:mount(manager)
        Logging.info("Save window construction: %.2f ms", constructionClock:getElapsedTime():asMicroseconds() / 1000)
        return window
    end)
end

function Windows:canOpenMenu()
    local save = self._windowSaveLoad:peek()
    return self._pendingSaveLoadOpen == nil and (save == nil or not save:getVisible())
end

function Windows:openSaveLoadUI(mode)
    if not self:canOpenMenu() then
        return false
    end
    GameSystem.PlaySE(GameSystem.GetDecisionSE())
    self._pendingSaveLoadOpen = mode
    return true
end

function Windows:openSaveUI()
    return self:openSaveLoadUI(SaveLoadMode.SAVE)
end

function Windows:openLoadUI()
    return self:openSaveLoadUI(SaveLoadMode.LOAD)
end

function Windows:afterRender()
    if self._pendingSaveLoadOpen ~= nil then
        Windows.CaptureScreenSnapshot()
        local pending = { mode = self._pendingSaveLoadOpen }
        self._pendingSaveLoadOpen = nil
        local player = self._scene:getPlayer()
        self._saveLoadMovement = { player = player, enabled = player:getMoveEnabled() }
        player:setMoveEnabled(false)
        self._windowSaveLoad:get():open(WindowTransitionProfile.DEFAULT, pending.mode)
        self._scene:blockMapInput(2)
    end
end

function Windows:onSaveLoadClose(_reason)
    local movement = self._saveLoadMovement
    self._saveLoadMovement = nil
    if movement ~= nil and movement.player == self._scene:getPlayer() and not movement.player:isDestroyed() then
        movement.player:setMoveEnabled(movement.enabled)
        self._scene:blockMapInput(1)
    end
end

function Windows:cancelPendingRequests()
    self._pendingSaveLoadOpen = nil
end

function Windows:rebindPlayer()
    self._saveLoadMovement = nil
end

function Windows:dispose()
    self._windowSaveLoad:dispose()
end

return class(Windows)
