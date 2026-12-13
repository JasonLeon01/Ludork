local NetError = require("Common.Enums.NetError")
local NetRpc = require("Common.Enums.NetRpc")
local SubmitResult = require("Common.Enums.SubmitResult")

local Leaderboard = {}
local BOARD_ACCOUNT = "_leaderboard"
local LIMIT = 10

---@class Leaderboard.Entry
---@field userId string
---@field score  integer

---@param context   LudorkServer.Context
---@param boardType Common.Enums.LeaderboardType
local function readBoard(context, boardType)
    local userId = assert(context.AccountId)
    local best = context.Storage:ReadField(userId, "best", boardType).value
    local entries = context.Storage:ReadField(BOARD_ACCOUNT, "top", boardType).value or {}
    ---@cast best integer | nil
    ---@cast entries Leaderboard.Entry[]
    return { userId = userId, best = best, entries = entries }
end

---@param left  Leaderboard.Entry
---@param right Leaderboard.Entry
local function ranksHigher(left, right)
    if left.score ~= right.score then
        return left.score > right.score
    end
    return left.userId < right.userId
end

---@param boardType Common.Enums.LeaderboardType
function Leaderboard.New(boardType)
    local locks = { "leaderboard." .. boardType }

    ---@param context LudorkServer.Context
    local function getTop(context, requested, ...)
        if requested ~= boardType or select("#", ...) ~= 0 then
            error({ code = NetError.INVALID_ARGUMENT, message = "Invalid leaderboard." })
        end
        return context:WithLocks(locks, function ()
            return readBoard(context, boardType)
        end)
    end

    ---@param context LudorkServer.Context
    local function submit(context, requested, score, ...)
        if requested ~= boardType or select("#", ...) ~= 0
            or type(score) ~= "number" or math.type(score) ~= "integer"
            or score < 0 then
            error({ code = NetError.INVALID_ARGUMENT, message = "Invalid leaderboard submission." })
        end
        ---@cast score integer
        local status = SubmitResult.UNCHANGED
        local updated = context:WithLocks(locks, function ()
            local board = readBoard(context, boardType)
            if board.best ~= nil and board.best >= score then
                return board
            end
            board.best = score
            local entries = board.entries
            for index, entry in ipairs(entries) do
                if entry.userId == board.userId then
                    table.remove(entries, index)
                    break
                end
            end
            entries[#entries + 1] = { userId = board.userId, score = score }
            table.sort(entries, ranksHigher)
            entries[LIMIT + 1] = nil
            context.Storage:WriteBatch({
                { account = board.userId, category = "best", field = boardType, value = score },
                { account = BOARD_ACCOUNT, category = "top", field = boardType, value = entries }
            })
            status = SubmitResult.IMPROVED
            return board
        end)
        return updated, status
    end

    return {
        Rpc = {
            [NetRpc.GET_TOP] = getTop,
            [NetRpc.SUBMIT] = submit
        }
    }
end

return Leaderboard
