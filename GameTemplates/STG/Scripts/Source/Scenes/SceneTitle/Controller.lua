local Engine = require("Engine")
local Net = require("Global.Net")
local SourceSystem = require("Source.System")
local EventKey = require("Enums.EventKey")
local WindowCommand = require("Source.Windows.WindowCommand")
local Ui = require("Internal.UIBase.Ui")
local View = require("Internal.UI.Title")

---@class Source.Scenes.SceneTitle.Controller
local SceneTitleController = {}

SceneTitleController.refreshEvents = { EventKey.LocaleChanged }

function SceneTitleController:bind()
    self._commandModels = {
        {
            localeKey = "TITLE_START",
            callback = function ()
                self.model:startGame()
            end
        },
        {
            localeKey = "TITLE_CONTINUE",
            callback = function ()
                self.model:openLoad()
            end
        },
        {
            localeKey = "TITLE_CONFIG",
            callback = function ()
                self.model:toggleConfig()
            end
        }
    }
    if Net.IsEnabled() then
        table.insert(self._commandModels, 3, {
            localeKey = "STG_LEADERBOARD",
            callback = self:bindCallback(SceneTitleController.openLeaderboard)
        })
    end
    if not LUDORK_MOBILE and PLATFORM ~= "web" then
        self._commandModels[#self._commandModels + 1] = {
            localeKey = "TITLE_EXIT",
            callback = function ()
                self.model:exitGame()
            end
        }
    end
    self._windowCommand = self:createChild("CommandPanel", WindowCommand, self._commandModels)
    local savePath = Engine.getSavePath()
    self._windowCommand:selectIndex(os.path.isdir(savePath) and bool(os.listdir(savePath)) and 1 or 0)
end

function SceneTitleController:openLeaderboard()
    if self._leaderboard == nil then
        local WindowLeaderboard = require("Source.Windows.WindowLeaderboard")

        self._leaderboard = self.ui:own(WindowLeaderboard.new(self:bindCallback(SceneTitleController.closeLeaderboard)))
        self._leaderboard:mount(assert(self.model:getUIManager()))
    end
    SourceSystem.PlaySE(SourceSystem.GetDecisionSE())
    self._windowCommand:setActive(false)
    self._leaderboard:open()
end

function SceneTitleController:closeLeaderboard()
    self._windowCommand:setActive(true)
    self._windowCommand:requestKeyboardFocus()
end

function SceneTitleController:refresh()
    self:setProperty("Background", "texture", SourceSystem.GetTitleBackgroundFile())
    self._windowCommand:refreshRows()
end

function SceneTitleController:getCommandWindow()
    return self._windowCommand
end

return Ui.Define(View, SceneTitleController)
