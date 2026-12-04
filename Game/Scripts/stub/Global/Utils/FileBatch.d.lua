---@meta Global.Utils.FileBatch

---@class Global.Utils.FileBatch
local FileBatch = {}

---@brief Format a file-batch failure for a propagated runtime error.
---@param errorData FileBatchError | nil
---@return string
function FileBatch.FormatError(errorData) end

---@param conversion             FileBatchDataConversion
---@param remainingMilliseconds? fun(): number
---@return any
function FileBatch.ReadData(conversion, remainingMilliseconds) end

return FileBatch
