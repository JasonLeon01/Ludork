local Ui = require("Internal.UIBase.Ui")
local View = require("Internal.UI.Parts.WindowLeaderboard.Entry")

---@class (partial) Source.Windows.WindowLeaderboard.Entry
local Entry = {}

function Entry:refresh()
    self.ui.controls.Highlight:setVisible(self.model.current)
    self:setText("Rank", string.format("%02d", self.model.rank))
    self:setText("Player", self.model.userId:sub(-8))
    self:setText("Points", string.format("%07d", self.model.score))
end

return Ui.Define(View, Entry)
