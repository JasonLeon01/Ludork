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

function GameMap.IsLayerVisible(layerName)
    return assert(getCurrentGameMap(), "No active game map"):isLayerVisible(layerName)
end

function GameMap.SetLayerVisible(layerName, visible)
    assert(getCurrentGameMap(), "No active game map"):setLayerVisible(layerName, visible)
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

return GameMap
