local Engine = require("Engine")
local GlobalCore = require("GlobalCore")
local WindowTransitionProfile = require("Enums.WindowTransitionProfile")
local GameSystem = require("Source.System")
local Save = require("Source.Save")
local Logging = require("Global.Utils.Logging")
local Ui = require("Internal.UIBase.Ui")
local View = require("Internal.UI.WindowSaveLoad")
local UiLayout = require("Internal.UIBase.UiLayout")
local WindowTransition = require("Internal.UIBase.WindowTransition")
local WindowSaveDetail = require("Source.Windows.WindowSaveLoad.Detail")
local WindowSaveSlot = require("Source.Windows.WindowSaveLoad.Slot")
local WindowSaveTabs = require("Source.Windows.WindowSaveLoad.Tabs")
local SaveLoadMode = require("Enums.SaveLoadMode")
local SaveLoadCloseReason = require("Enums.SaveLoadCloseReason")

local AudioManager = GlobalCore.AudioManager
local Canvas = Engine.Canvas

---@class Source.Windows.WindowSaveLoad.Controller
local Controller = {}

Controller.windowOptions = { hidden = true }

function Controller:init(loadOnly, getSaveSource, onClose, onLoaded)
    self._loadOnly = loadOnly == true
    self._getSaveSource = getSaveSource
    self._onCloseCallback = onClose
    self._onLoadedCallback = onLoaded
    self._mode = SaveLoadMode.LOAD
    self._transitionProfile = WindowTransitionProfile.DEFAULT
    self._tabWindow = nil
    if not self._loadOnly then
        self._tabWindow = self:createChild("TabsAsset", WindowSaveTabs, self.host)
    else
        self.ui.assets["TabsAsset"].root:setVisible(false)
    end
    self._slotWindow = self:createChild("SlotAsset", WindowSaveSlot, self.host)
    self._detailWindow = self:createChild("DetailAsset", WindowSaveDetail)
    if self._loadOnly then
        local tabHeight = self.ui.assets["TabsAsset"].root:getSize().y
        local size = self.ui.root:getSize()
        local bounds = UiLayout.GetCenteredRect(size.x, size.y - tabHeight)
        self.host:setPosition(sf.Vector2f.new(bounds.position.x, bounds.position.y))
        self._slotWindow:setPosition(self._slotWindow:getPosition() - sf.Vector2f.new(0, tabHeight))
        self._detailWindow:setPosition(self._detailWindow:getPosition() - sf.Vector2f.new(0, tabHeight))
    end
    self._lastSlotIndex = nil
    self._openClock = sf.Clock.new()
    self._openedBefore = false
end

function Controller:getTabWindow()
    return self._tabWindow
end

function Controller:getSlotWindow()
    return self._slotWindow
end

function Controller:getDetailWindow()
    return self._detailWindow
end

function Controller:getVisible()
    return self._transition:isBlocking()
end

function Controller:setVisible(visible)
    super(Canvas, self.host).setVisible(visible)
    if self._tabWindow ~= nil then
        self._tabWindow:setVisible(visible)
    end
    self._slotWindow:setVisible(visible)
    self._detailWindow:setVisible(visible)
end

---@param controller Source.Windows.WindowSaveLoad.Controller
---@param active     boolean
local function setInputActive(controller, active)
    if controller._tabWindow ~= nil then
        controller._tabWindow:setActive(active)
    end
    controller._slotWindow:setActive(active)
    if active then
        controller._slotWindow:requestKeyboardFocusAtCursor()
    end
end

function Controller:open(transitionProfile, initialMode, dockPosition)
    if self:hasPendingOperation() then
        return
    end
    if self._scan ~= nil then
        self._scan:cancel()
    end
    self._scan = Save.BeginSlotScan(WindowSaveSlot.MAX_SAVE_SLOTS)
    self._openReady = false
    self._openClock:restart()
    self._transitionProfile = transitionProfile or WindowTransitionProfile.DEFAULT
    ---@type Enums.SaveLoadMode
    local mode = SaveLoadMode.LOAD
    if not self._loadOnly and initialMode == SaveLoadMode.SAVE then
        mode = SaveLoadMode.SAVE
    end
    self._mode = mode
    if self._tabWindow ~= nil then
        self.ui.assets["TabsAsset"].controls["Tabs"]:setSelectedIndex(mode == SaveLoadMode.SAVE and 1 or 0)
    end
    self._slotWindow:resetSelection()
    self._lastSlotIndex = nil
    self._detailWindow:setPreviewEnabled(false)
    if not self._loadOnly then
        local size = self.ui.root:getSize()
        if self._transitionProfile == WindowTransitionProfile.MENU then
            self.host:setPosition(assert(dockPosition, "Menu windows require a dock position"))
        else
            self.host:setPosition(UiLayout.GetCenteredPosition(size.x, size.y))
        end
    end
    setInputActive(self, false)
    self._detailWindow:setActive(false)
    local fadeIn = WindowTransition.GetAnimationNames(self._transitionProfile)
    self._transition:show(fadeIn, function ()
        self.host:setActive(true)
        self._openReady = true
        setInputActive(self, self._scan == nil and not self:hasPendingOperation())
    end)
