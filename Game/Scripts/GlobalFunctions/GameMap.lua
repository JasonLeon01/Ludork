local Context
local function loadContext()
    if Context == nil then
        Context = require("GlobalFunctions.Context")
    end
    return Context
end

local GameMap = {}

function GameMap.GetCurrentGameMap()
    local GlobalCore = require("GlobalCore")
    local scene = GlobalCore.SceneManager.getScene()
    if scene == nil then
        return nil
    end
    local MapSceneBase = require("Source.Scenes.MapSceneBase")
    if not Class.isInstance(scene, MapSceneBase) then
        return nil
    end
    ---@cast scene Source.Scenes.MapSceneBase
    return scene:peekGameMap()
end

function GameMap.IsLayerVisible(layerName)
    return assert(GameMap.GetCurrentGameMap(), "No active game map"):isLayerVisible(layerName)
end

function GameMap.SetLayerVisible(layerName, visible)
    assert(GameMap.GetCurrentGameMap(), "No active game map"):setLayerVisible(layerName, visible)
end

function GameMap.GetActorByTag(tag)
    local gameMap = GameMap.GetCurrentGameMap()
    if gameMap == nil then
        return nil
    end
    return gameMap:getActorByTag(tag)
end

function GameMap.GetAllActors()
    local gameMap = GameMap.GetCurrentGameMap()
    if gameMap == nil then
        return {}
    end
    return gameMap:getAllActors()
end

function GameMap.GetPlayer()
    return loadContext().RequireGameInstance():getPlayer()
end

return GameMap
