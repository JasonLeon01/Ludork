---@meta Global.Blueprint

---@class Global.Blueprint.Content
---@field lua  string[] | string
---@field meta string[] | string

---@class Global.Blueprint.ComponentDefinition
---@field name  string
---@field type  string
---@field attrs table<string, Global.Data.ClassVarValue>

---@alias Global.Blueprint.ComponentOverrides table<string, table<string, Global.Data.ClassVarValue>>

---@class Global.Blueprint.Program
---@field components         Global.Blueprint.ComponentDefinition[]
---@field componentOverrides Global.Blueprint.ComponentOverrides
---@field attrs              table
---@field methods            table<string, function>
---@field metadata           table
---@field dispatch           function
---@field classType          Class.ClassType<any>

local Runtime = {}

--- Compile a class's chunks without executing either one. Debugging keeps compilation on demand.
---@param content Global.Blueprint.Content
---@param path    string
function Runtime.PrepareClass(content, path) end

---@param content Global.Blueprint.Content
---@param path    string
---@return Global.Blueprint.Program
function Runtime.LoadClass(content, path) end

---@param data      Global.Data.GraphData
---@param path      string                Common Function resource path or General Data type key.
---@param memberID? string                General Data member whose events share one graph.
---@return table<string, function>
function Runtime.Functions(data, path, memberID) end

---@param value  any
---@param schema any
---@param module string
---@return any
function Runtime.Literal(value, schema, module) end

---@generic T
---@param value T
---@return T
function Runtime.CopyLiteral(value) end

---@param value    any
---@param schema   any
---@param module   string
---@param receiver boolean
---@return any
function Runtime.Input(value, schema, module, receiver) end

---@param value  any
---@param target string | [string, string]
---@return any
function Runtime.Cast(value, target) end

---@param definition          table
---@param metadata            table
---@param components?         Global.Blueprint.ComponentDefinition[]
---@param componentOverrides? Global.Blueprint.ComponentOverrides
---@return Global.Blueprint.Program
function Runtime.DefineClass(definition, metadata, components, componentOverrides) end

---@return table<string, any> | nil
function Runtime.Locals() end

---@return any
function Runtime.Owner() end

---@param owner   any
---@param key     string | nil
---@param args    table
---@param locals? table
---@return boolean
function Runtime.Parent(owner, key, args, locals) end

---@param fn        function
---@param key       string
---@param eventData GlobalCore.GameplayEventData
function Runtime.Member(fn, key, eventData) end

---@param data Global.Data.GraphData
---@param name string
---@return function
function Runtime.Common(data, name) end

---@return boolean
function Runtime.Step() end

---@param operation Engine.AsyncOperation
---@return boolean
function Runtime.CanContinue(operation) end

---@param operation Engine.AsyncOperation
---@param callback  fun(value: any, operation: Engine.AsyncOperation)
---@return Engine.AsyncOperation
function Runtime.Watch(operation, callback) end

---@param first     number
---@param last      number
---@param step      number
---@param body      function | nil
---@param completed function
---@return any ...
function Runtime.ForLoop(first, last, step, body, completed) end

---@param items     table | list
---@param body      function | nil
---@param completed function
---@return any ...
function Runtime.ForEach(items, body, completed) end

return Runtime
