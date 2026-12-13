---@meta

---@class Source.Windows.WindowCommand.Controller: Internal.UIBase.UiController
---@field ui    Internal.UI.Parts.Title.CommandWindow
---@field host  Source.Windows.WindowCommand
---@field _rows Internal.UIBase.UiCollection<Internal.UIBase.CommandRow.Controller>
local Controller = {}

--- Size the title menu to the available commands for this build.
---@param commands Internal.UIBase.CommandRow.Controller.Model[]
function Controller:init(commands) end

function Controller:refresh() end

function Controller:refreshRows() end
