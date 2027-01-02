---@meta Global.Data.Loading

---@class (partial) Global.Data.Loading
---@field new                            fun(data: Global.Data.Cache): Global.Data.Loading
---@field private _FILE_BATCH_POLL_LIMIT integer
local DataLoading = {}

---@param data Engine.RuntimeDataValue
---@return table
function DataLoading:prepareBlueprintData(data) end

return DataLoading
