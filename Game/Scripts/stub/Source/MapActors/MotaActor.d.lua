---@meta Source.MapActors.MotaActor

---@class Source.MapActors.MotaActor: Global.BaseActor
---@field new                     fun(texture?: sf.Texture, rect?: sf.IntRect, tag?: string): Source.MapActors.MotaActor
---@field private _stepOrigin     sf.Vector2i | nil
---@field private _stepTarget     sf.Vector2i | nil
---@field private _inRoute        boolean
---@field private _hasRoute       boolean
---@field private _route          integer[] | nil                                                                        Alternating x and y coordinates of queued offsets.
---@field private _routeIndex     integer
---@field private _routeOperation Engine.AsyncOperation | nil
local MotaActor = {}

--- Return the current grid position with each map coordinate rounded down.
---@return sf.Vector2f
function MotaActor:getMapPosition() end

--- Return the departure cell until the current step arrives, or the current cell when stationary.
---@return sf.Vector2i
function MotaActor:getStepOriginCell() end

--- Queue a tile route to the destination rounded down to a cell. During a step, start the new route at that step's destination.
---@param destination sf.Vector2i | sf.Vector2f
---@return Engine.AsyncOperation operation
---@return boolean found
function MotaActor:setRouteTo(destination) end

--- Queue a path to a map cell, checking the same passage and collision rules as individual steps.
---@param destination sf.Vector2f
---@return boolean found
function MotaActor:moveTo(destination) end

--- Try one directional step, dispatching collision events on a blocked destination.
---@param offset sf.Vector2i
---@return boolean
function MotaActor:MapMove(offset) end

---@return boolean
function MotaActor:isInRoute() end

--- Replace the queued steps. A new route cancels the previous operation and allows an active step to finish.
---@param route? sf.Vector2i[] | nil
---@return Engine.AsyncOperation
function MotaActor:setRoute(route) end

--- Return a copy of the remaining offsets.
---@return sf.Vector2i[] | nil
function MotaActor:getRoute() end

---@param start            sf.Vector2i | sf.Vector2f
---@param goal             sf.Vector2i | sf.Vector2f
---@param excludedAnchors? sf.Vector2i[]
---@param map?             GameMap
---@return ActorPathResult
function MotaActor:findPathResult(start, goal, excludedAnchors, map) end

--- Cancel the route and snap to the nearest tile, delivering any new-cell arrival once.
function MotaActor:stop() end

---@protected
---@return sf.Vector2i | nil
function MotaActor:_getContinueMoveOffset() end

---@protected
function MotaActor:_onArrivedAtMapCell() end

---@private
---@param map      Engine.ActorMapService
---@param position sf.Vector2f
---@return boolean
function MotaActor:_dispatchArrival(map, position) end

---@private
---@param routeOperation Engine.AsyncOperation | nil
function MotaActor:_startNextStep(routeOperation) end

---@private
---@return Engine.AsyncOperation | nil
function MotaActor:_detachMovement() end

return MotaActor
