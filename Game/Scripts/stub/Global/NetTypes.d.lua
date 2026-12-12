---@meta

---@alias Global.Net.Key boolean | number | string
---@alias Global.Net.Value nil | boolean | number | string | table<Global.Net.Key, Global.Net.Value>

---@class Global.Net.Reset
---@field scope   "project" | "child"
---@field modules string[]            Affected modules for a child reset, empty for a project reset.

---@class Global.Net.Error
---@field code              string
---@field message           string
---@field module            string
---@field functionName      string | nil
---@field requestId         string | nil
---@field retryAfterSeconds integer | nil

---@class Global.Net.Result<T: Global.NetProxy>
---@field ok                boolean
---@field code              string
---@field message           string
---@field proxy             T | nil
---@field retryAfterSeconds integer | nil

---@class Global.Net.Values
---@field n         integer
---@field [integer] Global.Net.Value

---@class Global.Net.CallResult
---@field ok                boolean
---@field code              string
---@field message           string
---@field values            Global.Net.Values | nil
---@field retryAfterSeconds integer | nil
---@field requestId         string

---@alias Global.Net.CallCallback fun(result: Global.Net.CallResult)

---@class Global.Net.Module
local NetModule = {}

--- Invoke a server Rpc handler. Pass nil for callback to use only the operation.
--- On success, values.n includes every nil return position. Completion stores
--- the result before invoking the callback on the logic thread.
--- Cancellation does not undo server work. The request is never replayed.
--- Disabled builds return nil without invoking the callback.
---@param functionName string
---@param callback     Global.Net.CallCallback | nil
---@param ...          Global.Net.Value
---@return Engine.AsyncOperation | nil
function NetModule.CallAsync(functionName, callback, ...) end

--- Submit one message to a server Send handler. No operation or response is created.
--- Local submission failures reach error subscribers. Disabled builds only log.
---@param functionName string
---@param ...          Global.Net.Value
function NetModule.Send(functionName, ...) end

--- Listen for online events in this module. Events do not refresh existing proxies.
--- When disabled, log a diagnostic and return 0 without registering a listener.
---@param eventName string
---@param handler   fun(...: Global.Net.Value)
---@return integer
function NetModule.Subscribe(eventName, handler) end

--- Listen for transport and local Send failures. Business results arrive through named events.
--- When disabled, log a diagnostic and return 0 without registering a listener.
---@param handler fun(error: Global.Net.Error)
---@return integer
function NetModule.SubscribeError(handler) end

--- When disabled, log a diagnostic and return false.
---@param token integer
---@return boolean
function NetModule.Unsubscribe(token) end
