local Engine
local function loadEngine()
    if Engine == nil then
        Engine = require("Engine")
    end
    return Engine
end

local Context
local function loadContext()
    if Context == nil then
        Context = require("GlobalFunctions.Context")
    end
    return Context
end

local GameMap = {}

---@return GameMap | nil
local function getCurrentGameMap()
    return loadContext().RequireSceneMap():getGameMap()
end

function GameMap.GetActorByTag(tag)
    local gameMap = getCurrentGameMap()
    if gameMap == nil then
        return nil
    end
    return gameMap:getActorByTag(tag)
end

function GameMap.GetAllActors()
    local gameMap = getCurrentGameMap()
    if gameMap == nil then
        return {}
    end
    return gameMap:getAllActors()
end

function GameMap.GetPlayer()
    return loadContext().RequireGameInstance():getPlayer()
end

function GameMap.GetPlayerFrontPosition()
    local player = GameMap.GetPlayer()
    if player == nil then
        return nil
    end
    local position = player:getMapCell()
    local direction = player.direction
    local x = position.x
    local y = position.y
    if direction == loadEngine().Direction.UP then
        y = y - 1
    elseif direction == loadEngine().Direction.LEFT then
        x = x - 1
    elseif direction == loadEngine().Direction.RIGHT then
        x = x + 1
    else
        y = y + 1
    end
    ---@cast x integer
    ---@cast y integer
    return sf.Vector2i.new(x, y)
end

return GameMap
