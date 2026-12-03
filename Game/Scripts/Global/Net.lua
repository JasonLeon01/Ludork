local GlobalCore = require("GlobalCore")
local Operations = require("Global.NetOperations")
local NetRegistry = require("Global.NetRegistry")

local Net = { DefineModule = NetRegistry.DefineModule }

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
