local GlobalCore
local function loadGlobalCore()
    if GlobalCore == nil then
        GlobalCore = require("GlobalCore")
    end
    return GlobalCore
end

local Context
local function loadContext()
    if Context == nil then
        Context = require("GlobalFunctions.Context")
    end
    return Context
end

local Scene = {}

---@return GlobalCore.Camera | nil
local function getSceneCamera()
    local gameMap = loadContext().RequireSceneMap():getGameMap()
    if gameMap == nil then
        return nil
    end
    return gameMap:getCamera()
end

---@param camera GlobalCore.Camera
---@param actor  Engine.Actor
local function snapCameraToActor(camera, actor)
    local viewSize = camera:getViewSize()
    if viewSize == nil then
        return
    end
    camera:setViewPosition(actor:getPosition() - viewSize / 2)
    camera:fixViewPosition()
end

function Scene.GotoMap(mapPath, blockTransition, position)
    mapPath = mapPath == nil and "" or mapPath
    if blockTransition == nil then
        blockTransition = false
    end
    loadContext().RequireSceneMap():gotoMapAndPos(mapPath, position, blockTransition)
end

function Scene.GameOver()
    ---@type { new: fun(): GlobalCore.SceneBase }
    local GameOverScene = require("Source.Scenes.SceneGameOver")

    loadGlobalCore().SceneManager.setScene(GameOverScene.new())
end

function Scene.AddTimer(interval, blocking)
    if blocking == nil then
        blocking = false
    end
    local scene = loadGlobalCore().SceneManager.getScene()
    if scene ~= nil then
        return scene:addTimer(interval, function ()
        end, blocking
        )
    end
    local Engine = require("Engine")

    local operation = Engine.AsyncOperation.new()
    operation:complete(true)
    return operation
end

function Scene.LockCamera()
    local gameMap = loadContext().RequireSceneMap():getGameMap()
    if gameMap ~= nil then
        local camera = getSceneCamera()
        local player = gameMap:getPlayer()
        if camera ~= nil and player ~= nil then
            camera:setParent(player)
            snapCameraToActor(camera, player)
        end
    end
end

function Scene.UnlockCamera()
    local camera = getSceneCamera()
    if camera ~= nil then
        camera:setParent(nil)
    end
end

function Scene.AttachCamera(actor)
    local camera = getSceneCamera()
    if camera == nil then
        return
    end
    camera:setParent(actor)
    if actor ~= nil then
        snapCameraToActor(camera, actor)
    end
end

function Scene.MoveCamera(delta)
    local camera = getSceneCamera()
    if camera == nil then
        return
    end
    camera:moveView(delta)
    camera:fixViewPosition()
end

function Scene.CreateActorFromBPPath(bpPath, layerName, position, tag, emitCreateEvent)
    bpPath = bpPath == nil and "" or bpPath
    layerName = layerName == nil and "default" or layerName
    tag = tag == nil and "" or tag
    emitCreateEvent = emitCreateEvent == nil and true or emitCreateEvent
    local gameMap = loadContext().RequireSceneMap():getGameMap()
    if gameMap == nil then
        return nil
    end
    local Data = require("Global.Data")

    local actor = Data.GenActorFromClassPath(bpPath, tag)
    if actor == nil then
        return nil
    end
    if position ~= nil then
        actor:setMapPosition(sf.Vector2f.new(position.x, position.y))
    end
    gameMap:spawnActor(actor, layerName, emitCreateEvent)
    return actor
end

function Scene.CreateActorFromBPPathWithDefaults(bpPath, defaults, layerName, position, tag, emitCreateEvent)
    bpPath = bpPath == nil and "" or bpPath
    defaults = bool(defaults) and copy(defaults) or nil
    layerName = layerName == nil and "default" or layerName
    tag = tag == nil and "" or tag
    emitCreateEvent = emitCreateEvent == nil and true or emitCreateEvent
    local gameMap = loadContext().RequireSceneMap():getGameMap()
    if gameMap == nil then
        return nil
    end
    local Data = require("Global.Data")

    local actor = Data.GenActorFromClassPath(bpPath, tag, defaults)
    if actor == nil then
        return nil
    end
    if position ~= nil then
        actor:setMapPosition(sf.Vector2f.new(position.x, position.y))
    end
    gameMap:spawnActor(actor, layerName, emitCreateEvent)
    return actor
end

function Scene.DestroyTerrain(layerName, position, tileID)
    local scene = loadContext().RequireSceneMap()
    local changedPositions = scene:getGameMap():setTerrainTiles(layerName, { position }, tileID)
    scene:recordTerrainDestructions(layerName, changedPositions)
end

function Scene.DestroyTerrainList(layerName, positions, tileID)
    positions = positions or {}
    local scene = loadContext().RequireSceneMap()
    local changedPositions = scene:getGameMap():setTerrainTiles(layerName, positions, tileID)
    scene:recordTerrainDestructions(layerName, changedPositions)
end

function Scene.GetTerrainTile(layerName, position)
    local gameMap = loadContext().RequireSceneMap():getGameMap()
    if gameMap ~= nil then
        return gameMap:getTerrainTile(layerName, position)
    end
    return nil
end

function Scene.GetTerrainTilePositions(layerName, tileID)
    local gameMap = loadContext().RequireSceneMap():getGameMap()
    if gameMap ~= nil then
        return gameMap:getTerrainTilePositions(layerName, tileID)
    end
    return {}
end

function Scene.RecordAddedActor(actor)
    loadContext().RequireSceneMap():recordAddedActor(actor)
end

function Scene.SelfRecordAdded()
    local actor = loadContext().GetGraphOwner(Scene.SelfRecordAdded)
    ---@cast actor Engine.Actor | nil
    if actor ~= nil then
        loadContext().RequireSceneMap():recordAddedActor(actor)
    end
end

function Scene.RecordActorPosition(actor)
    loadContext().RequireSceneMap():recordActorPosition(actor)
end

function Scene.SelfRecordActorPosition()
    local actor = loadContext().GetGraphOwner(Scene.SelfRecordActorPosition)
    ---@cast actor Engine.Actor | nil
    if actor ~= nil then
        loadContext().RequireSceneMap():recordActorPosition(actor)
    end
end

function Scene.RecordDestroyedActor(actor)
    loadContext().RequireSceneMap():recordDestroyedActor(actor)
end

function Scene.SelfRecordDestroyed()
    local actor = loadContext().GetGraphOwner(Scene.SelfRecordDestroyed)
    ---@cast actor Engine.Actor | nil
    if actor ~= nil then
        loadContext().RequireSceneMap():recordDestroyedActor(actor)
    end
end

function Scene.RecordAndDestroyActor(actor)
    loadContext().RequireSceneMap():recordDestroyedActor(actor)
    actor:destroy()
end

function Scene.SelfRecordAndDestroy()
    local actor = loadContext().GetGraphOwner(Scene.SelfRecordAndDestroy)
    ---@cast actor Engine.Actor | nil
    if actor ~= nil then
        loadContext().RequireSceneMap():recordDestroyedActor(actor)
        actor:destroy()
    end
end

return Scene
