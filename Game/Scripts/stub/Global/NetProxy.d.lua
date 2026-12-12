---@meta Global.NetProxy

---@class Global.NetProxy
---@field private _moduleName    string
---@field private _params        Global.Net.Value
---@field private _snapshot      table<Global.Net.Key, Global.Net.Value>
---@field private _lastOperation Engine.AsyncOperation | nil
local NetProxy = {}

--- Subclasses that override the constructor must call NetProxy.init with these arguments.
---@param moduleName string
---@param params     Global.Net.Value
---@param snapshot   table<Global.Net.Key, Global.Net.Value>
function NetProxy:init(moduleName, params, snapshot) end

--- Read a local snapshot field. Tables are returned as independent copies.
--- Business getters should read their fields through this method.
---@param key Global.Net.Key
---@return Global.Net.Value
function NetProxy:GetValue(key) end

--- Replace a local field with an independent copy. Passing nil deletes the field.
--- Does not send a request or change any other proxy.
---@param key   Global.Net.Key
---@param value Global.Net.Value
function NetProxy:SetValue(key, value) end

--- Validate and copy an entire local snapshot, preserving the previous one on failure.
---@param snapshot table<Global.Net.Key, Global.Net.Value>
function NetProxy:ReplaceSnapshot(snapshot) end

--- When disabled, log a diagnostic and return nil without changing this proxy or invoking the callback.
--- Fetch using the original copied parameters, then atomically replace this object's snapshot.
--- Calls are serialized and never coalesced. Pending or failed synchronization preserves old data.
--- On success result.proxy is this same object; on failure it is nil.
---@param callback fun(result: Global.Net.Result<Global.NetProxy>)
---@return Engine.AsyncOperation | nil
function NetProxy:Sync(callback) end

---@cast NetProxy Global.NetProxy & Class.ClassType<Global.NetProxy>
return NetProxy
