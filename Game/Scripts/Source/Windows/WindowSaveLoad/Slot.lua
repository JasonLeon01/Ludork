local Engine = require("Engine")
local EventKey = require("Enums.EventKey")
local LocaleCore = require("Source.Locale.Core")
local Ui = require("Internal.UIBase.Ui")
local View = require("Internal.UI.Parts.WindowSaveLoad.WindowSaveSlot")
local WindowSaveSlotRowController = require("Source.Windows.WindowSaveLoad.WindowSaveSlotRow.Controller")
local WindowSelectable = require("Internal.UIBase.WindowSelectable")

local Input = Engine.Input
---@type fun(value: string): string
local LOC = LocaleCore.ApplyStringLocaleFormat

---@class Source.Windows.WindowSaveSlot.Controller
local Controller = {}

Controller.windowOptions = { returnButton = true, hidden = true, list = "SlotList", scroll = "SlotScrollBox" }

Controller.MAX_SAVE_SLOTS = 100
Controller.refreshEvents = { EventKey.LocaleChanged }

---@param controller Source.Windows.WindowSaveSlot.Controller
---@param refresh    boolean
local function updateVisibleRows(controller, refresh)
    local scroll = controller.ui.controls["SlotScrollBox"]
    local height = controller.ui.controls["SlotList"]:getDefaultItemSize().y
    local offset = scroll:getScrollOffset().y
    local first = math.max(1, math.floor(offset / height))
    local last = math.min(#controller._slots, math.ceil((offset + scroll:getSize().y) / height) + 1)
    if not refresh and first == controller._firstSlot and last == controller._lastSlot then
        return
    end
    controller._firstSlot = first
    controller._lastSlot = last
    local format = LOC("SAVEFILE")
    local rows = controller._rows.items
    local capacity = math.max(#rows, last - first + 1)
    for index = 1, capacity do
        local slot = first + (index - first) % capacity
        local row = rows[index]
        if slot > last then
            if row ~= nil then
                row:detachControl(row.root)
                row.model.slot = nil
            end
        elseif row == nil or row.model.slot ~= slot or refresh then
            local text = format:pformat(slot)
            if row == nil then
                row = controller._rows:add({ slot = slot, text = text })
            else
                row.model.slot = slot
                row.model.text = text
                row:prepare()
            end
            row.ui:attachPreparedTo(assert(controller._slots[slot]))
        end
    end
end

function Controller:init(owner)
    self._owner = owner
    self._slots = {}
    local list = self.ui.controls["SlotList"]
    self._rows = self:createCollection(list, WindowSaveSlotRowController)
    local size = self.ui.assets["SaveSlotPlaceholder1"].root:getSize()
    local rect = Engine.ToIntRect(0, 0, size.x, size.y)
    local confirm = self:bindCallback(Controller.confirmSlot)
    for slot = 1, self.host.MAX_SAVE_SLOTS do
        local holder = Engine.ListView.new(rect, size.y, true, 1)
        holder:addConfirmCallback(function ()
            confirm(slot - 1)
        end)
        list:addChild(holder)
        self._slots[slot] = holder
    end
    list:applyPositions()
    self.host:resetSelection()
end

function Controller:onTick(deltaTime)
    WindowSelectable.onTick(self.host, deltaTime)
    updateVisibleRows(self, false)
    self._owner:notifySlotIndexMaybeChanged(self.host.index)
end

function Controller:onKeyDown(kwargs)
    if Input.isActionTriggered(Input.getCancelKeys(), false) then
        self:onReturn()
        Input.isActionTriggered(Input.getCancelKeys(), true)
        return
    end
    if self._owner:handleTabNavigationInput() then
        return
    end
    WindowSelectable.onKeyDown(self.host, kwargs)
end

function Controller:onReturn()
    self._owner:closeByCancel()
end

function Controller:dispose()
    self.host:setListView(nil)
    self._owner = nil
    super(Controller, self).dispose()
end

function Controller:confirmSlot(slot)
    self._owner:onSlotConfirm(slot)
end

function Controller:refresh()
    updateVisibleRows(self, true)
end

return Ui.DefineWindow(View, Controller, WindowSelectable)
