---@meta Global.Net

local Net = {}

--- Register a unique module and its Lua proxy class without connecting.
--- Project modules explicitly require their definitions before calling GetProxy.
---@param name       string
---@param proxyClass Class.ClassType<Global.NetProxy>
---@return Global.Net.Module
function Net.DefineModule(name, proxyClass) end

--- Listen for server runtime resets on the logic thread. Existing subscriptions survive.
--- Rejoin channels and fetch fresh snapshots as needed. No calls are replayed.
--- When disabled, log a diagnostic and return 0 without registering a listener.
---@param handler fun(reset: Global.Net.Reset)
---@return integer
function Net.SubscribeReset(handler) end

--- Remove a reset listener. When disabled, log a diagnostic and return false.
---@param token integer
---@return boolean
function Net.UnsubscribeReset(token) end

--- Fetch a fresh snapshot and construct a new proxy for every call.
--- When disabled, log a diagnostic and return nil without creating an operation or invoking the callback.
--- Completion runs on the logic thread after storing the same result object on the operation.
--- Cancelling suppresses construction and the callback. Requests have a ten-second deadline.
---@param moduleName string
---@param params     Global.Net.Value
---@param callback   fun(result: Global.Net.Result<Global.NetProxy>)
---@return Engine.AsyncOperation | nil
function Net.GetProxy(moduleName, params, callback) end

return Net
