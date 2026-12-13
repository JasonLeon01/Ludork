local Net = require("Global.Net")
local NetError = require("Common.Enums.NetError")
local NetModule = require("Common.Enums.NetModule")
local NetRpc = require("Common.Enums.NetRpc")
local SubmitResult = require("Common.Enums.SubmitResult")
local BoardType = require("Source.Configs.Leaderboard")
local Guest = require("Source.Net.Guest")

local Leaderboard = {}
local remote = Net.DefineModule(NetModule.LEADERBOARD)

---@param method   Common.Enums.NetRpc
---@param score    integer | nil
---@param callback Source.Net.BoardCallback
local function request(method, score, callback)
    ---@type Engine.AsyncOperation | nil
    local operation

    ---@param result Global.Net.CallResult
    local function receive(result)
        operation = nil
        if not result.ok then
            callback(nil, result.code)
            return
        end
        local board = result.values and result.values[1]
        local status = result.values and result.values[2]
        if board == nil or not Class.isInstance(board, "table")
            or not Class.isInstance(board.entries, "table") or not Class.isInstance(board.userId, "string")
            or method == NetRpc.SUBMIT and status ~= SubmitResult.IMPROVED and status ~= SubmitResult.UNCHANGED then
            callback(nil, NetError.INVALID_RESPONSE)
            return
        end
        ---@cast board Source.Net.Board
        callback(board, nil)
    end

    local cancelLogin = Guest.Authenticate(function (errorCode)
        if errorCode ~= nil then
            callback(nil, errorCode)
            return
        end
        if method == NetRpc.SUBMIT then
            operation = remote.CallAsync(method, receive, BoardType, score)
        else
            operation = remote.CallAsync(method, receive, BoardType)
        end
        if operation == nil then
            callback(nil, NetError.DISABLED)
        end
    end)
    return function ()
        cancelLogin()
        if operation ~= nil then
            operation:cancel()
            operation = nil
        end
    end
end

function Leaderboard.GetTop(callback)
    return request(NetRpc.GET_TOP, nil, callback)
end

function Leaderboard.Submit(score, callback)
    return request(NetRpc.SUBMIT, score, callback)
end

return Leaderboard
