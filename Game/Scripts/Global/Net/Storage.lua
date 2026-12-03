local NetRegistry = require("Global.NetRegistry")
local StorageProxy = require("Global.Net.StorageProxy")

return NetRegistry.DefineModule("Storage", StorageProxy)
