local GlobalCore = require("GlobalCore")
local GlobalFunctions = require("GlobalFunctions")
local Operations = require("Global.NetOperations")
local NetRegistry = require("Global.NetRegistry")

local Net = { DefineModule = NetRegistry.DefineModule }

function Net.IsEnabled()
    return GlobalCore.NetTransport.IsEnabled()
end

function Net.SubscribeReady(handler)
    if not GlobalCore.NetTransport.CheckAvailable() then
        return 0
    end
    assert(Class.isInstance(handler, "function"), "Net ready handler must be a function")
    GlobalFunctions.NodeGraph.initLatent()
    return GlobalCore.NetTransport.SubscribeReady(handler)
end

function Net.UnsubscribeReady(token)
    if not GlobalCore.NetTransport.CheckAvailable() then
        return false
    end
    return GlobalCore.NetTransport.UnsubscribeReady(token)
end

function Net.SubscribeReset(handler)
    if not GlobalCore.NetTransport.CheckAvailable() then
        return 0
    end
    assert(Class.isInstance(handler, "function"), "Net reset handler must be a function")
    GlobalFunctions.NodeGraph.initLatent()
    return GlobalCore.NetTransport.SubscribeReset(handler)
end

function Net.UnsubscribeReset(token)
    if not GlobalCore.NetTransport.CheckAvailable() then
        return false
    end
    return GlobalCore.NetTransport.UnsubscribeReset(token)
end

function Net.GetProxy(moduleName, params, callback)
    if not GlobalCore.NetTransport.CheckAvailable() then
        return nil
    end
    local proxyClass = NetRegistry.GetProxyClass(moduleName)
    local requestParams = GlobalCore.NetTransport.CloneValue(params)
    return Operations.Fetch(moduleName, requestParams, function (snapshot)
        return proxyClass.new(moduleName, requestParams, snapshot)
    end, callback, nil
    )
end

return Net
