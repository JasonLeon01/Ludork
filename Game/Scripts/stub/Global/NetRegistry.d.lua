---@meta Global.NetRegistry

local NetRegistry = {}

---@param name        string
---@param proxyClass? Class.ClassType<Global.NetProxy>
---@return Global.Net.Module
function NetRegistry.DefineModule(name, proxyClass) end

---@param moduleName string
---@return Class.ClassType<Global.NetProxy>
function NetRegistry.GetProxyClass(moduleName) end

return NetRegistry
