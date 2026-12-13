local Engine = require("Engine")
local Net = require("Global.Net")
local NetError = require("Common.Enums.NetError")
local NetModule = require("Common.Enums.NetModule")
local NetRpc = require("Common.Enums.NetRpc")

local Guest = {}
local remote = Net.DefineModule(NetModule.GUEST)
local subscribed = false
local authenticated = false
local connecting = false
---@type { callback: (fun(errorCode: string | nil)) | nil } []
local waiting = {}

local function credentialsPath()
    return Engine.getUserDataPath() .. "/Guest" .. Engine.ResourceFileConstants.DATA_EXTENSION
end

local function readCredentials()
    return Engine.SaveReadRequest.begin(credentialsPath()):wait()
end

local function validCredentials(value)
    return Class.isInstance(value, "table") and Class.isInstance(value.userId, "string")
        and Class.isInstance(value.token, "string") and #value.userId > 0 and #value.token > 0
end

---@param errorCode string | nil
local function finish(errorCode)
    connecting = false
    authenticated = errorCode == nil
    local callbacks = waiting
    waiting = {}
    for _, request in ipairs(callbacks) do
        if request.callback ~= nil then
            request.callback(errorCode)
        end
    end
end

---@param result Global.Net.CallResult
local function registered(result)
    if not result.ok then
        finish(result.code)
        return
    end
    local credentials = result.values and result.values[1]
    if not validCredentials(credentials) then
        finish(NetError.INVALID_RESPONSE)
        return
    end
    ---@cast credentials Source.Net.GuestCredentials
    local saved = pcall(Engine.SaveWriteRequest.write, credentialsPath(), {
        userId = credentials.userId,
        token = credentials.token
    })
    if not saved then
        finish(NetError.STORAGE_FAILURE)
        return
    end
    finish(nil)
end

local function authenticate()
    if connecting then
        return
    end
    connecting = true
    local ok, credentials = pcall(readCredentials)
    if not ok or credentials ~= nil and not validCredentials(credentials) then
        finish(NetError.STORAGE_FAILURE)
        return
    end
    local operation
    if credentials == nil then
        operation = remote.CallAsync(NetRpc.REGISTER, registered)
    else
        ---@cast credentials Source.Net.GuestCredentials
        operation = remote.CallAsync(NetRpc.LOGIN, function (result)
            if not result.ok then
                finish(result.code)
            elseif result.values == nil or result.values[1] ~= credentials.userId then
                finish(NetError.INVALID_RESPONSE)
            else
                finish(nil)
            end
        end, credentials.userId, credentials.token
        )
    end
    if operation == nil then
        finish(NetError.DISABLED)
    end
end

function Guest.Authenticate(callback)
    local request = { callback = callback }
    if not Net.IsEnabled() then
        callback(NetError.DISABLED)
    elseif authenticated then
        callback(nil)
    else
        if not subscribed then
            subscribed = true
            remote.SubscribeError(function ()
                authenticated = false
            end)
            Net.SubscribeReady(authenticate)
        end
        waiting[#waiting + 1] = request
        authenticate()
    end
    return function ()
        request.callback = nil
    end
end

return Guest