end

function Controller:close(onHidden)
    if self:hasPendingOperation() then
        return
    end
    self._openReady = false
    if self._scan ~= nil then
        self._scan:cancel()
        self._scan = nil
    end
    self._detailWindow:setPreviewEnabled(false)
    setInputActive(self, false)
    self._detailWindow:setActive(false)
    local _, fadeOut = WindowTransition.GetAnimationNames(self._transitionProfile)
    self._transition:hide(fadeOut, onHidden)
end

function Controller:closeByCancel()
    if self:hasPendingOperation() then
        return
    end
    AudioManager.playSound(GameSystem.GetCancelSE())
    self:_closeWithReason(SaveLoadCloseReason.CANCEL)
end

function Controller:handleTabNavigationInput()
    if self._tabWindow == nil then
        return false
    end
    return self._tabWindow:handleNavigationInput()
end

---@param index integer
function Controller:onTabSelected(index)
    if self._loadOnly then
        return
    end
    local mode = index == 0 and SaveLoadMode.LOAD or SaveLoadMode.SAVE
    if mode == self._mode then
        return
    end
    self._mode = mode
    self._detailWindow:refresh()
end

function Controller:notifySlotIndexMaybeChanged(index)
    if index == self._lastSlotIndex then
        return
    end
    self._lastSlotIndex = index
    self._detailWindow:setSlot(index)
end

function Controller:onSlotConfirm(slot)
    if not self._openReady or self._scan ~= nil or self:hasPendingOperation() then
        return
    end
    local slotNumber = slot + 1
    if self._mode == SaveLoadMode.SAVE then
        self:_handleSave(slotNumber)
    else
        self:_handleLoad(slotNumber)
    end
end

---@param slotNumber integer
function Controller:_handleSave(slotNumber)
    if self._getSaveSource == nil then
        AudioManager.playSound(GameSystem.GetBuzzerSE())
        return
    end
    local instance = self._getSaveSource()
    if instance == nil then
        AudioManager.playSound(GameSystem.GetBuzzerSE())
        return
    end
    self._saveWrite = Save.BeginSaveSlot(slotNumber, instance, GameSystem.GetSavedScreenImage())
    setInputActive(self, false)
end

function Controller:hasPendingOperation()
    return self._saveWrite ~= nil or self._loadRead ~= nil
end

function Controller:onTick(_)
    if self._scan ~= nil and self._scan:pollScan() then
        local scan = self._scan
        self._scan = nil
        local scanError = scan:getScanError()
        if scanError ~= "" then
            Logging.warning("Save slot scan failed: %s", scanError)
        end
        local index = math.max(1, scan:getLatestSlot()) - 1
        self._slotWindow:selectIndex(index, true)
        self._lastSlotIndex = index
        self._detailWindow:setSlot(index)
        self._detailWindow:setPreviewEnabled(true)
        setInputActive(self, self._openReady)
        Logging.info(
            "Save window %s open: %.2f ms until slot selection ready", self._openedBefore and "repeat" or "first",
            self._openClock:getElapsedTime():asMicroseconds() / 1000
        )
        self._openedBefore = true
    end
    if self._loadRead ~= nil and self._loadRead:poll() then
        local request = self._loadRead
        self._loadRead = nil
        local instance = Save.FinishLoadGame(request, self._loadPath)
        if instance == nil then
            AudioManager.playSound(GameSystem.GetBuzzerSE())
            setInputActive(self, true)
            return
        end
        local cue = AudioManager.playSound(GameSystem.GetLoadSE())
        self:_closeWithReason(SaveLoadCloseReason.LOADED, function ()
            if self._onLoadedCallback ~= nil then
                self._onLoadedCallback(instance, cue)
            end
        end)
        return
    end
    if self._saveWrite == nil then
        return
    end
    local status = self._saveWrite:getStatus()
    if status == "pending" then
        return
    end
    self._saveWrite = nil
    if status == "failed" then
        AudioManager.playSound(GameSystem.GetBuzzerSE())
        setInputActive(self, true)
        return
    end
    AudioManager.playSound(GameSystem.GetSaveSE())
    self._detailWindow:refresh()
    self:_closeWithReason(SaveLoadCloseReason.SAVED)
end

---@param slotNumber integer
function Controller:_handleLoad(slotNumber)
    self._loadPath = Save.GetSavePath(slotNumber)
    self._loadRead = Save.BeginLoadGame(self._loadPath)
    setInputActive(self, false)
end

---@param reason   Enums.SaveLoadCloseReason
---@param onHidden function | nil
function Controller:_closeWithReason(reason, onHidden)
    self:close(function ()
        if self._onCloseCallback ~= nil then
            self._onCloseCallback(reason)
        end
        if onHidden ~= nil then
            onHidden()
        end
    end)
end

function Controller:dispose()
    if self._scan ~= nil then
        self._scan:cancel()
        self._scan = nil
    end
    self._loadRead = nil
    self._saveWrite = nil
    self._transition:hideImmediate()
    self._getSaveSource = nil
    self._onCloseCallback = nil
    self._onLoadedCallback = nil
    super(Controller, self).dispose()
end

return Ui.DefineWindow(View, Controller, Canvas)
