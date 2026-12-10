---@meta Global.BaseActor

---@class Global.BaseActor: Engine.Actor
---@field new                        fun(texture?: sf.Texture, rect?: sf.IntRect, tag?: string): Global.BaseActor
---@field protected _moveDestination sf.Vector2f | nil
---@field protected _moveEnabled     boolean
---@field protected _movedLastTick   boolean
---@field protected _hasMovementWork boolean
local BaseActor = {}

---@param texture? sf.Texture
---@param rect?    sf.IntRect
---@param tag?     string
function BaseActor:init(texture, rect, tag) end

--- Move toward an absolute, floating-point map position, including fractional tiles.
---@param destination sf.Vector2f
---@return boolean
function BaseActor:moveTo(destination) end

---@protected
---@param target sf.Vector2f Independently owned world-pixel destination.
---@return boolean
function BaseActor:_beginMovement(target) end

--- Current velocity in pixels per second.
---@return sf.Vector2f | nil
function BaseActor:getVelocity() end

---@return boolean
function BaseActor:isMoving() end

---@return boolean
function BaseActor:getMoveEnabled() end

---@param enabled boolean
function BaseActor:setMoveEnabled(enabled) end

--- Stop at the current floating-point position.
function BaseActor:stop() end

---@protected
function BaseActor:_clearMovement() end

---@protected
---@param delta number
---@param x     number
---@param y     number
---@return boolean arrived
---@return number remainingSeconds
function BaseActor:_advanceMovement(delta, x, y) end

---@protected
---@param startX number
---@param startY number
function BaseActor:_recordMovement(startX, startY) end

---@param fixedDelta number
function BaseActor:fixedUpdate(fixedDelta) end

return BaseActor
