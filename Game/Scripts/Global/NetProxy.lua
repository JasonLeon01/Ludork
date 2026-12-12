local GlobalCore = require("GlobalCore")
local Operations = require("Global.NetOperations")

local NetProxy = {}

function NetProxy:init(moduleName, params, snapshot)
    self._moduleName = moduleName
    self._params = GlobalCore.NetTransport.CloneValue(params)
    self._snapshot = GlobalCore.NetTransport.CloneValue(snapshot)
    self._lastOperation = nil
end

function NetProxy:GetValue(key)
    return GlobalCore.NetTransport.CloneValue(self._snapshot[key])
end

function NetProxy:SetValue(key, value)
    assert(
        Class.isInstance(key, "string") or Class.isInstance(key, "boolean")
            or (Class.isInstance(key, "number") and math.isFinite(key)), "Invalid snapshot key"
    )
    self._snapshot[key] = GlobalCore.NetTransport.CloneValue(value)
end

function NetProxy:ReplaceSnapshot(snapshot)
    assert(Class.isInstance(snapshot, "table"), "An ordinary snapshot table is required")
    self._snapshot = GlobalCore.NetTransport.CloneValue(snapshot)
end

function NetProxy:Sync(callback)
    if not GlobalCore.NetTransport.CheckAvailable() then
        return nil
    end
    assert(Class.isInstance(callback, "function"), "Net completion callback must be a function")
    local operation
    operation = Operations.Fetch(
        self._moduleName, self._params,
        function (snapshot)
            self._snapshot = snapshot
            return self
        end,
        function (result)
            if self._lastOperation == operation then
                self._lastOperation = nil
            end
            callback(result)
        end,
        self._lastOperation
    )
    self._lastOperation = operation
    return operation
end

return class(NetProxy)
