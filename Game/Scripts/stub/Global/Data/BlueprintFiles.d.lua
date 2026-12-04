---@meta Global.Data.BlueprintFiles

---@class Global.Data.BlueprintFiles
---@field SPEC FileBatchSpec
local BlueprintFiles = {}

---@param files table<string, string | table>
---@param item  FileBatchItem
---@return string
function BlueprintFiles.Collect(files, item) end

---@param state Global.Data.Cache
---@param files table<string, string | table>
---@return string[]
function BlueprintFiles.Publish(state, files) end

return BlueprintFiles
