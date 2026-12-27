local Engine = require("Engine")

local Actor = Engine.Actor
local InstanceContacts = {}

---@param actor Engine.Actor
---@param map   Engine.ActorMapService
---@return boolean
local function active(actor, map)
    return not actor:isDestroyed() and actor:isVisibleInHierarchy() and actor:getMap() == map
end

---@param actor      Engine.Actor
---@param map        Engine.ActorMapService
---@param position   sf.Vector2f
---@param playerMap? GameMap
---@return boolean
local function stillHere(actor, map, position, playerMap)
    return active(actor, map) and actor:getPosition() == position
        and (playerMap == nil or playerMap:getPlayer() == actor)
end

---@param hits Engine.InstancedSpriteHit[]
---@return table<Engine.Actor, Engine.InstancedSpriteHit[]>, Engine.Actor[]
local function group(hits)
    local groups = {}
    local actors = {}
    for _, hit in ipairs(hits) do
        if hit.actor ~= nil and hit.component ~= nil then
            local values = groups[hit.actor]
            if values == nil then
                values = {}
                groups[hit.actor] = values
                actors[#actors + 1] = hit.actor
            end
            values[#values + 1] = hit
        end
    end
    return groups, actors
end

---@param actor    Engine.Actor
---@param map      Engine.ActorMapService
---@param other    Engine.Actor
---@param hits     Engine.InstancedSpriteHit[]
---@param blocking boolean
---@return Engine.InstancedSpriteHit[]
local function liveHits(actor, map, other, hits, blocking)
    local result = {}
    if not active(actor, map) or not active(other, map)
        or blocking and (not actor:getCollisionEnabled() or not other:getCollisionEnabled()) then
        return result
    end
    local hostComponent = other:getInstancedSpriteComponent()
    for _, hit in ipairs(hits) do
        if hit.component ~= nil and hostComponent == hit.component
            and hit.component:isInstanceValid(hit.instanceId) and hit.component:isInstanceVisible(hit.instanceId) then
            result[#result + 1] = hit
        end
    end
    return result
end

---@param actor      Engine.Actor
---@param map        Engine.ActorMapService
---@param other      Engine.Actor
---@param hits       Engine.InstancedSpriteHit[] | nil
---@param blocking   boolean
---@param position   sf.Vector2f
---@param playerMap? GameMap
local function dispatch(actor, map, other, hits, blocking, position, playerMap)
    if hits == nil or not active(other, map) then
        return
    end
    local event = blocking and "onInstanceCollision" or "onInstanceOverlap"
    if Actor.HasBlueprintEvent(actor, event) then
        local current = liveHits(actor, map, other, hits, blocking)
        if #current > 0 then
            Actor.BlueprintEvent(actor, Actor, event, { other = other, hits = current })
            if not stillHere(actor, map, position, playerMap) or not active(other, map) then
                return
            end
        end
    end
    if Actor.HasBlueprintEvent(other, event) then
        local current = liveHits(actor, map, other, hits, blocking)
        if #current > 0 then
            Actor.BlueprintEvent(other, Actor, event, { other = actor, hits = current })
        end
    end
end

function InstanceContacts.DispatchHits(actor, map, hits, blocking)
    local groups, actors = group(hits)
    local position = actor:getPosition()
    local playerMap = map:getPlayer() == actor and map or nil
    for _, other in ipairs(actors) do
        dispatch(actor, map, other, groups[other], blocking, position, playerMap)
        if not stillHere(actor, map, position, playerMap) then
            return false
        end
    end
    return true
end

function InstanceContacts.DispatchCollision(actor, map, target)
    local others = map:getCollision(actor, target)
    if #others == 0 then
        return
    end
    local groups = group(map:getInstanceCollisions(actor, target))
    local position = actor:getPosition()
    Actor.BlueprintEvent(actor, Actor, "onCollision", { other = others })
    for _, other in ipairs(others) do
        if not stillHere(actor, map, position) or not actor:getCollisionEnabled() then
            break
        end
        if active(other, map) and other:getCollisionEnabled() then
            dispatch(actor, map, other, groups[other], true, position)
            if not stillHere(actor, map, position) or not active(other, map) or not actor:getCollisionEnabled() then
                break
            end
            if other:getCollisionEnabled() then
                Actor.BlueprintEvent(other, Actor, "onCollision", { other = { actor } })
            end
            if not active(other, map) then
                break
            end
        end
    end
end

function InstanceContacts.DispatchOverlaps(actor, map, position)
    local others = map:getOverlaps(actor)
    if #others == 0 then
        return
    end
    local groups = group(map:getInstanceOverlaps(actor))
    Actor.BlueprintEvent(actor, Actor, "onOverlap", { other = others })
    for _, other in ipairs(others) do
        if not stillHere(actor, map, position) then
            return
        end
        if active(other, map) then
            dispatch(actor, map, other, groups[other], false, position)
            if not stillHere(actor, map, position) then
                return
            end
            if active(other, map) then
                Actor.BlueprintEvent(other, Actor, "onOverlap", { other = { actor } })
            end
        end
    end
end

return InstanceContacts
