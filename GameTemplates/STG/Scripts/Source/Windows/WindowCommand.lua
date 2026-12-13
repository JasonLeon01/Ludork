local CommandRowController = require("Internal.UIBase.CommandRow.Controller")
local Ui = require("Internal.UIBase.Ui")
local View = require("Internal.UI.Parts.Title.CommandWindow")
local WindowSelectable = require("Internal.UIBase.WindowSelectable")

---@class Source.Windows.WindowCommand.Controller
local Controller = {}

Controller.windowOptions = {
    frame = "CommandWindowFrame",
    content = "CommandContent",
    list = "CommandList",
    scroll = "CommandScrollBox"
}

function Controller:init(commands)
    local list = self.ui.controls.CommandList
    local itemSize = list:getDefaultItemSize()
    local listSize = list:getSize()
    local rootSize = self.ui.root:getSize()
    local height = #commands * itemSize.y
    local windowSize = sf.Vector2u.new(math.ceil(rootSize.x), math.ceil(rootSize.y - listSize.y + height))
    local rowSize = sf.Vector2u.new(math.floor(itemSize.x), math.floor(itemSize.y))
    ---@cast windowSize sf.Vector2u
    ---@cast rowSize sf.Vector2u
    self._rows = self:createCollection(list, CommandRowController)
    list:setSize(sf.Vector2f.new(listSize.x, height))
    self.host:resize(windowSize)
    self.host:setView(self.host:getDefaultView())
    self.ui:prepare(windowSize)
    for _, command in ipairs(commands) do
        self._rows:add(command, rowSize)
    end
    self._rows:layout()
end

function Controller:refresh()
    self:refreshRows()
end

function Controller:refreshRows()
    for _, controller in ipairs(self._rows.items) do
        controller:prepare()
    end
end

return Ui.DefineWindow(View, Controller, WindowSelectable)
