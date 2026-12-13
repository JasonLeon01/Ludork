local NetError = require("Common.Enums.NetError")
local NetRpc = require("Common.Enums.NetRpc")

local USER_BYTES = 8
local TOKEN_BYTES = 32

---@param bytes string
local function hex(bytes)
    return (bytes:gsub(".", function (byte)
        return string.format("%02x", string.byte(byte))
    end))
end

local function validHex(value, size)
    return type(value) == "string" and #value == size * 2 and value:match("^[0-9a-f]+$") ~= nil
end

---@param context LudorkServer.Context
local function register(context, ...)
    if context.AccountId or select("#", ...) ~= 0 then
        error({ code = NetError.INVALID_ARGUMENT, message = "Registration requires a new guest connection." })
    end
    local userId = hex(context.Crypto:RandomBytes(USER_BYTES))
    local token = hex(context.Crypto:RandomBytes(TOKEN_BYTES))
    local hash = context.Crypto:PasswordHash(token)
    context:WithLocks({ "guest." .. userId }, function ()
        if context.Storage:AccountExists(userId) then
            error({ code = NetError.SERVER_FAILURE, message = "Unable to allocate a guest account." })
        end
        context.Storage:WriteField(userId, "guest", "tokenHash", hash)
    end)
    context:BindAccount(userId)
    return { userId = userId, token = token }
end

---@param context LudorkServer.Context
local function login(context, userId, token, ...)
    if select("#", ...) ~= 0 or not validHex(userId, USER_BYTES) or not validHex(token, TOKEN_BYTES) then
        error({ code = NetError.INVALID_ARGUMENT, message = "Invalid guest credentials." })
    end
    local hash = context.Storage:ReadField(userId, "guest", "tokenHash").value
    if type(hash) ~= "string" or not context.Crypto:PasswordVerify(token, hash) then
        error({ code = NetError.AUTHENTICATION_FAILED, message = "Guest login failed." })
    end
    context:BindAccount(userId)
    return userId
end

return {
    AllowAnonymous = true,
    Rpc = {
        [NetRpc.REGISTER] = register,
        [NetRpc.LOGIN] = login
    }
}
