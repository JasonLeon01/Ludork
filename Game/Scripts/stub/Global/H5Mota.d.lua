---@meta Global.H5Mota

---@class Global.H5Mota.Score
---@field username    string  Display name, numeric account ID or an empty string for anonymous submission.
---@field ending      string  Stable ending registered with the platform, independent of display language.
---@field hp          integer Ranking value, including zero or a negative score.
---@field lv?         integer
---@field atk?        integer
---@field def?        integer
---@field mdef?       integer
---@field money?      integer
---@field experience? integer
---@field steps?      integer
---@field seed?       integer
---@field route?      string  Replay encoded in the h5mota sample format. Omit for unverified scores.

local H5Mota = {}

--- Whether this WebGL package has h5mota integration enabled.
---@return boolean
function H5Mota.IsEnabled() end

--- Start or resume timing. Default map scenes do this automatically.
---@param newGame     boolean Report a new game once. Use false for loaded games.
---@param difficulty? string  Stable difficulty name. Defaults to the first declared difficulty, or empty.
---@param elapsedMs?  integer Previously played milliseconds for this run. Missing, negative or non-finite values use 0.
function H5Mota.BeginGame(newGame, difficulty, elapsedMs) end

--- Stop timing and flush cumulative time. Keeps the run time available for score submission.
function H5Mota.EndGame() end

--- Return elapsed foreground milliseconds in this run, or 0 if disabled.
---@return integer
function H5Mota.GetPlayTime() end

--- Submit one approved victory score. The operation returns "success", "failed", "unknown"
--- (the response could not be confirmed), or "disabled". A request is never replayed.
--- When enabled, username and ending must be strings. A supplied route must also be a string.
---@param fields Global.H5Mota.Score
---@return Engine.AsyncOperation
function H5Mota.SubmitScore(fields) end

return H5Mota
