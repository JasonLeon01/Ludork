---@meta Source.Utils.MapDisplayName

local MapDisplayName = {}

--- Resolve and localise a map's display name, using the localised map key when the map is absent or unnamed.
---@param mapKey         string
---@param currentMapPath string | nil
---@return string
function MapDisplayName.Resolve(mapKey, currentMapPath) end

---@class Source.Utils.MapDisplayName.Request
---@field job            FileBatchJob
---@field paths          table<string, boolean>
---@field entries        table
---@field currentMapPath string | nil

---@param mapPath string
---@param name    string | nil
function MapDisplayName.Store(mapPath, name) end

---@param mapKey         string
---@param currentMapPath string | nil
---@return string
function MapDisplayName.GetCached(mapKey, currentMapPath) end

--- Read uncached names for rows whose first element is the map key.
---@param entries        table
---@param currentMapPath string | nil
---@return Source.Utils.MapDisplayName.Request | nil
function MapDisplayName.Begin(entries, currentMapPath) end

---@param request Source.Utils.MapDisplayName.Request
---@return boolean
function MapDisplayName.Poll(request) end

---@param request Source.Utils.MapDisplayName.Request | nil
function MapDisplayName.Cancel(request) end

return MapDisplayName
