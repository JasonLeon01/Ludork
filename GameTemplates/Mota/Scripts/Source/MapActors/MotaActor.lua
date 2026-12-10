local Engine = require("Engine")
local MovementLatentOutput = require("Enums.MovementLatentOutput")
local BaseActor = require("Global.BaseActor")
local Pathfinding = require("Source.MapActors.MotaActor.Pathfinding")

local Actor = Engine.Actor

---@class Source.MapActors.MotaActor
local MotaActor = {}

MotaActor._inRoute = false
MotaActor._routeIndex = 1
MotaActor._hasRoute = true

function MotaActor:getMapPosition()
    local position = super(MotaActor, self).getMapPosition()
    return sf.Vector2f.new(math.floor(position.x), math.floor(position.y))
end

function MotaActor:getStepOriginCell()
    return self._stepOrigin ~= nil and self._stepOrigin:copy() or self:getMapCell()
end

function MotaActor:setRouteTo(destination)
    if not self._moveEnabled or self:isDestroyed() or self:getMap() == nil then
        return self:setRoute({}), false
    end
    local start = self._stepTarget or self:getMapCell()
    local path = self:findPathResult(start, destination)
    return self:setRoute(path.offsets), #path.route > 0
end

function MotaActor:moveTo(destination)
    local _, found = self:setRouteTo(destination)
    return found
end

---@param actor  Source.MapActors.MotaActor
---@param map    Engine.ActorMapService
---@param target sf.Vector2i
local function dispatchCollision(actor, map, target)
    local others = map:getCollision(actor, target)
    if #others == 0 then
        return
    end
    Actor.BlueprintEvent(actor, Actor, "onCollision", { other = others })
    for _, other in ipairs(others) do
        if actor:isDestroyed() or not actor:isVisibleInHierarchy() then
            break
        end
        if not other:isDestroyed() and other:isVisibleInHierarchy() then
            Actor.BlueprintEvent(other, Actor, "onCollision", { other = { actor } })
            if other:isDestroyed() or not other:isVisibleInHierarchy() then
                break
            end
        end
    end
end

function MotaActor:MapMove(offset)
    local map = self:getMap()
    if not self._moveEnabled or map == nil or self._moveDestination ~= nil then
        return false
    end
    local origin = self:getMapCell()
    local target = sf.Vector2i.new(origin.x + math.sign(offset.x), origin.y + math.sign(offset.y))
    local size = map:getSize()
    if target == origin or target.x < 0 or target.y < 0 or target.x >= size.x or target.y >= size.y then
        return false
    end
    if not map:isPassable(self, target) then
        dispatchCollision(self, map, target)
        return false
    end
    local cellSize = Engine.GetCellSize()
    if not self:_beginMovement(sf.Vector2f.new(target.x * cellSize, target.y * cellSize)) then
        return false
    end
    self._stepOrigin = origin
    self._stepTarget = target
    return true
end

function MotaActor:isMoving()
    return self._inRoute or BaseActor.isMoving(self)
end

function MotaActor:isInRoute()
    return self._inRoute
end

function MotaActor:setRoute(...)
    if self:isDestroyed() then
        local operation = Engine.AsyncOperation.new()
        operation:cancel()
        return operation
    end
    local route = ...
    if select("#", ...) == 0 then
        route = {}
    end
    local coordinates
    if route ~= nil and #route > 0 then
        coordinates = {}
        for index, offset in ipairs(route) do
            coordinates[index * 2 - 1], coordinates[index * 2] = offset:unpack()
        end
        self._hasMovementWork = true
    end
    self._route = coordinates
    self._hasRoute = route ~= nil
    self._routeIndex = 1
    self._inRoute = coordinates ~= nil
    ---@type Source.MapActors.MotaActor[]
    local owners = setmetatable({ self }, { __mode = "v" })
    local operation = Engine.AsyncOperation.new(function (current)
        local actor = owners[1]
        if actor == nil then
            current:cancel()
        elseif not actor:isMoving() then
            current:complete(MovementLatentOutput.FINISHED)
        end
    end)
    local previous
    previous, self._routeOperation = self._routeOperation, operation
    operation:emit(MovementLatentOutput.STARTED)
    self:trackAsyncOperation(operation)
    if previous ~= nil then
        previous:cancel()
    end
    return operation
end

