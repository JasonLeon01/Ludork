local Engine = require("Engine")

local Actor = Engine.Actor

---@class Global.BaseActor
local BaseActor = {}

BaseActor._moveEnabled = true
BaseActor._movedLastTick = false
BaseActor._hasMovementWork = false

function BaseActor:init(texture, rect, tag)
    Actor.init(self, texture, rect, tag)
end

function BaseActor:moveTo(destination)
    return self:_beginMovement(destination * Engine.GetCellSize())
end

function BaseActor:_beginMovement(target)
    if not self._moveEnabled or self:isDestroyed() then
        return false
    end
    self._moveDestination = target ~= self:getPosition() and target or nil
    if self._moveDestination ~= nil then
        self._hasMovementWork = true
    end
    return true
end

function BaseActor:getVelocity()
    if self._moveDestination == nil then
        return nil
    end
    local x, y = self:getPosition():unpack()
    local targetX, targetY = self._moveDestination:unpack()
    local dx, dy = targetX - x, targetY - y
    if dx == 0 and dy == 0 then
        return nil
    end
    local scale = self.speed / math.sqrt(dx * dx + dy * dy)
    return sf.Vector2f.new(dx * scale, dy * scale)
end

function BaseActor:isMoving()
    return self._moveDestination ~= nil or self._movedLastTick
end

function BaseActor:getMoveEnabled()
    return self._moveEnabled
end

function BaseActor:setMoveEnabled(enabled)
    self._moveEnabled = enabled
    if not enabled then
        self:stop()
    end
end

function BaseActor:_clearMovement()
    self._moveDestination = nil
    self._movedLastTick = false
    self._hasMovementWork = false
end

function BaseActor:stop()
    self:_clearMovement()
end

function BaseActor:setMap(map)
    local previous = self:getMap()
    super(BaseActor, self).setMap(map)
    if previous ~= nil and previous ~= map then
        self:_clearMovement()
    end
end

function BaseActor:markDestroyed(destroyed)
    super(BaseActor, self).markDestroyed(destroyed)
    if destroyed then
        self:_clearMovement()
    end
end

function BaseActor:_advanceMovement(delta, x, y)
    local destination = assert(self._moveDestination)
    local targetX, targetY = destination:unpack()
    local dx, dy = targetX - x, targetY - y
    local speed = self.speed
    assert(speed > 0, "Movement speed must be positive")
    local timeToArrival = math.sqrt(dx * dx + dy * dy) / speed
    if timeToArrival <= delta then
        self._moveDestination = nil
        self:setPosition(destination)
        return true, delta - timeToArrival
    end
    local fraction = delta / timeToArrival
    self:setPosition(sf.Vector2f.new(x + dx * fraction, y + dy * fraction))
    return false, 0
end

function BaseActor:_recordMovement(startX, startY)
    local x, y = self:getPosition():unpack()
    local dx, dy = x - startX, y - startY
    local moved = dx * dx + dy * dy > 0.000001
    self._movedLastTick = moved
    if moved then
        self._hasMovementWork = true
    end
end

function BaseActor:fixedUpdate(fixedDelta)
    if not self._hasMovementWork then
        return
    end
    if self._moveDestination == nil or fixedDelta <= 0 then
        self._movedLastTick = false
        self._hasMovementWork = self._moveDestination ~= nil
        return
    end
    local x, y = self:getPosition():unpack()
    self:_advanceMovement(fixedDelta, x, y)
    self:_recordMovement(x, y)
    local map = self:getMap()
    if map ~= nil then
        map:updateActorOccupancy(self)
    end
end

return class(BaseActor, Actor)
