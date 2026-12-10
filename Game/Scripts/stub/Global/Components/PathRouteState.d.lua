---@meta Global.Components.PathRouteState
---@class PathRouteState
---@field private _coordinates     integer[]
---@field private _firstCoordinate integer
---@field _revision                integer
local PathRouteState = {}

---@return PathRouteState
function PathRouteState.new(...) end

---@brief State container for path movement execution.
---
--- This class stores the planned path route and provides
--- cooperative single-threaded access to read and modify the route.

---@brief Initialise the PathRouteState.
function PathRouteState:init() end

---@brief Set a new route.
--- - route: The new path route to store.
---@param route sf.Vector2i[]
function PathRouteState:setRoute(route) end

---@brief Clear the current route.
function PathRouteState:clear() end

---@brief Get a copy of the current route.
---@return sf.Vector2i[] # A copy of the current route list.
function PathRouteState:getRoute() end

---@return boolean
function PathRouteState:hasRoute() end

--- Iterate over the remaining cells in route order as numeric x, y pairs.
---@return fun(): integer, integer
function PathRouteState:cells() end

--- Discard points up to and including the first occurrence of the cell.
---@param cell sf.Vector2i
function PathRouteState:trimThrough(cell) end

---@brief Get the current route revision.
---@return integer # The revision incremented after each route change.
function PathRouteState:getRevision() end

return PathRouteState
