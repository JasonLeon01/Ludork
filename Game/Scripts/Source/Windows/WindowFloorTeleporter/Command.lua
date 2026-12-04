local CommandRowController = require("Internal.UIBase.CommandRow.Controller")
local Ui = require("Internal.UIBase.Ui")
local View = require("Internal.UI.Parts.WindowFloorTeleporter.WindowFloorMapCommand")
local WindowSelectable = require("Internal.UIBase.WindowSelectable")

---@class Source.Windows.WindowFloorMapCommand.Controller
local Controller = {}

Controller.windowOptions = { returnButton = true, hidden = true, list = "CommandList", scroll = "CommandScrollBox" }

function Controller:init(owner)
    self._owner = owner
    self._mapKeys = {}
    self._commands = self:createCollection(self.ui.controls["CommandList"], CommandRowController)
end

function Controller:refreshMaps(entries, selectedMapKey)
    local previousMapKey = selectedMapKey or self:getCurrentMapKey()
    self._mapKeys = {}
    self._commands:clear()
    for index, entry in ipairs(entries) do
        self._mapKeys[index] = entry[1]
        self._commands:add({
            text = entry[2],
            callback = self:bindCallback(Controller.activateTelepointSelector)
        })
    end
    self:refreshRows()
    if selectedMapKey ~= nil or previousMapKey == nil then
        self.host:resetSelection()
    end
    if not bool(self._mapKeys) then
        self.host.index = nil
    else
        local previousIndex = nil
        if previousMapKey ~= nil then
            local index = table.index(self._mapKeys, previousMapKey)
            if index ~= nil then
                previousIndex = index - 1
            end
        end
        self.host:selectIndex(previousIndex or 0, true)
    end
    self:notifyMapIndexMaybeChanged(self.host.index)
end

function Controller:refreshMapNames()
    local scroll = self.ui.controls["CommandScrollBox"]
    local offset = scroll:getScrollOffset()
    for index, row in ipairs(self._commands.items) do
        row.model.text = self._owner:getMapDisplayName(assert(self._mapKeys[index]))
    end
    self:refreshRows()
    scroll:setScrollOffset(offset)
end

function Controller:getCurrentMapKey()
    if self.host.index == nil or self.host.index >= #self._mapKeys then
        return nil
    end
    return self._mapKeys[self.host.index + 1]
end

function Controller:onTick(deltaTime)
    WindowSelectable.onTick(self.host, deltaTime)
    self:afterTick()
end

function Controller:onReturn()
    self._owner:closeByCancel()
end

function Controller:activateTelepointSelector()
    self._owner:activateTelepointSelector()
end

function Controller:notifyMapIndexMaybeChanged(index)
    self._owner:notifyMapIndexMaybeChanged(index)
end

function Controller:refreshRows()
    local itemSize = self.ui.controls["CommandList"]:getDefaultItemSize()
    for _, row in ipairs(self._commands.items) do
        row:prepareForList(itemSize)
    end
    self.ui.controls["CommandList"]:invalidatePositions()
    self._commands:layout()
end

function Controller:afterTick()
    self:notifyMapIndexMaybeChanged(self.host.index)
end

return Ui.DefineWindow(View, Controller, WindowSelectable)