function MotaActor:getRoute()
    if not self._hasRoute then
        return nil
    end
    local remaining = {}
    if self._route ~= nil then
        for index = self._routeIndex, #self._route, 2 do
            remaining[#remaining + 1] = sf.Vector2i.new(self._route[index], assert(self._route[index + 1]))
        end
    end
    return remaining
end

function MotaActor:findPathResult(start, goal, excludedAnchors, map)
    local gameMap = map or self:getMap()
    ---@cast gameMap GameMap | nil
    return Pathfinding.FindPathResult(self, gameMap, start, goal, excludedAnchors)
end

function MotaActor:_detachMovement()
    BaseActor._clearMovement(self)
    self._stepOrigin = nil
    self._stepTarget = nil
    self._inRoute = false
    self._hasRoute = false
    self._route = nil
    local operation
    operation, self._routeOperation = self._routeOperation, nil
    return operation
end

function MotaActor:_clearMovement()
    local operation = self:_detachMovement()
    if operation ~= nil then
        operation:cancel()
    end
end

---@param actor    Source.MapActors.MotaActor
---@param map      Engine.ActorMapService
---@param position sf.Vector2f
local function stillAtArrival(actor, map, position)
    return not actor:isDestroyed() and actor:isVisibleInHierarchy()
        and actor:getMap() == map and actor:getPosition() == position
end

function MotaActor:_dispatchArrival(map, position)
    if not stillAtArrival(self, map, position) then
        return false
    end
    local others = map:getOverlaps(self)
    if #others > 0 then
        Actor.BlueprintEvent(self, Actor, "onOverlap", { other = others })
        for _, other in ipairs(others) do
            if not stillAtArrival(self, map, position) then
                return false
            end
            if not other:isDestroyed() and other:isVisibleInHierarchy() and other:getMap() == map then
                Actor.BlueprintEvent(other, Actor, "onOverlap", { other = { self } })
            end
        end
    end
    if not stillAtArrival(self, map, position) then
        return false
    end
    self:_onArrivedAtMapCell()
    return stillAtArrival(self, map, position)
end

function MotaActor:stop()
    local origin = self._stepOrigin ~= nil and self:getStepOriginCell() or nil
    local map = self:getMap()
    local position = super(MotaActor, self).getMapPosition()
    local snapped = sf.Vector2f.new(math.floor(position.x + 0.5), math.floor(position.y + 0.5))
    local operation = self:_detachMovement()
    self:setMapPosition(snapped)
    if map ~= nil then
        map:updateActorOccupancy(self)
    end
    if operation ~= nil then
        operation:cancel()
    end
    if map ~= nil and origin ~= nil and (origin.x ~= snapped.x or origin.y ~= snapped.y) then
        self:_dispatchArrival(map, snapped * Engine.GetCellSize())
    end
end

---@diagnostic disable-next-line: unused
function MotaActor:_getContinueMoveOffset()
    return nil
end

local noContinueMoveOffset = MotaActor._getContinueMoveOffset

---@diagnostic disable-next-line: unused
function MotaActor:_onArrivedAtMapCell() end

function MotaActor:_startNextStep(routeOperation)
    if self._inRoute then
        if self._route ~= nil and self._routeIndex <= #self._route then
            local step = sf.Vector2i.new(
                assert(self._route[self._routeIndex]), assert(self._route[self._routeIndex + 1])
            )
            self._routeIndex = self._routeIndex + 2
            if not self:MapMove(step) and self._routeOperation == routeOperation then
                self._route = nil
                self._inRoute = false
            end
        else
            self._inRoute = false
        end
    end
    if self._moveDestination == nil then
        local offset = self:_getContinueMoveOffset()
        if offset ~= nil then
            self:MapMove(offset)
        end
    end
end

function MotaActor:fixedUpdate(fixedDelta)
    -- An idle instance or its class can acquire a new input callback between fixed updates.
    ---@diagnostic disable-next-line: unnecessary-if
    if not self._hasMovementWork and self._getContinueMoveOffset == noContinueMoveOffset then
        return
    end
    ---@type number | nil, number | nil
    local startX, startY
    local remaining = fixedDelta
    while remaining > 0 do
        if self._moveDestination == nil then
            self:_startNextStep(self._routeOperation)
        end
        if self._moveDestination == nil then
            break
        end
        local x, y = self:getPosition():unpack()
        if startX == nil then
            startX, startY = x, y
        end
        local map = self:getMap()
        local arrived
        local timeBudget = remaining
        arrived, remaining = self:_advanceMovement(remaining, x, y)
        if arrived then
            local completedStep = self._stepTarget ~= nil and self._stepTarget == self:getMapCell()
            self._stepOrigin = nil
            self._stepTarget = nil
            if map ~= nil then
                map:updateActorOccupancy(self)
                if completedStep and not self:_dispatchArrival(map, self:getPosition()) then
                    if self:isDestroyed() or self:getMap() ~= map then
                        return
                    end
                    break
                end
            end
        end
        if remaining >= timeBudget then
            break
        end
    end
    if startX ~= nil and startY ~= nil then
        self:_recordMovement(startX, startY)
    else
        self._movedLastTick = false
        self._hasMovementWork = self._inRoute or self._moveDestination ~= nil
    end
end

return class(MotaActor, BaseActor)
