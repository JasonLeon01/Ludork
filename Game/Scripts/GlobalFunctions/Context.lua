local Blueprint
local function loadBlueprint()
    if Blueprint == nil then
        Blueprint = require("Global.Blueprint")
    end
    return Blueprint
end

local GlobalCore
local function loadGlobalCore()
    if GlobalCore == nil then
        GlobalCore = require("GlobalCore")
    end
    return GlobalCore
end

local Context = {}

function Context.GetRefLocal()
    return loadBlueprint().Locals() or {}
end

function Context.RequireGraphParent()
    return (assert(loadBlueprint().Owner(), "Node function requires a blueprint owner"))
end

function Context.GetGraphOwner()
    return loadBlueprint().Owner()
end

---@return Source.Scenes.MapSceneBase | nil
function Context.GetActiveMapScene()
    local scene = loadGlobalCore().SceneManager.getScene()
    ---@type Class.ClassType<Source.Scenes.MapSceneBase> | nil
    local MapSceneBase = package.loaded["Source.Scenes.MapSceneBase"]
    if scene == nil or MapSceneBase == nil or not Class.isInstance(scene, MapSceneBase) then
        return nil
    end
    ---@cast scene Source.Scenes.MapSceneBase
    if not scene:isGameplayRequestActive() then
        return nil
    end
    return scene
end

---@return Source.Scenes.SceneMap.SceneMap
function Context.RequireSceneMap()
    local scene = loadGlobalCore().SceneManager.requireScene()
    ---@cast scene Source.Scenes.SceneMap.SceneMap
    return scene
end

---@return Source.GameInstance.GameInstance
function Context.RequireGameInstance()
    local instance = Context.RequireSceneMap().inst
    assert(instance ~= nil, "Node functions require an active game instance")
    return instance
end

return Context
