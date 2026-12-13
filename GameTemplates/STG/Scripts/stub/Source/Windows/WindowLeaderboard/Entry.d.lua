---@meta Source.Windows.WindowLeaderboard.Entry

---@class Source.Windows.WindowLeaderboard.Entry.Model
---@field rank    integer
---@field userId  string
---@field score   integer
---@field current boolean

---@class Source.Windows.WindowLeaderboard.Entry: Internal.UIBase.UiController
---@field ui    Internal.UI.Parts.WindowLeaderboard.Entry
---@field model Source.Windows.WindowLeaderboard.Entry.Model
---@field new   fun(model: Source.Windows.WindowLeaderboard.Entry.Model): Source.Windows.WindowLeaderboard.Entry
local Entry = {}

function Entry:refresh() end

return Entry
