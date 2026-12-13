---@meta

---@class Source.Windows.WindowLeaderboard.Controller: Internal.UIBase.UiController
---@field ui               Internal.UI.WindowLeaderboard
---@field host             Source.Windows.WindowLeaderboard
---@field private _actions Internal.UIBase.UiCollection<Internal.UIBase.CommandRow.Controller>
---@field private _entries Internal.UIBase.UiCollection<Source.Windows.WindowLeaderboard.Entry>
---@field private _onClose fun()
---@field private _score   integer | nil
---@field private _board   Source.Net.Board | nil
---@field private _cancel  (fun()) | nil
---@field private _loading boolean
---@field private _failed  boolean
local Controller = {}

---@param onClose fun()
function Controller:init(onClose) end

--- With a score, ask for permission before submitting. Otherwise fetch the leaderboard.
---@param score? integer
function Controller:open(score) end

---@private
function Controller:_request() end

---@private
---@param board Source.Net.Board | nil
function Controller:_receive(board) end

---@private
function Controller:_cancelRequest() end

function Controller:onReturn() end

---@private
---@param key      string
---@param callback function
function Controller:_addAction(key, callback) end

function Controller:refresh() end

function Controller:dispose() end
