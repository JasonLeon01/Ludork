---@meta Source.Scenes.SceneMap.HUD.Controller

---@class Source.Scenes.SceneMap.HUD.Controller: Internal.UIBase.UiController
---@field new                  fun(model: Source.Stg.Flight): Source.Scenes.SceneMap.HUD.Controller
---@field model                Source.Stg.Flight
---@field ui                   Internal.UI.Starfall
---@field refreshEvents        string[]
---@field private _signature   tuple<any> | nil
---@field private _clockFrames integer
---@field private _ticks       integer | nil
local Controller = {}

function Controller:bind() end

function Controller:refreshHearts() end

---@param remaining number
function Controller:syncClock(remaining) end

function Controller:refresh() end

--- Refresh changed counters, the boss health bar and the touch stick.
function Controller:sync() end

return Controller
