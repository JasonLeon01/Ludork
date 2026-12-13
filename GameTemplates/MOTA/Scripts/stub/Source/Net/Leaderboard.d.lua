---@meta Source.Net.Leaderboard

---@class Source.Net.BoardEntry
---@field userId string
---@field score  integer

---@class Source.Net.Board
---@field best    integer | nil
---@field userId  string
---@field entries Source.Net.BoardEntry[]

---@alias Source.Net.BoardCallback fun(board: Source.Net.Board | nil, errorCode: string | nil)

local Leaderboard = {}

--- Request the current guest's personal best and the ten highest scores.
---@param callback Source.Net.BoardCallback
---@return fun() cancel Stop waiting for this response.
function Leaderboard.GetTop(callback) end

--- Submit once. Cancelling cannot undo a score already committed by the server.
---@param score    integer
---@param callback Source.Net.BoardCallback
---@return fun() cancel Stop waiting for this response.
function Leaderboard.Submit(score, callback) end

return Leaderboard
