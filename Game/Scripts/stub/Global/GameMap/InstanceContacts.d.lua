---@meta Global.GameMap.InstanceContacts

---@class Global.GameMap.InstanceContacts.Module
local InstanceContacts = {}

--- Notify the mover and each contacted host once with that host's live hits.
---@param actor    Engine.Actor
---@param map      GameMap
---@param hits     Engine.InstancedSpriteHit[]
---@param blocking boolean
---@return boolean True while the mover remains active at the same position and the current player has not been replaced.
function InstanceContacts.DispatchHits(actor, map, hits, blocking) end

--- Dispatch blocked-step events using the attempted destination.
---@param actor  Engine.Actor
---@param map    Engine.ActorMapService
---@param target sf.Vector2i
function InstanceContacts.DispatchCollision(actor, map, target) end

--- Dispatch arrival events while the mover stays at the arrival position.
---@param actor    Engine.Actor
---@param map      Engine.ActorMapService
---@param position sf.Vector2f
function InstanceContacts.DispatchOverlaps(actor, map, position) end

return InstanceContacts
