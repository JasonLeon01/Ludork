local Player
local function loadPlayer()
    if Player == nil then
        Player = require("Source.MapActors.Player")
    end
    return Player
end

local function loadMotaActor()
    return require("Source.MapActors.MotaActor")
end

local Context
local function loadContext()
    if Context == nil then
        Context = require("GlobalFunctions.Context")
    end
    return Context
end

local MovementLatentOutput
local function loadMovementLatentOutput()
    if MovementLatentOutput == nil then
        MovementLatentOutput = require("Enums.MovementLatentOutput")
    end
    return MovementLatentOutput
end

local Movement = {}

---@param actor Source.MapActors.MotaActor
---@return boolean
local function isMovementBlocked(actor)
    if Class.isInstance(actor, loadPlayer()) then
        ---@cast actor Source.MapActors.Player.Player
        if actor:getForbiddenMoving() then
            return true
        end
    end
    local gameMap = actor:getMap()
    if gameMap == nil then
        return false
    end
    ---@cast gameMap GameMap
    local scene = gameMap:getScene()
    ---@cast scene Source.Scenes.SceneMap.SceneMap | nil
    return scene ~= nil and scene:isInputBlocked()
end

---@return Engine.AsyncOperation
local function skippedMovement()
    local Engine = require("Engine")
    local operation = Engine.AsyncOperation.new()
    operation:emit(loadMovementLatentOutput().STARTED)
    operation:complete(loadMovementLatentOutput().FINISHED)
    return operation
end

function Movement.SetMoveEnabledByTag(tag, enabled)
    enabled = enabled == nil and true or enabled
    local scene = loadContext().RequireSceneMap()
    local actor = scene:getGameMap():getActorByTag(tag)
    if Class.isInstance(actor, loadMotaActor()) then
        ---@cast actor Source.MapActors.MotaActor
        actor:setMoveEnabled(enabled)
    end
end

function Movement.SetMoveRoute(actor, route)
    route = route or {}
    if Class.isInstance(actor, loadMotaActor()) and not isMovementBlocked(actor) then
        ---@cast actor Source.MapActors.MotaActor
        return actor:setRoute(route)
    end
    return skippedMovement()
end

function Movement.SetAutoPathToDestination(actor, destination)
    destination = destination or sf.Vector2f.new(0, 0)
    if Class.isInstance(actor, loadMotaActor()) and not isMovementBlocked(actor) then
        ---@cast actor Source.MapActors.MotaActor
        local operation = actor:setRouteTo(destination)
        return operation
    end
    return skippedMovement()
end

function Movement.SetAutoPathToDestinationByTag(tag, destination)
    destination = destination or sf.Vector2f.new(0, 0)
    local actor = nil
    local scene = loadContext().RequireSceneMap()
    if bool(tag) then
        actor = scene:getGameMap():getActorByTag(tag)
    end
    if Class.isInstance(actor, loadMotaActor()) then
        ---@cast actor Source.MapActors.MotaActor
        return Movement.SetAutoPathToDestination(actor, destination)
    end
    return skippedMovement()
end

return Movement
