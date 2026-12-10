---@class PathRouteState
local PathRouteState = {}

function PathRouteState:init()
    self._coordinates = {}
    self._firstCoordinate = 1
    self._revision = 0
end

function PathRouteState:setRoute(route)
    local coordinates = {}
    for index, cell in ipairs(route) do
        coordinates[index * 2 - 1], coordinates[index * 2] = cell.x, cell.y
    end
    self._coordinates = coordinates
    self._firstCoordinate = 1
    self._revision = self._revision + 1
end

function PathRouteState:clear()
    if not self:hasRoute() then
        return
    end
    self._coordinates = {}
    self._firstCoordinate = 1
    self._revision = self._revision + 1
end

function PathRouteState:getRoute()
    local route = {}
    for x, y in self:cells() do
        route[#route + 1] = sf.Vector2i.new(x, y)
    end
    return route
end

function PathRouteState:hasRoute()
    return #self._coordinates > 0
end

---@param coordinates integer[]
---@param first       integer
local function coordinateIterator(coordinates, first)
    return function ()
        local index = first
        first = first + 2
        return coordinates[index], coordinates[index + 1]
    end
end

function PathRouteState:cells()
    return coordinateIterator(self._coordinates, self._firstCoordinate)
end

function PathRouteState:trimThrough(cell)
    local x, y = cell:unpack()
    local last = #self._coordinates - 1
    for index = self._firstCoordinate, last, 2 do
        if self._coordinates[index] == x and self._coordinates[index + 1] == y then
            if index == last then
                self:clear()
            else
                self._firstCoordinate = index + 2
                self._revision = self._revision + 1
            end
            return
        end
    end
end

function PathRouteState:getRevision()
    return self._revision
end

return class(PathRouteState)
