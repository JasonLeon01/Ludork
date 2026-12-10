---@meta Source.MapActors.MotaActor.Pathfinding

local Pathfinding = {}

---@param actor            Engine.Actor
---@param map              GameMap | nil
---@param start            sf.Vector2i | sf.Vector2f
---@param goal             sf.Vector2i | sf.Vector2f
---@param excludedAnchors? sf.Vector2i[]
---@return ActorPathResult
function Pathfinding.FindPathResult(actor, map, start, goal, excludedAnchors) end

return Pathfinding
